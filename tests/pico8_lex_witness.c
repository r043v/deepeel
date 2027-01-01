/* Historical witness: compile "return <literal>" with the old front end and
 * print the constants it produced.  Input: NUL-separated literals.  With the
 * argument "dump", input is NUL-separated chunks and the output is a hash of
 * the bytecode, line numbers included. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lobject.h"
#include "lstate.h"

static int hash_writer(lua_State *L, const void *data, size_t n, void *arg)
{
    (void)L;
    uint64_t *h = arg;
    for (size_t i = 0; i < n; ++i) *h = (*h ^ ((const unsigned char *)data)[i]) * 0x100000001b3ull;
    return 0;
}

int main(int argc, char **argv)
{
    static char in[1 << 22];
    size_t n = fread(in, 1, sizeof in - 1, stdin);
    lua_State *L = luaL_newstate();
    for (size_t at = 0; at < n; at += strlen(in + at) + 1) {
        const char *lit = in + at;
        size_t len = strlen(lit);
        char *code = malloc(len + 16);
        const int dump = argc > 1 && !strcmp(argv[1], "dump");
        int used = sprintf(code, "%s%s", dump ? "" : "return ", lit);
        if (luaL_loadbuffer(L, code, (size_t)used, "=lit")) {
            puts("error");
        } else if (dump) {
            uint64_t h = 0xcbf29ce484222325ull;
            lua_dump(L, hash_writer, &h);
            printf("dump %016llx\n", (unsigned long long)h);
        } else {
            const Proto *p = clLvalue(L->top - 1)->p;
            if (p->sizek != 1) {
                puts("other");
            } else if (ttisnumber(&p->k[0])) {
                printf("number %08x\n", (unsigned)(uint32_t)(int32_t)nvalue(&p->k[0]));
            } else if (ttisstring(&p->k[0])) {
                const unsigned char *s = (const unsigned char *)svalue(&p->k[0]);
                printf("string ");
                for (size_t i = 0; i < tsvalue(&p->k[0])->len; ++i) printf("%02x", s[i]);
                putchar('\n');
            } else {
                puts("other");
            }
        }
        lua_settop(L, 0);
        free(code);
    }
    lua_close(L);
    return 0;
}
