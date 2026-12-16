#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <tree_dump.h>

#include "dot_tree_generation.h"
#include "my_assert.h"
#include "ast_defs.h"
#include "tree_ops.h"

int get_priority(const Node* n) {
    return op_info[n->data.op_data].priority;
}

/* ---------- дамп узла в обычный .txt файл --------- */
static void infix_dump_node(FILE* o, const Node* n, int* min_prior, size_t* budget, VarTable* table) {
    if (!n) {
        fputs("nil", o);
        return;
    }

    if (*budget == 0) { /* цикл или битый size */
        fputs("...", o);
        return;
    }

    if (*min_prior < 0) {
        fprintf(o, "\nERROR OF TREE PRINT: WRONG MIN PRIORITY FOR NODE: %i - priority, %i - node\n", *min_prior, n->key);
        return;
    }
    (*budget)--;

    /* листья - переменные и константы*/
    if (n->type == NUM_TYPE || n->type == VAR_TYPE) {
        if (n->type == NUM_TYPE && n->data.num_data < 0 && *min_prior > 0) {
            fputc('(', o);
            print_data(o, n, table);
            fputc(')', o);
        } else {
            print_data(o, n, table);
        }
        return;
    }

    /* унарные функции с приоритетом 4 */
    if (n->type == OP_TYPE && op_info[n->data.op_data].priority == 4) {
        print_data(o, n, table);
        fputc('(', o);
        if (n->right) {
            *min_prior = 0;
            infix_dump_node(o, n->right, min_prior, budget, table);
        } else
            fprintf(o, "nil");
        fputc(')', o);
        return;
    }

    int node_priority = get_priority(n);

    /* бинарные операции */
    bool need_brackets = (node_priority < *min_prior);
    if (need_brackets) fputc('(', o);

    if ((n->data.op_data == OP_SUB || n->data.op_data == OP_ADD) && n->left == NULL) {
        print_data(o, n, table);
        *min_prior = node_priority + 1;
        infix_dump_node(o, n->right, min_prior, budget, table);
    } else {
        int left_prior = (n->data.op_data == OP_POW) ? node_priority + 1 : node_priority;
        infix_dump_node(o, n->left, &left_prior, budget, table);

        print_data(o, n, table);

        int right_prior = (n->data.op_data == OP_SUB || n->data.op_data == OP_POW || n->data.op_data == OP_DIV) ? node_priority + 1 : node_priority;
        infix_dump_node(o, n->right, &right_prior, budget, table);

        if (need_brackets) fputc(')', o);
    }
}

/* -------------------- дамп дерева в .txt ----------------- */
void infix_tree_dump(const char* name, const Tree* t) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));

    FILE* o;
    if (strcmp(name, "stderr") == 0) {
        o = stderr;
    } else if (strcmp(name, "stdout") == 0) {
        o = stdout;
    } else {
        o = fopen(name, "w");
        ASSERT_MSG(o != NULL, tree_strerror(NULL_PTR));
    }

    size_t budget = t->size;
    //fprintf(o, "tree(size = %zu): ", t->size);
    int min_prior = 0;
    infix_dump_node(o, t->root, &min_prior, &budget, t->var_table);
    fputc('\n', o);

    if (o != stderr && o != stdout) fclose(o);
}

/* ----------------------- заменяет спец. символы html на безопасные текстовые коды - html-сущности ------------------------*/
static void html_escape(FILE* o, const char* s) {
    for (; *s; s++) {
        switch (*s) {
            case '&':
                fputs("&amp;", o);
                break;
            case '<':
                fputs("&lt;", o);
                break;
            case '>':
                fputs("&gt;", o);
                break;
            default:
                fputc(*s, o);
        }
    }
}

/* ------------------------ выбор функции дампа при падении assert -------------------- */
void tree_dump_hook(const char* name, void* ctx) {
    tree_dump_graph(name, (const Tree*)ctx);
}

