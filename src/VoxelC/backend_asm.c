#include "backend_asm.h"

#include <stdio.h>
#include <stdlib.h>

#include "ast_defs.h"
#include "ast_ops.h"
#include "my_assert.h"
#include "tree_core.h"

#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define OP_(node) ((node)->data.op_data)
#define VAL_(node) ((node)->data.num_data)
#define VAR_(node) ((node)->data.var_data)

typedef struct {
    FILE* out;  // сбда пишем ассемблерный код
    const Tree* tree;
    int next_label_id;  // счетчик для генерации уникальных имен меток
    tree_err_t err;
} AsmGen;

static tree_err_t emit_cond_false_jump(AsmGen* gen, const Node* cond, const char* false_label);
static tree_err_t emit_stmt(AsmGen* gen, const Node* node);

tree_err_t backend_compile_asm(const Tree* t, const char* out_asm_path) {
    ASSERT_MSG(t != NULL, "Tree pointer is null");
    ASSERT_MSG(out_asm_path != NULL, "Output asm path is NULL");

    //printf("I was here\n");

    if (!t->root) return TREE_NULL_PTR;

    //printf("I was ere\n");

    FILE* out = fopen(out_asm_path, "w");
    if (!out) return ERROR_NULL_FILE;

    //printf("I fopen file\n");

    AsmGen gen = {
        .out           = out,
        .tree          = t,
        .next_label_id = 1,
        .err           = TREE_OK,
    };

    emit_stmt(&gen, t->root);
    fprintf(out, "HLT\n");

    fclose(out);

    //printf("I do everything\n");

    return gen.err;
}

static tree_err_t emit_expr(AsmGen* gen, const Node* node);

static tree_err_t emit_unary(AsmGen* gen, const Node* node) {
    OpType op = OP_(node);

    if (op == OP_ADD) {
        return emit_expr(gen, R_(node));
    }
    if (op == OP_SUB) {
        fprintf(gen->out, "PUSH 0\n");
        emit_expr(gen, R_(node));
        fprintf(gen->out, "SUB\n");
        return gen->err;
    }

    emit_expr(gen, R_(node));
    if (gen->err != TREE_OK) return gen->err;

    switch (op) {
        case OP_SQRT:
            fprintf(gen->out, "SQRT\n");
            break;
        case OP_LOG:
            fprintf(gen->out, "OUT\n");
            break;
        default:
            printf("First type of corrypted\n");
            gen->err = TREE_CORRYPTED;
            break;
    }

    return gen->err;
}

static tree_err_t emit_binary(AsmGen* gen, const Node* node) {
    emit_expr(gen, L_(node));
    emit_expr(gen, R_(node));
    if (gen->err != TREE_OK) return gen->err;

    switch (OP_(node)) {
        case OP_ADD:
            fprintf(gen->out, "ADD\n");
            break;
        case OP_SUB:
            fprintf(gen->out, "SUB\n");
            break;
        case OP_MUL:
            fprintf(gen->out, "MUL\n");
            break;
        case OP_DIV:
            fprintf(gen->out, "DIV\n");
            break;
        default:
            printf("second type of corrypted\n");
            gen->err = TREE_CORRYPTED;
            break;
    }
    return gen->err;
}

static tree_err_t emit_expr(AsmGen* gen, const Node* node) {
    if (!node || gen->err != TREE_OK) return gen->err;

    if (node->type == NUM_TYPE) {
        fprintf(gen->out, "PUSH %lg\n", VAL_(node));
        return TREE_OK;
    }

    if (node->type == VAR_TYPE) {
        const char* var_name = gen->tree->var_table->vars[VAR_(node)].name;
        fprintf(gen->out, "PUSH [%zu] ; %s\n", VAR_(node), var_name);
        return TREE_OK;
    }

    if (node->type == OP_TYPE) {
        if (is_unary_operation(L_(node), OP_(node))) return emit_unary(gen, node);
        if (is_binary_operation(OP_(node))) return emit_binary(gen, node);
    }

    printf("Third type of corrypted\n");
    gen->err = TREE_CORRYPTED;
    return gen->err;
}

