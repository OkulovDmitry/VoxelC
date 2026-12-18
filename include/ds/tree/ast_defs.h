#pragma once

/*
 * ВАЖНО: указатели data.string_data валидны только до следующего вызова
 * tree_insert (который может вызвать realloc и сдвинуть буфер).
 * Если нужно хранить строку долго — делайте strdup.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* ------------------------- Режимы компиляции ----------------------------*/

#define TREE_DEBUG

#ifdef TREE_DEBUG
#    define TREE_PLACE_IN , const char *name, const char *function, const char *file, int line
#    define TREE_PLACE_OUT(l) , #l, __func__, __FILE__, __LINE__
#else
#    define TREE_PLACE_IN
#    define TREE_PLACE_OUT(l)
#endif

/* ------------------------------------------------------------------------- */

#define TREE_GV_MODE "ARCS"  // тип используемых стрелок в дампе дерева

#define VAR_POISON ((double)0x8BADF00DU)

enum {
    MAX_VARS          = 1000000,
    MAX_VAR_LEN       = 20,
    TREE_MAX_BUF_CAP  = 100000,
    MAX_NODE_LEN      = 1000,
    MAX_OF_NODES      = 1000,
    MAX_TREE_DESTROYS = 6000,
};

/* -------------------------------- Определение структуры дерева -------------------------------- */

typedef enum {
    // типы для обычного дерева - используется для акинатора например
    NON_TYPE    = 0,
    INT_TYPE    = 1,
    DOUBLE_TYPE = 2,
    STRING_TYPE = 3,
    CHAR_TYPE   = 4,
    // типы для дифференциатора
    NUM_TYPE = 5,
    VAR_TYPE = 6,
    OP_TYPE  = 7,
    NUMBER_OF_TYPES,
} NodeType;

typedef enum {
    OP_ADD   = 0,
    OP_SUB   = 1,
    OP_MUL   = 2,
    OP_DIV   = 3,
    OP_SIN   = 4,
    OP_COS   = 5,
    OP_LN    = 6,
    OP_POW   = 7,
    OP_ASS   = 8,
    OP_SEQ   = 9,
    OP_SQRT  = 10,
    OP_LOG   = 11,
    OP_MINE  = 12,
    OP_IF    = 13,
    OP_ELSE  = 14,
    OP_WHILE = 15,
    OP_RET   = 16,
    OP_EQ    = 17,
    OP_NEQ   = 18,
    OP_LT    = 19,
    OP_GT    = 20,
    OP_LE    = 21,
    OP_GE    = 22,
    OP_FUNC  = 23,
    OP_CALL  = 24,
    OP_ARG   = 25,
    NUMBER_OF_OPERATIONS,
} OpType;

typedef struct OpInfo {
    const char* operation_ord;
    const char* operation_tex;
    int priority;
    int min_children;  // 1 для унарных и 2 для бинарных
    int max_children;  // 1 для sin условно и 2 для бинарных и 2 для +/-
} OpInfo;

extern const OpInfo op_info[NUMBER_OF_OPERATIONS];

typedef enum {
    KW_BUILD_WORLD  = 0,
    KW_VOXEL        = 1,
    KW_IF_SOLID     = 2,
    KW_IF_AIR       = 3,
    KW_RENDER_WHILE = 4,
    KW_FUNC         = 5,
    KW_SAVE_WORLD   = 6,
    KW_SQRT         = 7,
    KW_LOG          = 8,
    KW_MINE         = 9,
    KW_PLACE        = 10,
    KW_FILL_LINE    = 11,
    KW_RENDER       = 12,
    KW_CLEAR        = 13,
    KW_WAIT         = 14,
    NUMBER_OF_KEYWORDS,
} KeywordId;

typedef struct KeywordInfo {
    const char* name;
    KeywordId id;
    bool is_builtin_func;
} KeywordInfo;

extern const KeywordInfo keywords_info[NUMBER_OF_KEYWORDS];

typedef union NodeElem {
    // обычный элемент дерева
    int int_data;
    double double_data;
    char* string_data;
    char char_data;
    // элемент дерева дифференциатора
    double num_data;
    size_t var_data;  // индекс в VarTable
    OpType op_data;
} NodeElem;

typedef struct Node {
    int key;
    NodeType type;
    NodeElem data;
    struct Node* left;
    struct Node* right;
    struct Node* head;
} Node;

typedef struct {
    char name[MAX_VAR_LEN];  // единый буфер всех строк дерева
    double value;            // в будущем для построения графиков и вычисления производной в точке
    Node* expr;              // если переменная это функция (типа f = sin(x) + ln(y^2)), то expr хранит указатель на дерево с самой функцией
} Variable;

typedef struct VarTable {
    Variable* vars;
    size_t size;      // сколько записано переменных
    size_t capacity;  // сколько вмещается переменных
} VarTable;

typedef struct Tree {
    Node* root;
    size_t size;
    char* bufer;
    size_t buf_used;
    size_t buf_cap;
    // для дифференциатора
    VarTable* var_table;
#ifdef TREE_DEBUG
    const char* name;
    const char* function;
    const char* file;
    int line;
#endif
} Tree;

/* ---------------------------------------------------------------------------------------------------------*/