/* ---------------------------------------- дамп дерева в html с записью позиции где произошел вызов -------------------------------------*/
tree_err_t tree_dump_graph_at(const char* base_name, const Tree* tree,
                              const char* call_file, int call_line, const char* call_func) {
    if (tree == NULL || base_name == NULL) return TREE_NULL_PTR;

    char dot[256], svg[256];
    char dot_comm[256], svg_comm[256];
    snprintf(dot, sizeof(dot), "../dot/%s_ortho.dot", base_name);
    snprintf(svg, sizeof(svg), "../svg/%s_ortho.svg", base_name);
    snprintf(dot_comm, sizeof(dot_comm), "./logs/dot/%s_ortho.dot", base_name);
    snprintf(svg_comm, sizeof(svg_comm), "./logs/svg/%s_ortho.svg", base_name);
    tree_err_t err;

    static int dump_id = 0;
    dump_id++;

    FILE* out = fopen(dot_comm, "w");
    if (out == NULL) return TREE_IO_ERROR;

    FILE* log_file = fopen("logs/html/log.html", "a");
    if (log_file == NULL) {
        fclose(out);
        return TREE_IO_ERROR;
    }

    const char* mode_str = TREE_GV_MODE;
    fprintf(log_file, "<div class=\"dump-card\">\n");
    fprintf(log_file,
            "  <div class=\"meta\">Dump called from <span class=\"meta-func\">%s()</span> "
            "at <span class=\"meta-file\">%s:%d</span></div>\n",
            call_func, call_file, call_line);
#ifdef TREE_DEBUG
    fprintf(log_file,
            "  <div class=\"meta\">Tree <span class=\"meta-func\">%s</span> created in "
            "<span class=\"meta-func\">%s()</span> at <span class=\"meta-file\">%s:%d</span></div>\n",
            tree->name ? tree->name : "?",
            tree->function ? tree->function : "?",
            tree->file ? tree->file : "?",
            tree->line);
#endif  // печать места создания дерева

    const char* fail_file;
    const char* fail_func;
    const char* fail_expr;
    int fail_line;
    if (assert_get_place(&fail_file, &fail_line, &fail_func, &fail_expr)) {
        fprintf(log_file, "  <div class=\"error\"><b>ASSERT FAILED</b> at %s:%d in %s()<br>condition: <code>",
                fail_file, fail_line, fail_func);
        html_escape(log_file, fail_expr);
        fprintf(log_file, "</code></div>\n");
    }  // печать места падения

    fprintf(log_file, "  <div class=\"meta\"><strong>DUMP #%d</strong> | Mode: <span class=\"meta-func\">%s</span> | File: <span class=\"meta-file\">%s</span></div>\n",
            dump_id, mode_str, svg_comm);
    fprintf(log_file, "  <table class=\"stats-table\">\n");
    if (tree->root != NULL) {
        fprintf(log_file,
                "    <tr>"
                "<td class=\"var-name\">Size:</td><td class=\"var-val\">%zu</td>"
                "<td class=\"var-name\">Key of root:</td><td class=\"var-val\">%d</td>"
                "<td class=\"var-name\">Data of root:</td><td class=\"var-val\">",
                tree->size, tree->root->key);
        print_data(log_file, tree->root, tree->var_table);
        fprintf(log_file, "</td>");
        if (tree->root->left != NULL) {
            fprintf(log_file,
                    "<td class=\"var-name\">Key of left child:</td><td class=\"var-val\">%d</td>", tree->root->left->key);
        }
        if (tree->root->right != NULL) {
            fprintf(log_file,
                    "<td class=\"var-name\">Key of right child:</td><td class=\"var-val\">%d</td>", tree->root->right->key);
        }
    } else {
        fprintf(log_file, "    <tr><td class=\"var-name\">Size:</td><td class=\"var-val\">0 (Empty tree)</td>\n");
    }
    fprintf(log_file, "</tr>\n");
    fprintf(log_file, "  </table>\n");

    // ============================ заголовок =========================
    fprintf(out, "digraph tree {\n");
    const char* splines = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? "ortho" : "true";
    double nodesep      = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? 2.0 : 1.6;
    double ranksep      = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? 2.5 : 1.5;
    fprintf(out, "  graph [dpi=110, bgcolor=\"" GV_BG
                 "\", splines=%s, pad=0.5,"
                 " nodesep=%.1f, ranksep=%.1f];\n",
            splines, nodesep, ranksep);
    fprintf(out, "  node  [shape=rectangle, style=\"rounded,filled\", fontcolor=\"" GV_TEXT
                 "\","
                 " fontsize=30, width=6.2, height=2.5, penwidth=3];\n");
    fprintf(out, "  edge  [penwidth=2, arrowsize=1.0];\n");

    //==================================================================================

    // ============================== ячейки ==========================
    int qur_num = 0;
    err         = node_dump_graph(tree, tree->root, &qur_num, out);
    ASSERT(err == TREE_OK);

    // =========================== стрелки ============================
    qur_num = 0;
    err     = arrow_dump_graph(tree->root, &qur_num, out);
    ASSERT(err == TREE_OK);

    // =========== все ячейки строятся сверху вниз ================
    fprintf(out, "  { rank=TB;");
    for (size_t i = 0; i < tree->size; i++) fprintf(out, " cell%zu;", i);
    fprintf(out, " }\n");

    fprintf(out, "}\n");
    fclose(out);

    // ================================ запуск dot ===================================
    char cmd[1024] = {0};
    snprintf(cmd, sizeof(cmd), "dot -Tsvg \"%s\" -o \"%s\"", dot_comm, svg_comm);
    if (system(cmd) != 0) {
        fprintf(log_file, "  <div style=\"color: #e06c75; font-weight: bold;\">[ERROR] Graphviz generation failed!</div>\n");
        fprintf(log_file, "</div>\n");  // Закрываем dump-card
        fclose(log_file);
        return TREE_DOT_CANT_OPEN;
    }

    fprintf(log_file, "  <div class=\"graph-container\">\n");
    fprintf(log_file, "    <img src=\"%s\" alt=\"List State\">\n", svg);
    fprintf(log_file, "  </div>\n");
    fprintf(log_file, "</div>\n");  // Закрываем dump-card

    fclose(log_file);

    return TREE_OK;
}