static tree_err_t emit_assign(AsmGen* gen, const Node* node) {
    const Node* var_node  = L_(node);
    const Node* expr_node = R_(node);

    if (!var_node || var_node->type != VAR_TYPE || !expr_node) {
        printf("Fouths type of corrypted\n");
        gen->err = TREE_CORRYPTED;
        return gen->err;
    }

    emit_expr(gen, expr_node);
    const char* var_name = gen->tree->var_table->vars[VAR_(var_node)].name;
    fprintf(gen->out, "POP [%zu] ; %s\n", VAR_(var_node), var_name);
    return gen->err;
}

static tree_err_t emit_if(AsmGen* gen, const Node* node) {
    int label_id        = gen->next_label_id++;
    char else_label[32] = {0};
    char end_label[32]  = {0};
    snprintf(else_label, sizeof(else_label), "ELSE_%d", label_id);
    snprintf(end_label, sizeof(end_label), "ENDIF_%d", label_id);

    const Node* cond_node = L_(node);
    const Node* body_node = R_(node);

    if (body_node && body_node->type == OP_TYPE && OP_(body_node) == OP_ELSE) {
        emit_cond_false_jump(gen, cond_node, else_label);
        emit_stmt(gen, L_(body_node));
        fprintf(gen->out, "JMP %s\n", end_label);
        fprintf(gen->out, "%s:\n", else_label);
        emit_stmt(gen, R_(body_node));
        fprintf(gen->out, "%s:\n", end_label);
    } else {
        emit_cond_false_jump(gen, cond_node, end_label);
        if (body_node) emit_stmt(gen, body_node);
        fprintf(gen->out, "%s:\n", end_label);
    }

    return gen->err;
}

static tree_err_t emit_stmt(AsmGen* gen, const Node* node) {
    if (!node || gen->err != TREE_OK) return gen->err;

    if (node->type == OP_TYPE) {
        switch (OP_(node)) {
            case OP_SEQ:
                emit_stmt(gen, L_(node));
                emit_stmt(gen, R_(node));
                return gen->err;

            case OP_ASS:
                return emit_assign(gen, node);

            case OP_IF:
                return emit_if(gen, node);

            case OP_LOG:
                emit_expr(gen, R_(node));
                fprintf(gen->out, "OUT\n");
                return gen->err;

            case OP_MINE:
                const Node* var_node = R_(node);
                const char* var_name = gen->tree->var_table->vars[VAR_(var_node)].name;
                fprintf(gen->out, "IN\n");
                fprintf(gen->out, "POP [%zu] ; %s\n", VAR_(var_node), var_name);
                return gen->err;

            case OP_WHILE:
                int label_id = gen->next_label_id++;

                char label_start[64] = {0};
                char label_end[64]   = {0};
                snprintf(label_start, sizeof(label_start), "WHILE_START%d", label_id);
                snprintf(label_end, sizeof(label_end), "WHILE_END%d", label_id);

                fprintf(gen->out, "%s:\n", label_start);
                emit_cond_false_jump(gen, L_(node), label_end);
                emit_stmt(gen, R_(node));
                fprintf(gen->out, "JMP %s\n", label_start);
                fprintf(gen->out, "%s:\n", label_end);
                return gen->err;

            case OP_RET:
                emit_expr(gen, R_(node));
                fprintf(gen->out, "POP DX\n");
                fprintf(gen->out, "HLT\n");
                return gen->err;

            default:
                break;
        }
    }

    return emit_expr(gen, node);
}

static const char* inverted_jump_cmd(OpType cmp_op) {
    switch (cmp_op) {
        case OP_EQ:
            return "JNE";
        case OP_NEQ:
            return "JE";
        case OP_LT:
            return "JAE";
        case OP_GT:
            return "JBE";
        case OP_LE:
            return "JA";
        case OP_GE:
            return "JB";
        default:
            return NULL;
    }
}

static tree_err_t emit_cond_false_jump(AsmGen* gen, const Node* cond, const char* false_label) {
    if (!cond || gen->err != TREE_OK) return gen->err;

    if (cond->type == OP_TYPE) {
        const char* jmp_cmd = inverted_jump_cmd(OP_(cond));
        if (jmp_cmd != NULL) {
            emit_expr(gen, L_(cond));
            emit_expr(gen, R_(cond));
            fprintf(gen->out, "%s %s\n", jmp_cmd, false_label);
            return gen->err;
        }
    }

    emit_expr(gen, cond);
    fprintf(gen->out, "PUSH 0\n");
    fprintf(gen->out, "JE %s\n", false_label);
    return gen->err;
}