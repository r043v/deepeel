/* Test driver: the intermediate representation of each NUL-separated source,
 * as text, each answered by a NUL-ended record. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p8_ir.h"

static P8Tree tree;
static P8Scopes scopes;
static P8Ir ir;

int main(void)
{
    static char input[1 << 26];
    const size_t used = fread(input, 1, sizeof input - 1, stdin);
    if (used == sizeof input - 1) return 1;
    for (size_t at = 0; at < used;) {
        const size_t length = strlen(input + at);
        P8Error err;
        if (p8_parse(input + at, length, &tree, &err)) {
            printf("error %u %u %s\n", err.line, err.col, err.message);
        } else {
            if (p8_resolve(&tree, &scopes) || p8_lower(&tree, &scopes, &ir)) return 1;
            p8_ir_print(&tree, &ir, stdout);
            p8_ir_free(&ir);
            p8_scopes_free(&scopes);
            p8_tree_free(&tree);
        }
        putchar('\0');
        at += length + 1;
    }
    return 0;
}
