#include "tree_traverse.h"

#include "list.h"
#include "my_assert.h"
#include "stdio.h"
#include "ast_defs.h"
#include "tree_errors.h"
#include "tree_ops.h"

/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* 5. Дополнительные функции                                                                                                 */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */
/* ========================================================================================================================= */

/* -------------- Вывод всех узлов в формате key: , data:  ------------ */
void printf_nodes_info(Node* n, VarTable* table) {
    printf("key: %i, data: ", n->key);
    print_data(stdout, n, table);
    printf("\n");
    if (n->left) printf_nodes_info(n->left, table);
    if (n->right) printf_nodes_info(n->right, table);
}

/* -------------- поиск самого левого узла -----------*/
Node* tree_min(Node* n) {
    ASSERT(n != NULL);
    while (n->left) n = n->left;
    return n;
}

/* -------------- поиск самого правого узла ------------- */
Node* tree_max(Node* n) {
    ASSERT(n != NULL);
    while (n->right) n = n->right;
    return n;
}

/* --------------------- поиск высоты дерева ---------------------- */
int tree_height(const Node* n) {
    if (!n) return 0;
    int height_left = 0, height_right = 0;
    if (n->left)
        height_left = tree_height(n->left);
    if (n->right)
        height_right = tree_height(n->right);

    return ((height_left > height_right) ? height_left : height_right) + 1;
}

/* ---------------------- поиск ширины дерева -------------------------*/
int bfs(const Tree* t) {
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));
    if (t->root == NULL) return 0;

    int width = 1;
    list_t queue;
    list_err_t err = list_ctor(&queue, t->size);
    ASSERT(err == LIST_OK);

    err = list_elem_push(&queue, t->root, queue.prev[0], NULL);
    ASSERT(err == LIST_OK);
    int prev_width = 1;
    int next_width = 0;

    while (prev_width != 0) {
        while (prev_width != 0) {
            size_t front      = queue.next[0];
            Node* p           = queue.data[front];
            Node* left_child  = p->left;
            Node* right_child = p->right;
            if (left_child != NULL) {
                list_elem_push(&queue, left_child, queue.prev[0], NULL);
                next_width++;
            }
            if (right_child != NULL) {
                list_elem_push(&queue, right_child, queue.prev[0], NULL);
                next_width++;
            }
            list_elem_pop(&queue, front);
            prev_width--;
        }
        if (next_width > width) width = next_width;
        prev_width = next_width;
        next_width = 0;
    }

    list_err_t list_err = list_dtor(&queue);
    ASSERT(list_err == LIST_OK);

    /* был root он один мы его записали в список и обновили width
    далее достаем root из очереди и пихаем туда ео детей и обновили width
    далее достаем правого ребенка и записываем туда его детей, достаем 

    то есть есть queue мы запоминаем число детей root - 2 и достаем ровно столько и кладем детей и считаем сколько кладем
    далее снова снимаем ровно столько сколлько запомнили и кладем новые и это значение снова запоминаем */

    return width;
}