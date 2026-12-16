#pragma once

#include "tree_errors.h"
#include "tree_fwd.h"

tree_err_t backend_compile_asm(const Tree* t, const char* out_asm_path);