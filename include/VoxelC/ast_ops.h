#pragma once

#include <stdbool.h>

#include "tree_errors.h"
#include "tree_fwd.h"

Node* clone_into(const Node* src, Tree* dst, tree_err_t* err);
tree_err_t copy_vartable(const VarTable* src, VarTable* dst);
bool is_null(const Node* n);
bool is_one(const Node* n);
bool is_zero(const Node* n);
bool is_num(const Node* n);
bool is_mul(const Node* n);
bool is_unary_operation(const Node* u, int op);
bool is_binary_operation(int op);
void unwrap_last_stmt(Node** root);
