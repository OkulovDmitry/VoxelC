#include "frontend_lexer.h"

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

enum {
    MAX_OF_TOKENS = 10000,
};

typedef struct {
    char* pos;
    Tree* tree;
    tree_err_t err;
    size_t line;
} Lexer;

static void fill_tokens_poison(TokenList* tokens, size_t from) {
    for (size_t i = from; i < tokens->capacity; i++) {
        tokens->items[i] = NULL;
    }
}

static tree_err_t tokens_list_resize(TokenList* tokens) {
    ASSERT_MSG(tokens != NULL, tree_strerror(NULL_PTR));

    size_t new_cap = 2 * tokens->capacity + 1;
    if (new_cap > MAX_OF_TOKENS) return TREE_NO_MEM;

    Node** temp = realloc(tokens->items, new_cap * sizeof(Node*));
    if (!temp) return TREE_NO_MEM;

    tokens->items    = temp;
    tokens->capacity = new_cap;
    fill_tokens_poison(tokens, tokens->size);
    return TREE_OK;
}

void token_list_destroy(TokenList* tokens) {
    if (!tokens || !tokens->items) return;
    for (size_t i = 0; i < tokens->size; i++) {
        if (tokens->items[i]) {
            tree_node_destroy(tokens->items[i]);
            tokens->items[i] = NULL;
        }
    }
    free(tokens->items);
    tokens->items    = NULL;
    tokens->size     = 0;
    tokens->capacity = 0;
}

static Node* create_token_node(TokenList* tokens, Lexer* lex, NodeType type, NodeElem data) {
    if (tokens->size >= tokens->capacity) {
        lex->err = tokens_list_resize(tokens);
        if (lex->err != TREE_OK) return NULL;
    }

    Node* n = calloc(1, sizeof(Node));
    if (!n) {
        lex->err = TREE_NO_MEM;
        return NULL;
    }
    n->key   = (int)lex->line;  // сохраняем номер строки для отладки
    n->type  = type;
    n->data  = data;
    n->left  = NULL;
    n->right = NULL;
    n->head  = NULL;

    tokens->items[tokens->size++] = n;
    return n;
}

static bool find_op_by_word(const char* word, OpType* op) {
    for (int i = 0; i < NUMBER_OF_OPERATIONS; i++) {
        if (strcmp(word, op_info[i].operation_ord) == 0) {
            *op = (OpType)i;
            return true;
        }
    }
    return false;
}

static bool is_keyword(const char* word) {
    for (int i = 0; i < NUMBER_OF_KEYWORDS; i++) {
        if (strcmp(word, keywords_info[i].name) == 0) return true;
    }
    return false;
}

static bool var_name_ok(const char* name) {
    if (!(isalpha((unsigned char)name[0])) && name[0] != '_') return false;
    for (const char* p = name; *p; p++) {
        if (!(isalnum((unsigned char)*p)) && *p != '_') return false;
    }
    return true;
}

static tree_err_t var_get_or_add(VarTable* table, const char* name, size_t* idx) {
    if (!table || !name || !idx) return TREE_NULL_PTR;
    if (is_keyword(name)) return TREE_VAR_WRONG_FORMAT;

    for (size_t i = 0; i < table->size; i++) {
        if (strcmp(name, table->vars[i].name) == 0) {
            *idx = i;
            return TREE_OK;
        }
    }

    if (strlen(name) >= MAX_VAR_LEN) return TREE_VAR_WRONG_FORMAT;
    if (!var_name_ok(name)) return TREE_VAR_WRONG_FORMAT;

    if (table->size >= table->capacity) {
        size_t new_cap = table->capacity * 2 + 1;
        if (new_cap > MAX_VARS) new_cap = MAX_VARS;
        if (new_cap <= table->capacity) return TREE_VARS_OVERFLOW;
        Variable* tmp = realloc(table->vars, new_cap * sizeof(Variable));
        if (!tmp) return TREE_NO_MEM;
        table->vars     = tmp;
        table->capacity = new_cap;
        fill_vartable_poison(table, table->size);
    }

    snprintf(table->vars[table->size].name, (size_t)MAX_VAR_LEN, "%s", name);
    table->vars[table->size].value = VAR_POISON;
    *idx                           = table->size;
    table->size++;
    return TREE_OK;
}

static void lexer_skip_ws(Lexer* lex) {
    while (*lex->pos == ' ' || *lex->pos == '\r' || *lex->pos == '\t' || *lex->pos == '\n') {
        if (*lex->pos == '\n') lex->line++;
        lex->pos++;
    }
}

static bool lexer_skip_comments(Lexer* lex) {
    if (*lex->pos == '/' && *(lex->pos + 1) == '/') {
        lex->pos += 2;
        while (*lex->pos != '\n' && *lex->pos != '\0') {
            lex->pos++;
        }
        return true;
    }
    return false;
}

static bool lexer_parse_num(Lexer* lex, TokenList* tokens) {
    if (*lex->pos == '.' || isdigit((unsigned char)*lex->pos)) {
        char* end = NULL;
        double v  = strtod(lex->pos, &end);
        if (end == lex->pos) {
            lex->err = ERROR_INVALID_NODE_CONTENT;
            return true;
        }
        lex->pos   = end;
        NodeElem d = {.num_data = v};
        create_token_node(tokens, lex, NUM_TYPE, d);
        return true;
    }
    return false;
}

