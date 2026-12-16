#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "VoxelC.h"
#include "my_assert.h"
#include "tree_core.h"
#include "tree_dump.h"
#include "tree_errors.h"

void clear_bufer(void);
tree_err_t source_file_choose(Tree* t, char* name);

int main(void) {
    printf("Select an input source file: \n");
    tree_log_init();

    Tree t = {0};
    assert_set_hook(tree_dump_hook, &t);

    char source_name[256] = "POISON";
    tree_err_t err        = source_file_choose(&t, source_name);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    tree_dump_graph_at("AST_PROGRAM", &t, __FILE__, __LINE__, "main");

    printf("Program output:\n");
    err = interpret_ast(&t);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    tree_destroy(&t);

    int sys_res = system("cmd.exe /c start http://localhost:8000/logs/html/log.html 2>/dev/null");
    (void)sys_res;
    return 0;
}

void clear_bufer(void) {
    int buffer = 0;
    while ((buffer = getchar()) != '\n' && buffer != EOF);
}

tree_err_t source_file_choose(Tree* t, char* name) {
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    if (scanf("%255s", name) != 1) {
        return TREE_IO_ERROR;
    }
    FILE* src = fopen(name, "r");

    if (!src) {
        printf("This input file does not exist.\n");
        printf("Try again: \n");
        clear_bufer();
        return source_file_choose(t, name);
    }

    fclose(src);
    tree_err_t err = TREE_INIT(t);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    err = frontend_read(t, name);
    printf("Frontend read returned: %d (%s)\n", (int)err, tree_strerror(err));
    ASSERT_MSG(err == TREE_OK && t->root != NULL, tree_strerror(err));

    return err;
}
