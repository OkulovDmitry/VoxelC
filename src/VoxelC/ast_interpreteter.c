#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "ast_defs.h"
#include "ast_interpretator.h"
#include "ast_ops.h"
#include "my_assert.h"
#include "tree_core.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include "tree_validate.h"

#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define OP_(node) ((node)->data.op_data)
#define VAL_(node) ((node)->data.num_data)
#define VAR_(node) (p->tree->var_table->vars[(node)->data.var_data].value)
#define VAR_EXPR_(node) (p->tree->var_table->vars[(node)->data.var_data].expr)

typedef struct Counter {
    Tree* tree;
    tree_err_t err;
    bool can_count;
} Counter;

static double count_binary(OpType op, double a, double b) {
    switch (op) {
        case OP_ADD:
            return a + b;
        case OP_SUB:
            return a - b;
        case OP_MUL:
            return a * b;
        case OP_DIV:
            if (b == 0.0) return false;
            return a / b;
        case OP_POW:
            return pow(a, b);
        case OP_EQ:
            return fabs(a - b) < 1e-12 ? 1.0 : 0.0;
        case OP_NEQ:
            return fabs(a - b) >= 1e-12 ? 1.0 : 0.0;
        case OP_LT:
            return a < b ? 1.0 : 0.0;
        case OP_GT:
            return a > b ? 1.0 : 0.0;
        case OP_LE:
            return a <= b ? 1.0 : 0.0;
        case OP_GE:
            return a >= b ? 1.0 : 0.0;

        default:
            printf("third zero\n");
            return 0;
    }
}

static double count_unary(OpType op, double a) {
    switch (op) {
        case OP_ADD:
            return a;
        case OP_SUB:
            return -a;
        case OP_SIN:
            return sin(a);
        case OP_COS:
            return cos(a);
        case OP_LN:
            return log(a);
        case OP_SQRT:
            return sqrt(a);
        case OP_LOG:
            printf("%g\n", a);
            return a;
        default:
            return a;
    }
}

static tree_err_t count_node(Counter* p, Node* n, double* count) {
    if (!n || !p || !count) return TREE_OK;
    if (p->err != TREE_OK) {
        return p->err;
    }

    if (n->type == NUM_TYPE) {
        *count = VAL_(n);
        return TREE_OK;
    }

    if (n->type == VAR_TYPE) {
        if (isnan(VAR_(n))) {
            p->can_count = false;
            return TREE_OK;
        }
        *count = VAR_(n);
        return TREE_OK;
    }

    if (n->type == OP_TYPE) {
        if (n->data.op_data == OP_SEQ || n->data.op_data == OP_ASS ||
            n->data.op_data == OP_IF || n->data.op_data == OP_ELSE ||
            n->data.op_data == OP_MINE || n->data.op_data == OP_WHILE) {
            p->can_count = false;
            return TREE_OK;
        }

        double left_val  = 0;
        double right_val = 0;
        if (L_(n)) {
            p->err = count_node(p, L_(n), &left_val);
            if (p->err || !p->can_count) return p->err;
        }
        if (R_(n)) {
            p->err = count_node(p, R_(n), &right_val);
            if (p->err || !p->can_count) return p->err;
        }

        if (is_unary_operation(L_(n), OP_(n))) {
            *count = count_unary(OP_(n), right_val);
            return TREE_OK;
        } else if (is_binary_operation(OP_(n))) {
            if (OP_(n) == OP_DIV && fabs(right_val) < 1e-12) {
                p->can_count = false;
                return TREE_OK;
            }
            *count = count_binary(OP_(n), left_val, right_val);
            return TREE_OK;
        }
    }

    return TREE_CORRYPTED;
}

static tree_err_t eval_stmt(Node** node_ptr, Counter* p, const char* tex_name) {
    if (!(node_ptr) || !(*node_ptr) || (p->err)) return TREE_OK;

    Node* n = *node_ptr;
    Node* u = L_(n);
    Node* v = R_(n);
    if (n->type == OP_TYPE && n->data.op_data == OP_SEQ) {
        p->err = eval_stmt(&L_(n), p, tex_name);
        if (p->err) return p->err;
        p->err = eval_stmt(&R_(n), p, tex_name);
        if (p->err) return p->err;
        return TREE_OK;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_ASS) {
        Node* var_node  = u;
        Node* expr_node = v;

        if (!var_node || !expr_node) {
            p->can_count = false;
            return TREE_CORRYPTED;
        }

        VAR_EXPR_(var_node) = expr_node;

        double val    = 0;
        Counter p_ass = {.tree = p->tree, .err = TREE_OK, .can_count = true};
        p->err        = count_node(&p_ass, expr_node, &val);

        if (p_ass.can_count && p->err == TREE_OK) {
            VAR_(var_node) = val;
        }
        return p->err;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_IF) {
        double cond_val = 0;
        Counter p_cond  = {.tree = p->tree, .err = TREE_OK, .can_count = true};
        p->err          = count_node(&p_cond, u, &cond_val);
        if (p->err != TREE_OK) return p->err;

        bool is_true = (fabs(cond_val) > 1e-12);
        if (v && v->type == OP_TYPE && v->data.op_data == OP_ELSE) {
            return is_true ? eval_stmt(&L_(v), p, tex_name) : eval_stmt(&R_(v), p, tex_name);
        } else if (is_true && v) {
            return eval_stmt(&R_(n), p, tex_name);
        }
        return TREE_OK;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_WHILE) {
        while (p->err == TREE_OK) {
            double cond_val = 0;
            Counter p_cond  = {.tree = p->tree, .err = TREE_OK, .can_count = true};
            p->err          = count_node(&p_cond, u, &cond_val);
            if (p->err != TREE_OK) return p->err;

            if (fabs(cond_val) <= 1e-12) break;
            if (v) {
                p->err = eval_stmt(&R_(n), p, tex_name);
            }
        }

        return p->err;
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_LOG) {
        double val   = 0;
        Counter p_pr = {.tree = p->tree, .err = TREE_OK, .can_count = true};
        return count_node(&p_pr, n, &val);
    }

    if (n->type == OP_TYPE && n->data.op_data == OP_MINE) {
        if (!v || v->type != VAR_TYPE) return TREE_CORRYPTED;
        double val = 0;
        if (scanf("%lf", &val) != 1) return TREE_CORRYPTED;
        VAR_(v) = val;
        return TREE_OK;
    }

    return TREE_OK;
}

tree_err_t interpret_ast(Tree* t) {
    if (!t || !t->root) return TREE_NULL_PTR;
    assert_set_hook(tree_dump_hook, t);

    Counter p = {.tree = t, .err = TREE_OK, .can_count = true};
    p.err     = eval_stmt(&t->root, &p, NULL);
    if (p.err != TREE_OK) {
        fail_generation("stdout", t, "interpret_ast");
    }
    return p.err;
}
