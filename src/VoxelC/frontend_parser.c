#include "frontend_parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast_defs.h"
#include "ast_ops.h"
#include "my_assert.h"
#include "tree_core.h"
#include "tree_ops.h"

#include "tree_traverse.h"

typedef struct {
    char* pos;  // текущая позиция в t->bufer
    Tree* tree;
    tree_err_t err;  // первая возникшая ошибка
} Parser;

static void skip_ws(Parser* p) {
    while (true) {
        while (*p->pos == ' ' || *p->pos == '\n' || *p->pos == '\r' || *p->pos == '\t') {
            p->pos++;
        }
        if (p->pos[0] == '/' && p->pos[1] == '/') {
            while (*p->pos != '\n' && *p->pos != '\0') {
                p->pos++;
            }
        } else {
            break;
        }
    }
}

static bool is_keyword(const char* word, KeywordId* out_id) {
    for (int i = 0; i < NUMBER_OF_KEYWORDS; i++) {
        if (strcmp(keywords_info[i].name, word) == 0) {
            if (out_id) *out_id = keywords_info[i].id;
            return true;
        }
    }
    return false;
}

static bool var_name_ok(const char* name) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    if (!(isalpha((unsigned char)name[0])) && name[0] != '_') return false;
    for (const char* p = name; *p; p++)
        if (!(isalnum((unsigned char)*p)) && *p != '_') return false;

    return true;
}

static tree_err_t var_get_or_add(VarTable* table, const char* name, size_t* idx) {
    if (!table || !name || !idx) return TREE_NULL_PTR;

    if (is_keyword(name, NULL)) return TREE_VAR_WRONG_FORMAT;

    for (size_t i = 0; i < table->size; i++) {
        if (strcmp(name, (table->vars[i]).name) == 0) {
            *idx = i;
            return TREE_OK;
        }
    }

    if (strlen(name) >= MAX_VAR_LEN) return TREE_VAR_WRONG_FORMAT;

    if (var_name_ok(name)) {
        if (table->size >= table->capacity) {
            size_t new_cap = table->capacity * 2 + 1;
            if (new_cap > MAX_VARS) new_cap = MAX_VARS;
            if (new_cap <= table->capacity) {
                return TREE_VARS_OVERFLOW;
            }
            Variable* tmp = realloc(table->vars, new_cap * sizeof(Variable));
            if (!tmp) return TREE_NO_MEM;
            table->vars     = tmp;
            table->capacity = new_cap;
            fill_vartable_poison(table, table->size);
        }

        snprintf(table->vars[table->size].name, (size_t)(MAX_VAR_LEN), "%s", name);
        table->vars[table->size].value = VAR_POISON;
        *idx                           = table->size;
        table->size++;
        return TREE_OK;
    }

    return TREE_VAR_WRONG_FORMAT;
}

static bool is_block_statement(const Node* stmt) {
    if (!stmt || stmt->type != OP_TYPE) return false;
    OpType op = stmt->data.op_data;
    if (op == OP_IF || op == OP_WHILE) return true;
    if (op == OP_SEQ && stmt->right && stmt->right->type == OP_TYPE) {
        OpType right_op = stmt->right->data.op_data;
        return (right_op == OP_IF || right_op == OP_WHILE);
    }
    return false;
}

static Node* create_new_node(Parser* p, NodeType type, NodeElem data, Node* left, Node* right) {
    Node* n = calloc(1, sizeof(Node));
    if (!n) {
        p->err = TREE_NO_MEM;
        tree_node_destroy(left);
        tree_node_destroy(right);
        return NULL;
    }
    n->key   = 0;
    n->type  = type;
    n->data  = data;
    n->left  = left;
    n->right = right;
    n->head  = NULL;
    if (left) left->head = n;
    if (right) right->head = n;
    p->tree->size++;
    return n;
}

static Node* parse_expr(Parser* p);
static Node* parse_condition(Parser* p);
static Node* parse_statement(Parser* p);
static Node* parse_block(Parser* p);