/* -------------------------- генерация заголовка html файла ------------------------------*/
void tree_log_init() {
    FILE* log = fopen("logs/html/log.html", "w");
    if (!log) return;

    /* 1 строка - говорит браузеру чт осейчас будет современный HTML5 и его нужно читать по актуальным правилам
       meta - это для текста на русском
       4 строка - задает текст, который будет написан на самой вкладке в браузере рядом с иконкой
       далее в стайле задается правила внешнего вида для тегов:
           выбираем тег боди и пишем условия: цвета окружения текста отступы и прочее
           далее следующий тег - натсройка внешнего вида главного заголовка страницы и самой карточки дампа
           и следующий тег - натсройка дампа самой картинки
           и далее настройка текста внутри карточки  - где и почему вызван дамп, таблички с переменными окраска и прочее
           и завершающий блок - чтобы картинка не ломала верстку и читалась на темном фоне
       */

    fprintf(log,
            "<!DOCTYPE html>\n"
            "<html>\n<head>\n"
            " <meta charset=\"UTF-8\">\n"
            " <title>Tree Lifecycle Log</title>\n"
            "<style>\n"
            "   body {\n"
            "       font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;\n"
            "       background-color: #13161A;\n"
            "       color: #C9D1D9;\n"
            "       padding: 30px;\n"
            "       margin: 0;\n"
            "   }\n"
            "   h1 {\n"
            "       color: #F0F6FC;\n"
            "       border-bottom: 2px solid #30363D;\n"
            "       padding-bottom: 10px;\n"
            "   }\n"
            "   .dump-card {\n"
            "       background-color: #1E232A;\n"
            "       border: 1px solid #30363D;\n"
            "       border-left: 5px solid #58A6FF;\n"
            "       border-radius: 6px;\n"
            "       padding: 20px;\n"
            "       margin-bottom: 25px;\n"
            "       box-shadow: 0 4px 6px rgba(0,0,0,0.3);\n"
            "   }\n"
            "   .meta {\n"
            "       font-size: 0.95em;\n"
            "       color: #85c1e9;\n"
            "       margin-bottom: 10px;\n"
            "   }\n"
            "   .meta-func { color: #dcdcaa; font-weight: bold; }\n"
            "   .meta-file { color: #ce9178; }\n"
            "   .stats-table {\n"
            "       border-collapse: collapse;\n"
            "       margin: 10px;\n"
            "   }\n"
            "   .stats-table td {\n"
            "       padding: 4px 15px 4px 0;\n"
            "   }\n"
            "   .var-name { color: #9cdcfe; font-weight: bold; }\n"
            "   .var-val { color: #b5cea8; }\n"
            " .graph-container {\n"
            "   position: relative;\n"
            "   background-color: #1B1F24;\n"
            "   border: 1px solid #30363D;\n"
            "   border-radius: 4px;\n"
            "   margin-top: 15px;\n"
            "   width: 100%%;\n"
            "   height: 75vh;\n"
            "   overflow: hidden;\n"
            "   cursor: grab;\n"
            " }\n"
            "    img {\n"
            "        max-width: 100%%;\n"
            "        max-height: 85vh;\n"
            "        height: auto;\n"
            "    }\n"
            "    img.zoomed {\n"
            "        max-width: none;\n"
            "        max-height: none;\n"
            "        cursor: zoom-out;\n"
            "    }\n"
            "       /* темный скроллбар */\n"
            "       ::-webkit-scrollbar {\n"
            "           width: 10px;\n"
            "           height: 10px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-track {\n"
            "           background: #16191E;\n"
            "           border-radius: 4px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-thumb {\n"
            "           background: #38414D;\n"
            "           border-radius: 4px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-thumb:hover {\n"
            "           background: #555555;\n"
            "    }\n"
            "    .error {\n"
            "        background-color: #3a1d1d;\n"
            "        border-left: 5px solid #f85149;\n"
            "        color: #ffb4ae;\n"
            "        padding: 10px 15px;\n"
            "        margin: 15px 0;\n"
            "        border-radius: 4px;\n"
            "   }\n"
            "</style>\n"
            "<script>\n"
            "document.addEventListener('DOMContentLoaded', () => {\n"
            "  document.querySelectorAll('.graph-container').forEach(container => {\n"
            "    const img = container.querySelector('img');\n"
            "    if (!img) return;\n"
            "    const hint = document.createElement('div');\n"
            "    hint.className = 'zoom-hint';\n"
            "    hint.textContent = 'Щипок / Ctrl+колесо: зум | Свайп 2 пальцами / ЛКМ: двигать | Двойной клик: сброс';\n"
            "    container.appendChild(hint);\n"
            "\n"
            "    let scale = 1, panX = 0, panY = 0;\n"
            "    let isDragging = false, startX = 0, startY = 0;\n"
            "\n"
            "    const update = () => {\n"
            "      img.style.transform = `translate(${panX}px, ${panY}px) scale(${scale})`;\n"
            "    };\n"
            "\n"
            "    container.addEventListener('wheel', e => {\n"
            "      e.preventDefault();\n"
            "      if (e.ctrlKey) {\n"
            "        const rect = container.getBoundingClientRect();\n"
            "        const xs = (e.clientX - rect.left - panX) / scale;\n"
            "        const ys = (e.clientY - rect.top - panY) / scale;\n"
            "        const clampedDelta = Math.max(-25, Math.min(25, e.deltaY));\n"
            "        const zoomFactor = Math.exp(-clampedDelta * 0.003);\n"
            "        const newScale = Math.min(Math.max(0.2, scale * zoomFactor), 10);\n"
            "        panX = e.clientX - rect.left - xs * newScale;\n"
            "        panY = e.clientY - rect.top - ys * newScale;\n"
            "        scale = newScale;\n"
            "      } else {\n"
            "        panX -= e.deltaX;\n"
            "        panY -= e.deltaY;\n"
            "      }\n"
            "      update();\n"
            "    }, { passive: false });\n"
            "\n"
            "    container.addEventListener('mousedown', e => {\n"
            "      if (e.button !== 0) return;\n"
            "      isDragging = true;\n"
            "      startX = e.clientX - panX;\n"
            "      startY = e.clientY - panY;\n"
            "    });\n"
            "\n"
            "    window.addEventListener('mousemove', e => {\n"
            "      if (!isDragging) return;\n"
            "      panX = e.clientX - startX;\n"
            "      panY = e.clientY - startY;\n"
            "      update();\n"
            "    });\n"
            "\n"
            "    window.addEventListener('mouseup', () => { isDragging = false; });\n"
            "\n"
            "    container.addEventListener('dblclick', () => {\n"
            "      scale = 1; panX = 0; panY = 0;\n"
            "      update();\n"
            "    });\n"
            "  });\n"
            "});\n"
            "</script>\n"
            "</head>\n<body>\n<h1>Tree Execution History</h1>\n");
    fclose(log);
}

void fail_generation(const char* dump_name, Tree* t, const char* func_name) {
    if (!strcmp(dump_name, "stdout")) {
        printf("Something went wrong while generating the response. Please try again later.");
        fflush(stdout);
        tree_dump_graph_at("ERROR", t, __FILE__, __LINE__, func_name);
        _Exit(1);
    } else {
        FILE* dump_file = fopen(dump_name, "a");
        fprintf(dump_file, "Something went wrong while generating the response. Please try again later.");
        fflush(dump_file);
        fclose(dump_file);
        tree_dump_graph_at("ERROR", t, __FILE__, __LINE__, func_name);
        _Exit(1);
    }
}