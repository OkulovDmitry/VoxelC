#pragma once

#include "tree_errors.h"
#include "tree_fwd.h"

#define GV_BG "#1B1F24"    // фон
#define GV_TEXT "#E6EDF3"  // текст

/* ---- Инициализация html файла с истроией дерева ----*/
void tree_log_init();

const char* get_random_eval_phrase(void);
const char* get_random_diff_phrase(void);
const char* get_random_simp_phrase(void);
void fail_generation(const char* dump_name, Tree* t, const char* func_name);

/* --------------- Определение всех дампов ------------------ */
void tree_dump_hook(const char* tree, void* ctx);

void infix_tree_dump(const char* name, const Tree* t);
void latex_tree_dump(const char* name, const Tree* t, const char* comment);
void latex_dump_init(const char* name);
void latex_dump_close(const char* name);
tree_err_t tree_dump_graph_at(const char* base_name, const Tree* tree,
                              const char* call_file, int call_line, const char* call_func);
#define tree_dump_graph(base, tree) tree_dump_graph_at((base), (tree), __FILE__, __LINE__, __func__)