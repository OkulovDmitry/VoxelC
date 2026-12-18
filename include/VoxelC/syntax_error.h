#pragma once

#include <stddef.h>

#include "tree_fwd.h"

void report_syntax_error(const Tree* t, const char* file_name, size_t line, const char* msg);
