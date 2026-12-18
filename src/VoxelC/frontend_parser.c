#include "frontend_parser.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "ast_defs.h"
#include "ast_ops.h"
#include "frontend_lexer.h"
#include "my_assert.h"
#include "syntax_error.h"
#include "tree_core.h"
#include "tree_ops.h"
#include "tree_traverse.h"

typedef struct {
    TokenList* tokens;
    size_t cur;
    Tree* tree;
    tree_err_t err;
    const char* file_name;
    size_t last_line;
} Parser;

#define SYNTAX_ERR(p, msg)                                                         \
    do {                                                                           \
        if ((p)->err == TREE_OK) {                                                 \
            (p)->err = TREE_CORRYPTED;                                             \
            report_syntax_error((p)->tree, (p)->file_name, (p)->last_line, (msg)); \
        }                                                                          \
    } while (0)

static Node* peek_tok(Parser* p, size_t offset) {
    if (p->cur + offset >= p->tokens->size) return NULL;
    Node* tok = p->tokens->items[p->cur + offset];
    if (tok && offset == 0 && tok->key > 0) {
        p->last_line = (size_t)tok->key;
    }
    return tok;
}

static bool is_op(Parser* p, OpType op) {
    Node* tok = peek_tok(p, 0);
    return tok && tok->type == OP_TYPE && tok->data.op_data == op;
}

static bool is_char(Parser* p, char ch) {
    Node* tok = peek_tok(p, 0);
    return tok && tok->type == CHAR_TYPE && tok->data.char_data == ch;
}

static Node* take_ast_tok(Parser* p) {
    Node* tok = peek_tok(p, 0);
    if (!tok) return NULL;
    p->tokens->items[p->cur++] = NULL;
    p->tree->size++;
    return tok;
}

static bool consume_char(Parser* p, char expected, const char* err_msg) {
    if (!is_char(p, expected)) {
        SYNTAX_ERR(p, err_msg);
        return false;
    }
    Node* tok                  = peek_tok(p, 0);
    p->tokens->items[p->cur++] = NULL;
    tree_node_destroy(tok);
    return true;
}

static Node* attach_children(Node* parent, Node* left, Node* right) {
    parent->left  = left;
    parent->right = right;
    if (left) left->head = parent;
    if (right) right->head = parent;
    return parent;
}

