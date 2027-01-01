/* Test driver: for each NUL-separated source, one line per function with its
 * parameters, upvalues and locals, then the bindings of names ("flags" mode). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p8_scope.h"

static P8Tree tree;
static P8Scopes scopes;

static void name(uint32_t node)
{
    if (!node) {
        fputs("_ENV", stdout);
        return;
    }
    fwrite(tree.pool + tree.node[node].value, 1, tree.node[node].size, stdout);
}

static void flags(uint8_t f)
{
    putchar('[');
    if (f & P8V_CAPTURED) putchar('c');
    if (f & P8V_ASSIGNED) putchar('a');
    if (f & P8V_IN_LOOP) putchar('l');
    putchar(']');
}

static void report(int with_flags)
{
    for (uint32_t i = 0; i < scopes.functions; ++i) {
        const P8Function *f = &scopes.function[i];
        fputs("up", stdout);
        for (uint32_t u = 0; u < f->upvalues; ++u) {
            const P8Upvalue *up = &scopes.upvalue[f->first_upvalue + u];
            putchar(' ');
            name(scopes.symbol[up->symbol].node);
            printf(":%d", up->from_local);
        }
        fputs(" local", stdout);
        for (uint32_t s = 0; s < scopes.symbols; ++s) {
            if (scopes.symbol[s].function != i || !scopes.symbol[s].node) continue;
            putchar(' ');
            name(scopes.symbol[s].node);
            if (with_flags) flags(scopes.symbol[s].flags);
        }
        putchar('\n');
    }
}

int main(int argc, char **argv)
{
    (void)argv;
    static char input[1 << 26];
    const size_t used = fread(input, 1, sizeof input - 1, stdin);
    if (used == sizeof input - 1) return 1;
    for (size_t at = 0; at < used;) {
        const size_t length = strlen(input + at);
        P8Error err;
        if (p8_parse(input + at, length, &tree, &err)) {
            printf("error %u %u %s\n", err.line, err.col, err.message);
        } else {
            if (p8_resolve(&tree, &scopes)) return 1;
            report(argc > 1);
            p8_scopes_free(&scopes);
            p8_tree_free(&tree);
        }
        putchar('\0');
        at += length + 1;
    }
    return 0;
}