static Node* parse_program(Parser* p) {
    skip_ws(p);
    if (*(p->pos) == '\0') return NULL;

    Node* first_statement = parse_statement(p);
    if (!first_statement) return NULL;

    while (true) {
        skip_ws(p);
        // Если предыдущая инструкция не была блоком if/else, требуем ';'
        bool was_block = is_block_statement(first_statement);

        if (*(p->pos) == ';') {
            p->pos++;
        } else if (!was_block) {
            p->err = TREE_CORRYPTED;
            tree_node_destroy(first_statement);
            return NULL;
        }

        skip_ws(p);
        if (*(p->pos) == '\0') break;

        Node* second_statement = parse_statement(p);
        if (!second_statement) {
            tree_node_destroy(first_statement);
            return NULL;
        }

        NodeElem d      = {.op_data = OP_SEQ};
        first_statement = create_new_node(p, OP_TYPE, d, first_statement, second_statement);
        if (!first_statement) return NULL;
    }
    return first_statement;
}

static Node* parse_condition(Parser* p) {
    Node* left = parse_expr(p);
    if (!left) return NULL;

    skip_ws(p);
    OpType op = NUMBER_OF_OPERATIONS;

    if (strncmp(p->pos, "==", 2) == 0) {
        op = OP_EQ;
        p->pos += 2;
    } else if (strncmp(p->pos, "!=", 2) == 0) {
        op = OP_NEQ;
        p->pos += 2;
    } else if (strncmp(p->pos, "<=", 2) == 0) {
        op = OP_LE;
        p->pos += 2;
    } else if (strncmp(p->pos, ">=", 2) == 0) {
        op = OP_GE;
        p->pos += 2;
    } else if (*p->pos == '<') {
        op = OP_LT;
        p->pos += 1;
    } else if (*p->pos == '>') {
        op = OP_GT;
        p->pos += 1;
    }

    if (op == NUMBER_OF_OPERATIONS) return left;

    Node* right = parse_expr(p);
    if (!right) {
        tree_node_destroy(left);
        return NULL;
    }

    return create_new_node(p, OP_TYPE, (NodeElem){.op_data = op}, left, right);
}

static Node* parse_block(Parser* p) {
    skip_ws(p);
    if (*p->pos != '{') {
        p->err = TREE_CORRYPTED;
        return NULL;
    }
    p->pos++;  // пропускаем '{'

    skip_ws(p);
    if (*p->pos == '}') {  // пустой блок {}
        p->pos++;
        return NULL;
    }

    Node* first = parse_statement(p);
    if (!first) return NULL;

    while (true) {
        skip_ws(p);
        bool was_if = is_block_statement(first);

        if (*p->pos == ';') {
            p->pos++;
            skip_ws(p);
        } else if (!was_if && *p->pos != '}') {
            p->err = TREE_CORRYPTED;
            tree_node_destroy(first);
            return NULL;
        }

        if (*p->pos == '}') {
            p->pos++;
            break;
        }
        if (*p->pos == '\0') {
            p->err = TREE_CORRYPTED;
            tree_node_destroy(first);
            return NULL;
        }

        Node* next = parse_statement(p);
        if (!next) {
            tree_node_destroy(first);
            return NULL;
        }
        first = create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_SEQ}, first, next);
        if (!first) return NULL;
    }
    return first;
}