static Node* create_seq_node(Parser* p, Node* left, Node* right) {
    Node* seq = calloc(1, sizeof(Node));
    if (!seq) {
        p->err = TREE_NO_MEM;
        tree_node_destroy(left);
        tree_node_destroy(right);
        return NULL;
    }
    seq->type = OP_TYPE;
    seq->data = (NodeElem){.op_data = OP_SEQ};
    p->tree->size++;
    return attach_children(seq, left, right);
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

static Node* parse_expr(Parser* p);
static Node* parse_condition(Parser* p);
static Node* parse_statement(Parser* p);
static Node* parse_block(Parser* p);

static Node* parse_program(Parser* p) {
    if (!peek_tok(p, 0)) return NULL;

    if (!consume_char(p, 'B', "программа должна начинаться с точки входа 'build_world()'")) {
        return NULL;
    }
    if (!consume_char(p, '(', "после 'build_world' ожидалась скобка '('")) {
        return NULL;
    }
    if (!consume_char(p, ')', "после 'build_world(' ожидалась скобка ')'")) {
        return NULL;
    }

    return parse_block(p);
}

static Node* parse_condition(Parser* p) {
    Node* left = parse_expr(p);
    if (!left) return NULL;

    if (is_op(p, OP_EQ) || is_op(p, OP_NEQ) || is_op(p, OP_LT) ||
        is_op(p, OP_GT) || is_op(p, OP_LE) || is_op(p, OP_GE)) {
        Node* cmp_node = take_ast_tok(p);
        Node* right    = parse_expr(p);
        if (!right) {
            tree_node_destroy(left);
            tree_node_destroy(cmp_node);
            return NULL;
        }
        return attach_children(cmp_node, left, right);
    }

    return left;
}

static Node* parse_block(Parser* p) {
    if (!consume_char(p, '{', "Expected chunk boundary '{' to open block")) return NULL;

    if (is_char(p, '}')) {
        consume_char(p, '}', "");
        return NULL;
    }

    Node* first = parse_statement(p);
    if (!first) return NULL;

    while (true) {
        bool was_block = is_block_statement(first);

        if (is_char(p, ';')) {
            consume_char(p, ';', "");
        } else if (!was_block && !is_char(p, '}')) {
            SYNTAX_ERR(p, "Missing redstone repeater ';' inside chunk block");
            tree_node_destroy(first);
            return NULL;
        }

        if (is_char(p, '}')) {
            consume_char(p, '}', "");
            break;
        }
        if (!peek_tok(p, 0)) {
            SYNTAX_ERR(p, "Unclosed chunk block: expected closing '}'");
            tree_node_destroy(first);
            return NULL;
        }

        Node* next = parse_statement(p);
        if (!next) {
            tree_node_destroy(first);
            return NULL;
        }
        first = create_seq_node(p, first, next);
        if (!first) return NULL;
    }
    return first;
}

static Node* parse_statement(Parser* p) {
    // if_solid (cond) { ... } [if_air { ... }]
    if (is_op(p, OP_IF)) {
        Node* if_node = take_ast_tok(p);
        if (!consume_char(p, '(', "Expected '(' after 'if_solid' condition check")) {
            tree_node_destroy(if_node);
            return NULL;
        }

        Node* cond = parse_condition(p);
        if (!cond) {
            tree_node_destroy(if_node);
            return NULL;
        }

        if (!consume_char(p, ')', "Expected ')' after 'if_solid' condition")) {
            tree_node_destroy(if_node);
            tree_node_destroy(cond);
            return NULL;
        }

        Node* then_branch = parse_block(p);
        if (p->err != TREE_OK) {
            tree_node_destroy(if_node);
            tree_node_destroy(cond);
            return NULL;
        }

        if (is_op(p, OP_ELSE)) {
            Node* else_node   = take_ast_tok(p);
            Node* else_branch = parse_block(p);
            if (p->err != TREE_OK) {
                tree_node_destroy(if_node);
                tree_node_destroy(cond);
                tree_node_destroy(then_branch);
                tree_node_destroy(else_node);
                return NULL;
            }
            attach_children(else_node, then_branch, else_branch);
            return attach_children(if_node, cond, else_node);
        }

        return attach_children(if_node, cond, then_branch);
    }

    // render_while (cond) { ... }
    if (is_op(p, OP_WHILE)) {
        Node* while_node = take_ast_tok(p);
        if (!consume_char(p, '(', "Expected '(' after 'render_while' loop")) {
            tree_node_destroy(while_node);
            return NULL;
        }

        Node* cond = parse_condition(p);
        if (!cond) {
            tree_node_destroy(while_node);
            return NULL;
        }

        if (!consume_char(p, ')', "Expected ')' after 'render_while' condition")) {
            tree_node_destroy(while_node);
            tree_node_destroy(cond);
            return NULL;
        }

        Node* body = parse_block(p);
        if (p->err != TREE_OK) {
            tree_node_destroy(while_node);
            tree_node_destroy(cond);
            return NULL;
        }

        return attach_children(while_node, cond, body);
    }

    // mine(var)
    if (is_op(p, OP_MINE)) {
        Node* mine_node = take_ast_tok(p);
        if (!consume_char(p, '(', "Expected '(' after 'mine' command")) {
            tree_node_destroy(mine_node);
            return NULL;
        }

        Node* var_tok = peek_tok(p, 0);
        if (!var_tok || var_tok->type != VAR_TYPE) {
            SYNTAX_ERR(p, "Invalid target inside 'mine(...)': expected variable name");
            tree_node_destroy(mine_node);
            return NULL;
        }
        Node* var_node = take_ast_tok(p);

        if (!consume_char(p, ')', "Expected ')' after target variable in 'mine'")) {
            tree_node_destroy(mine_node);
            tree_node_destroy(var_node);
            return NULL;
        }

        return attach_children(mine_node, NULL, var_node);
    }

    // Возврат: save_world expr;
    if (is_op(p, OP_RET)) {
        Node* ret_node = take_ast_tok(p);
        Node* expr     = parse_expr(p);
        if (!expr) {
            tree_node_destroy(ret_node);
            return NULL;
        }
        return attach_children(ret_node, NULL, expr);
    }

    // voxel var = expr;
    if (is_char(p, 'V')) {
        consume_char(p, 'V', "");
        Node* var_tok  = peek_tok(p, 0);
        Node* next_tok = peek_tok(p, 1);

        if (!var_tok || var_tok->type != VAR_TYPE ||
            !next_tok || next_tok->type != OP_TYPE || next_tok->data.op_data != OP_ASS) {
            SYNTAX_ERR(p, "Invalid block definition: expected 'voxel <name> = <expr>'");
            return NULL;
        }

        Node* var_node = take_ast_tok(p);
        Node* ass_node = take_ast_tok(p);
        Node* rhs      = parse_expr(p);
        if (!rhs) {
            tree_node_destroy(var_node);
            tree_node_destroy(ass_node);
            return NULL;
        }
        return attach_children(ass_node, var_node, rhs);
    }

    // var = expr
    Node* cur_tok  = peek_tok(p, 0);
    Node* next_tok = peek_tok(p, 1);
    if (cur_tok && cur_tok->type == VAR_TYPE &&
        next_tok && next_tok->type == OP_TYPE && next_tok->data.op_data == OP_ASS) {
        Node* var_node = take_ast_tok(p);
        Node* ass_node = take_ast_tok(p);
        Node* rhs      = parse_expr(p);
        if (!rhs) {
            tree_node_destroy(var_node);
            tree_node_destroy(ass_node);
            return NULL;
        }
        return attach_children(ass_node, var_node, rhs);
    }

    return parse_condition(p);
}

static Node* parse_factor(Parser* p) {
    Node* tok = peek_tok(p, 0);

    if (!tok) {
        SYNTAX_ERR(p, "Unexpected End of World (EOF) inside expression");
        return NULL;
    }

    if (is_char(p, '(')) {
        consume_char(p, '(', "");
        Node* inner = parse_expr(p);
        if (!inner) return NULL;
        if (!consume_char(p, ')', "Expected closing ')' in expression")) {
            tree_node_destroy(inner);
            return NULL;
        }
        return inner;
    }

    if (tok->type == NUM_TYPE || tok->type == VAR_TYPE) {
        return take_ast_tok(p);
    }

    if (tok->type == OP_TYPE && is_unary_operation(NULL, tok->data.op_data) &&
        tok->data.op_data != OP_ADD && tok->data.op_data != OP_SUB) {
        Node* func_node = take_ast_tok(p);
        if (!consume_char(p, '(', "Expected '(' after enchantment/function name")) {
            tree_node_destroy(func_node);
            return NULL;
        }

        Node* arg = parse_expr(p);

        if (!arg) {
            tree_node_destroy(func_node);
            return NULL;
        }

        if (!consume_char(p, ')', "Expected ')' after function argument")) {
            tree_node_destroy(func_node);
            tree_node_destroy(arg);
            return NULL;
        }

        return attach_children(func_node, NULL, arg);
    }
    
    SYNTAX_ERR(p, "Expected number, variable, or '(expr)'");
    return NULL;
}

static Node* parse_unary(Parser* p);
static Node* parse_power(Parser* p) {
    Node* base = parse_factor(p);
    if (!base) return NULL;
    if (!is_op(p, OP_POW)) return base;
    Node* pow_node = take_ast_tok(p);
    Node* exp_node = parse_unary(p);
    if (!exp_node) {
        tree_node_destroy(base);
        tree_node_destroy(pow_node);
        return NULL;
    }
    return attach_children(pow_node, base, exp_node);
}

static Node* parse_unary(Parser* p) {
    if (is_op(p, OP_ADD) || is_op(p, OP_SUB)) {
        bool is_plus = is_op(p, OP_ADD);
        Node* op_tok = take_ast_tok(p);
        Node* arg    = parse_unary(p);
        if (!arg) {
            tree_node_destroy(op_tok);
            return NULL;
        }
        if (is_plus) {
            tree_node_destroy(op_tok);
            p->tree->size--;
            return arg;
        }
        return attach_children(op_tok, NULL, arg);
    }
    return parse_power(p);
}

static Node* parse_term(Parser* p) {
    Node* left = parse_unary(p);
    if (!left) return NULL;
    while (is_op(p, OP_MUL) || is_op(p, OP_DIV)) {
        Node* op_node = take_ast_tok(p);
        Node* right   = parse_unary(p);
        if (!right) {
            tree_node_destroy(left);
            tree_node_destroy(op_node);
            return NULL;
        }
        left = attach_children(op_node, left, right);
    }
    return left;
}

static Node* parse_expr(Parser* p) {
    Node* left = parse_term(p);
    if (!left) return NULL;
    while (is_op(p, OP_ADD) || is_op(p, OP_SUB)) {
        Node* op_node = take_ast_tok(p);
        Node* right   = parse_term(p);
        if (!right) {
            tree_node_destroy(left);
            tree_node_destroy(op_node);
            return NULL;
        }
        left = attach_children(op_node, left, right);
    }
    return left;
}

tree_err_t frontend_read(Tree* t, const char* name) {
    TokenList tokens   = {0};
    tree_err_t lex_err = lexer_tokenize(t, name, &tokens);
    if (lex_err != TREE_OK) return lex_err;
    Parser p = {.tokens = &tokens, .cur = 0, .tree = t, .err = TREE_OK, .file_name = name, .last_line = 1};
    t->root  = parse_program(&p);
    if (p.err == TREE_OK) {
        if (!t->root) {
            p.err = ERROR_NULL_FILE;
        } else if (peek_tok(&p, 0) != NULL) {
            SYNTAX_ERR(&p, "Trailing debris after end of program");
        }
    }
    token_list_destroy(&tokens);
    if (p.err != TREE_OK) {
        tree_destroy(t);
        return p.err;
    }
    tree_renumber(t);
    return tree_verify(t);
}