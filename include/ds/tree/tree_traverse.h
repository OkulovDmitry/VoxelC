#pragma once

#include "tree_fwd.h"

/* ---- Дополнительные функции ---- */
void printf_nodes_info(Node* n, VarTable* table); // вывод информации об узлах
Node* tree_min(Node* n);                          // поиск минимального узла (самый левый)
Node* tree_max(Node* n);                          // поиск максималного узла (самый правый)
int tree_height(const Node* n);                   // нахождение высоты дерева
int bfs(const Tree* t);                           // нахождение ширины дерева - максимальное число узлов на одном уровне