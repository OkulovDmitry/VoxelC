#pragma once

#include <stddef.h>
#include <stdio.h>

#include "tree_errors.h"
#include "tree_fwd.h"

#define CHECK_ERR()                       \
    do {                                  \
        if (*err != TREE_OK) return NULL; \
    } while (0)

/* -------------------- Верификаторы узла и дерева ------------------- */
tree_err_t verify_node(Node* n, const int* lo, const int* hi, size_t* count, size_t limit, size_t var_cap);
tree_err_t tree_verify(const Tree* t);