#pragma once

#include <stddef.h>

#include "tree_errors.h"
#include "tree_fwd.h"

typedef struct {
    Node** items;
    size_t size;
    size_t capacity;
} TokenList;

tree_err_t lexer_tokenize(Tree* t, const char* name, TokenList* out_tokens);
void token_list_destroy(TokenList* tokens);