static Node* parse_statement(Parser* p) {
    skip_ws(p);
    char c              = *p->pos;
    char* statement_pos = p->pos;

    if (isalpha((unsigned char)c) || c == '_') {
        char word[MAX_VAR_LEN];
        size_t len = 0;

        while (isalnum((unsigned char)*p->pos) || *p->pos == '_') {
            if (len + 1 >= MAX_VAR_LEN) {
                p->err = TREE_VAR_WRONG_FORMAT;
                return NULL;
            }
            word[len++] = *p->pos++;
        }
        word[len] = '\0';

        // Ветвление: if (cond) { ... } [else { ... }]
        if (strcmp(word, "if_solid") == 0) {
            skip_ws(p);
            if (*p->pos != '(') {
                p->err = TREE_CORRYPTED;
                return NULL;
            }
            p->pos++;

            Node* cond = parse_condition(p);
            if (!cond) return NULL;

            skip_ws(p);
            if (*p->pos != ')') {
                p->err = TREE_CORRYPTED;
                tree_node_destroy(cond);
                return NULL;
            }
            p->pos++;

            Node* then_branch = parse_block(p);
            if (p->err != TREE_OK) {
                tree_node_destroy(cond);
                return NULL;
            }

            skip_ws(p);
            char* before_else = p->pos;
            if (strncmp(p->pos, "if_air", 6) == 0 && !isalnum((unsigned char)p->pos[6]) && p->pos[6] != '_') {
                p->pos += 6;
                Node* else_branch = parse_block(p);
                if (p->err != TREE_OK) {
                    tree_node_destroy(cond);
                    tree_node_destroy(then_branch);
                    return NULL;
                }
                Node* else_node = create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_ELSE}, then_branch, else_branch);
                if (!else_node) {
                    tree_node_destroy(cond);
                    return NULL;
                }
                return create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_IF}, cond, else_node);
            }

            p->pos = before_else;
            return create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_IF}, cond, then_branch);
        }

        if (strcmp(word, "render_while") == 0) {
            skip_ws(p);
            if (*p->pos != '(') {
                p->err = TREE_CORRYPTED;
                return NULL;
            }
            p->pos++;

            Node* cond = parse_condition(p);
            if (!cond) {
                p->err = TREE_CORRYPTED;
                return NULL;
            }

            skip_ws(p);
            if (*p->pos != ')') {
                p->err = TREE_CORRYPTED;
                tree_node_destroy(cond);
                return NULL;
            }
            p->pos++;

            Node* body = parse_block(p);
            if (p->err != TREE_OK) {
                tree_node_destroy(cond);
                return NULL;
            }
            return create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_WHILE}, cond, body);
        }

        if (strcmp(word, "mine") == 0) {
            skip_ws(p);
            if (*p->pos != '(') {
                p->err = TREE_CORRYPTED;
                return NULL;
            }
            p->pos++;
            skip_ws(p);

            len                        = 0;
            char var_name[MAX_VAR_LEN] = {0};
            while (isalnum((unsigned char)*p->pos) || *p->pos == '_') {
                if (len + 1 >= MAX_VAR_LEN) {
                    p->err = TREE_VAR_WRONG_FORMAT;
                    return NULL;
                }
                var_name[len++] = *p->pos++;
            }
            var_name[len] = '\0';

            skip_ws(p);
            if (*p->pos != ')') {
                p->err = TREE_CORRYPTED;
                return NULL;
            }
            p->pos++;

            size_t idx = 0;
            p->err     = var_get_or_add(p->tree->var_table, var_name, &idx);
            if (p->err != TREE_OK) {
                tree_dump_graph_at("BEFORE_VARS_OVERFLOW", p->tree, __FILE__, __LINE__, "parse_statement");
                return NULL;
            }

            Node* var = create_new_node(p, VAR_TYPE, (NodeElem){.var_data = idx}, NULL, NULL);
            if (!var) return NULL;

            return create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_MINE}, NULL, var);
        }

        skip_ws(p);
        if (!(*p->pos == '=' && p->pos[1] != '=')) {  // значит это вызов функции или выражение
            p->pos = statement_pos;
            return parse_condition(p);
        }
        p->pos++;  // пропускаем =

        OpType op;
        if (find_unary_func(word, &op)) {  // нельзя присваивать значение имени функции
            p->err = TREE_CORRYPTED;
            return NULL;
        }

        size_t idx = 0;
        p->err     = var_get_or_add(p->tree->var_table, word, &idx);
        if (p->err != TREE_OK) {
            tree_dump_graph_at("BEFORE_VARS_OVERFLOW", p->tree, __FILE__, __LINE__, "parse_statement");
            return NULL;
        }

        Node* var_node = create_new_node(p, VAR_TYPE, (NodeElem){.var_data = idx}, NULL, NULL);
        if (!var_node) return NULL;

        Node* expr_node = parse_expr(p);
        if (!expr_node) {
            tree_node_destroy(var_node);
            return NULL;
        }
        return create_new_node(p, OP_TYPE, (NodeElem){.op_data = OP_ASS}, var_node, expr_node);
    }
    return parse_expr(p);
}
static Node* parse_factor(Parser* p) {
    skip_ws(p);
    char c = *p->pos;
    if (c == '(') {
        p->pos++;
        Node* inner = parse_expr(p);
        if (!inner) return NULL;
        skip_ws(p);
        if (*p->pos != ')') {
            p->err = TREE_CORRYPTED;
            tree_node_destroy(inner);
            return NULL;
        }
        p->pos++;
        return inner;
    }
    if (isdigit((unsigned char)c) || c == '.') {
        char* end = NULL;
        double v  = strtod(p->pos, &end);
        if (end == p->pos) {
            p->err = ERROR_INVALID_NODE_CONTENT;
            return NULL;
        }
        p->pos     = end;
        NodeElem d = {.num_data = v};
        return create_new_node(p, NUM_TYPE, d, NULL, NULL);
    }
    if (isalpha((unsigned char)c) || c == '_') {
        char word[MAX_VAR_LEN];
        size_t len = 0;
        while (isalnum((unsigned char)*p->pos) || *p->pos == '_') {
            if (len + 1 >= MAX_VAR_LEN) {
                p->err = TREE_VAR_WRONG_FORMAT;
                return NULL;
            }
            word[len++] = *p->pos++;
        }
        word[len] = '\0';
        OpType op;
        if (find_unary_func(word, &op)) {  // sin, cos, ln, sqrt, print
            skip_ws(p);
            if (*p->pos != '(') {
                p->err = TREE_CORRYPTED;
                return NULL;
            }
            p->pos++;
            Node* arg = parse_expr(p);
            if (!arg) return NULL;
            skip_ws(p);
            if (*p->pos != ')') {
                p->err = TREE_CORRYPTED;
                tree_node_destroy(arg);
                return NULL;
            }
            p->pos++;
            NodeElem d = {.op_data = op};
            return create_new_node(p, OP_TYPE, d, NULL, arg);
        }
        size_t idx = 0;
        p->err     = var_get_or_add(p->tree->var_table, word, &idx);
        if (p->err != TREE_OK) {
            tree_dump_graph_at("BEFORE_VARS_OVERFLOW", p->tree, __FILE__, __LINE__, "parse_statement");
            return NULL;
        }
        NodeElem d = {.var_data = idx};
        return create_new_node(p, VAR_TYPE, d, NULL, NULL);
    }
    p->err = ERROR_INVALID_NODE_CONTENT;
    return NULL;
}
static Node* parse_unary(Parser* p);
static Node* parse_power(Parser* p) {
    Node* base = parse_factor(p);
    if (!base) return NULL;
    skip_ws(p);
    if (*p->pos != '^') return base;
    p->pos++;
    Node* _exp = parse_unary(p);
    if (!_exp) {
        tree_node_destroy(base);
        return NULL;
    }
    NodeElem d = {.op_data = OP_POW};
    return create_new_node(p, OP_TYPE, d, base, _exp);
}
static Node* parse_unary(Parser* p) {
    skip_ws(p);
    char c = *p->pos;
    if (c == '+' || c == '-') {
        p->pos++;
        Node* arg = parse_unary(p);
        if (!arg) return NULL;
        if (c == '+') return arg;
        NodeElem d = {.op_data = OP_SUB};
        return create_new_node(p, OP_TYPE, d, NULL, arg);
    }
    return parse_power(p);
}
static Node* parse_term(Parser* p) {
    Node* left = parse_unary(p);
    if (!left) return NULL;
    while (true) {
        skip_ws(p);
        char c = *p->pos;
        if (c != '*' && c != '/') break;
        p->pos++;
        Node* right = parse_unary(p);
        if (!right) {
            tree_node_destroy(left);
            return NULL;
        }
        NodeElem d = {.op_data = (c == '*') ? OP_MUL : OP_DIV};
        left       = create_new_node(p, OP_TYPE, d, left, right);
        if (!left) return NULL;
    }
    return left;
}
static Node* parse_expr(Parser* p) {
    Node* left = parse_term(p);
    if (!left) return NULL;
    while (true) {
        skip_ws(p);
        char c = *p->pos;
        if (c != '-' && c != '+') break;
        p->pos++;
        Node* right = parse_term(p);
        if (!right) {
            tree_node_destroy(left);
            return NULL;
        }
        NodeElem d = {.op_data = (c == '+') ? OP_ADD : OP_SUB};
        left       = create_new_node(p, OP_TYPE, d, left, right);
        if (!left) return NULL;
    }
    return left;
}
tree_err_t frontend_read(Tree* t, const char* name) {
    tree_err_t load_err = tree_load_to_bufer(t, name);
    if (load_err != TREE_OK) return load_err;
    Parser p = {.pos = t->bufer, .tree = t, .err = TREE_OK};
    t->root  = parse_program(&p);
    if (p.err == TREE_OK) {
        skip_ws(&p);
        if (!t->root) p.err = ERROR_NULL_FILE;
        if (*p.pos != '\0') p.err = TREE_CORRYPTED;
    }
    if (p.err != TREE_OK) {
        tree_destroy(t);
        return p.err;
    }
    tree_renumber(t);
    return tree_verify(t);
}