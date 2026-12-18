#include "syntax_error.h"

#include <stdio.h>

#include "tree_core.h"

void report_syntax_error(const Tree* t, const char* file_name, size_t line, const char* msg) {
    if (line == 0) line = 1;
    fprintf(stderr, "\n\033[1;31m[VoxelC/ERROR] %s:%zu: Syntax Error:\033[0m %s\n",
            file_name ? file_name : "<overworld>", line, msg);

    if (!t || !t->bufer) return;

    const char* line_start = t->bufer;
    size_t cur_line        = 1;

    while (*line_start != '\0' && cur_line < line) {
        if (*line_start == '\n') cur_line++;
        line_start++;
    }

    const char* line_end = line_start;
    while (*line_end != '\0' && *line_end != '\n' && *line_end != '\r') {
        line_end++;
    }

    int len = (int)(line_end - line_start);
    fprintf(stderr, " %4zu | %.*s\n", line, len, line_start);
    fprintf(stderr, "      | \033[1;32m^<--[HERE] corrupted block detected\033[0m\n\n");
}
