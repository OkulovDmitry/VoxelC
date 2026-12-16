#pragma once

#include <stdio.h>

#include "tree_errors.h"
#include "tree_fwd.h"

void tree_renumber(Tree* t);
void transplant(Tree* t, Node* u, Node* v);
void print_data(FILE* o, const Node* n, const VarTable* table);
void print_tex_data(FILE* o, const Node* n, const VarTable* table);
tree_err_t tree_load_to_bufer(Tree* t, const char* file_name);