static bool lexer_parse_word(Lexer* lex, TokenList* tokens) {
    char c = *lex->pos;
    if (!(isalpha((unsigned char)c) || c == '_')) return false;

    char word[MAX_VAR_LEN] = {0};
    size_t len             = 0;
    while (isalnum((unsigned char)*lex->pos) || *lex->pos == '_') {
        if (len + 1 >= MAX_VAR_LEN) {
            lex->err = TREE_VAR_WRONG_FORMAT;
            return true;
        }
        word[len++] = *lex->pos++;
    }
    word[len] = '\0';

    OpType op;
    if (find_op_by_word(word, &op)) {  // if_solid, if_air, render_while, sqrt, log, mine...
        NodeElem d = {.op_data = op};
        create_token_node(tokens, lex, OP_TYPE, d);
        return true;
    }

    if (strcmp(word, "voxel") == 0) {
        NodeElem d = {.char_data = 'V'};
        create_token_node(tokens, lex, CHAR_TYPE, d);
        return true;
    }

    if (strcmp(word, "build_world") == 0) {
        NodeElem d = {.char_data = 'B'};
        create_token_node(tokens, lex, CHAR_TYPE, d);
        return true;
    }

    size_t idx = 0;
    lex->err   = var_get_or_add(lex->tree->var_table, word, &idx);
    if (lex->err != TREE_OK) return true;

    NodeElem d = {.var_data = idx};
    create_token_node(tokens, lex, VAR_TYPE, d);
    return true;
}

static bool lexer_parse_comparison(Lexer* lex, TokenList* tokens) {
    OpType op = NUMBER_OF_OPERATIONS;
    int step  = 0;

    if (strncmp(lex->pos, "==", 2) == 0) {
        op   = OP_EQ;
        step = 2;
    } else if (strncmp(lex->pos, "!=", 2) == 0) {
        op   = OP_NEQ;
        step = 2;
    } else if (strncmp(lex->pos, "<=", 2) == 0) {
        op   = OP_LE;
        step = 2;
    } else if (strncmp(lex->pos, ">=", 2) == 0) {
        op   = OP_GE;
        step = 2;
    } else if (*lex->pos == '<') {
        op   = OP_LT;
        step = 1;
    } else if (*lex->pos == '>') {
        op   = OP_GT;
        step = 1;
    }

    if (step == 0) return false;

    lex->pos += step;
    NodeElem d = {.op_data = op};
    create_token_node(tokens, lex, OP_TYPE, d);
    return true;
}

static bool lexer_parse_arithmetic(Lexer* lex, TokenList* tokens) {
    OpType op = NUMBER_OF_OPERATIONS;
    switch (*lex->pos) {
        case '+':
            op = OP_ADD;
            break;
        case '-':
            op = OP_SUB;
            break;
        case '*':
            op = OP_MUL;
            break;
        case '/':
            op = OP_DIV;
            break;
        case '^':
            op = OP_POW;
            break;
        case '=':
            op = OP_ASS;
            break;
        default:
            return false;
    }

    lex->pos++;
    NodeElem d = {.op_data = op};
    create_token_node(tokens, lex, OP_TYPE, d);
    return true;
}

static bool lexer_compare_punct(Lexer* lex, TokenList* tokens) {
    char c = *lex->pos;
    if (c == '(' || c == ')' || c == '{' || c == '}' || c == ',' || c == ';') {
        lex->pos++;
        NodeElem d = {.char_data = c};
        create_token_node(tokens, lex, CHAR_TYPE, d);
        return true;
    }
    return false;
}

tree_err_t lexer_tokenize(Tree* t, const char* name, TokenList* out_tokens) {
    if (!t || !name || !out_tokens) return TREE_NULL_PTR;

    tree_err_t load_err = tree_load_to_bufer(t, name);
    if (load_err != TREE_OK) return load_err;

    size_t init_cap = 16;
    Node** items    = calloc(init_cap, sizeof(Node*));
    if (!items) return TREE_NO_MEM;

    TokenList tokens = {.items = items, .size = 0, .capacity = init_cap};
    Lexer lex        = {.tree = t, .line = 1, .pos = t->bufer, .err = TREE_OK};

    while (true) {
        lexer_skip_ws(&lex);
        if (*lex.pos == '\0') break;

        if (lexer_skip_comments(&lex)) continue;

        if (lexer_parse_num(&lex, &tokens) ||
            lexer_parse_word(&lex, &tokens) ||
            lexer_parse_comparison(&lex, &tokens) ||
            lexer_parse_arithmetic(&lex, &tokens) ||
            lexer_compare_punct(&lex, &tokens)) {
            if (lex.err != TREE_OK) {
                token_list_destroy(&tokens);
                return lex.err;
            }
            continue;
        }

        fprintf(stderr, "Lexer error at line %zu: unexpected symbol '%c'\n", lex.line, *lex.pos);
        token_list_destroy(&tokens);
        return TREE_CORRYPTED;
    }

    *out_tokens = tokens;
    return TREE_OK;
}