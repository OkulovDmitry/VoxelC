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
    char* pos;  // текущая позиция в t->bufer
    Tree* tree;
    tree_err_t err;  // первая возникшая ошибка
    size_t line;
} Lexer;

typedef struct {
    Node** items;
    size_t size;
    size_t capacity;
} TokenList;

tree_err_t tokens_list_resize(TokenList* tokens) {
    ASSERT_MSG(tokens != NULL, tree_strerror(NULL_PTR));

    size_t new_cap = 2 * tokens->capacity + 1;
    if (new_cap > MAX_OF_TOKENS) return TREE_NO_MEM;

    Node** old_items = tokens->items;
    Node** temp      = realloc(tokens->items, new_cap);
    if (!temp) return TREE_NO_MEM;

    tokens->items    = temp;
    tokens->capacity = new_cap;

    ptrdiff_t delta = tokens->items - old_items;
    if (delta != 0) {
        update_tokens_ptrs(tokens->items, tokens->capacity, delta);
    }  // тут я перевешиваю все указатели на токены

    fill_tokens_poison(tokens, tokens->size);

    //tree_verify(tokens->size);
    return TREE_OK;
}

static void update_tokens_ptrs(Node** items, size_t capacity, ptrdiff_t delta) {
    if (!items) return;

    for (int i = 0; i < capacity; i++) {
        items[i] += delta;
    }
}

void fill_tokens_poison(TokenList* tokens, size_t from) {
    for (size_t i = from; i < tokens->capacity; i++) tokens->items[i] = NULL;
}

static Node* create_new_node(TokenList* tokens, Lexer* p, NodeType type, NodeElem data, Node* left, Node* right) {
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

    if (tokens->size >= tokens->capacity) tokens_list_resize(tokens);
    tokens->items[tokens->size++] = n;

    return n;
}

static bool find_unary_func(const char* word, OpType* op) {
    for (int i = 0; i < NUMBER_OF_OPERATIONS; i++)
        if (op_info[i].max_children == 1 && strcmp(word, op_info[i].operation_ord) == 0) {
            *op = (OpType)i;
            return true;
        }
    return false;
}

void lexer_skip_ws(char* lex_pos) {
    while (lex_pos == ' ' || lex_pos == '\r' || lex_pos == '\t')
        lex_pos++;
}

bool lexer_skip_comments(Lexer* lex) {
    if (*lex->pos == '/' && *(lex->pos + 1) == '/') {
        lex->pos += 2;
        while (lex->pos != '\n') {
            lex->pos++;
        }
        lex->pos++;
        lex->line++;
        return true;
    }
    return false;
}

bool lexer_parse_num(Lexer* lex, TokenList* tokens) {
    if (*lex->pos == '.' || isdigit(*lex->pos)) {
        char* end = NULL;
        double v  = strtod(lex->pos, &end);
        if (end == lex->pos) {
            lex->err = ERROR_INVALID_NODE_CONTENT;
            //return NULL;
        }
        lex->pos   = end;
        NodeElem d = {.num_data = v};
        if (!create_new_node(tokens, lex, NUM_TYPE, d, NULL, NULL)) lex->err = TREE_BUFER_CORRYPTED;
        return true;
    }
    return false;
}

bool lexer_parse_word(Lexer* lex, TokenList* tokens) {
    char* c = lex->pos;
    if (isalpha((unsigned char)c) || c == '_') {
        char word[MAX_VAR_LEN];
        size_t len = 0;
        while (isalnum((unsigned char)*lex->pos) || *lex->pos == '_') {
            if (len + 1 >= MAX_VAR_LEN) {
                lex->err = TREE_VAR_WRONG_FORMAT;
                return NULL;
            }
            word[len++] = *lex->pos++;
        }
        word[len] = '\0';
        OpType op;
        if (find_unary_func(word, &op)) {  // sin, cos, ln, sqrt, print
            NodeElem d = {.op_data = op};
            return create_new_node(l, OP_TYPE, d, NULL, NULL);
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
}

tree_err_t lexer_tokenize(Tree* t, const char* name) {
    tree_err_t load_err = tree_load_to_bufer(t, name);
    if (load_err != TREE_OK) return load_err;

    Node** items     = calloc(15, sizeof(Node*));
    TokenList tokens = {.items = items, .size = 15, .capacity = 0};
    Lexer lex        = {.tree = t, .line = 0, .pos = t->bufer, .err = TREE_OK};

    while (*lex.pos != '\0') {
        lexer_skip_ws(lex.pos);

        if (lexer_skip_comments(&lex))
            continue;

        if (lexer_parse_num(&lex, &tokens)) {
            if (lex.err != TREE_OK) return lex.err;
            continue;
        }

        if (lexer_parse_word(&lex)) {
            if (lex.err != TREE_OK) return lex.err;
            continue;
        }

        if (lexer_parse_comparison(&lex))
            continue;

        if (lexer_parse_arithmetic(&lex))
            continue;

        if (lexer_compare_punct(&lex))
            continue;

        if (*lex.pos != '\0') {
            error_logging();
        }

        break;
    }

    /*t->root  = parse_program(&p);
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
    return tree_verify(t);*/

    // return tokens_verify(TokenList* tokens);
}