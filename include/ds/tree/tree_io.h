#pragma once

#include "tree_errors.h"
#include "tree_fwd.h"

/* ---------------------- Принятия файла с постфиксным и инфиксным заданием дерева --------------------- */
tree_err_t infix_read(Tree* t, const char* name);