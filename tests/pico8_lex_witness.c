/* Historical witness: compile "return <literal>" with the old front end and
 * print the constants it produced.  Input: NUL-separated literals.  With the
 * argument "dump", input is NUL-separated chunks and the output is a hash of
 * the bytecode, line numbers included; with "shape", a hash of the code,
 * constants and upvalue layout of every function, debug information left out;
 * with "list", their instructions; with "scope", the upvalues and locals of
 * each function, each source answered by a NUL-ended record. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lobject.h"
#include "lstate.h"
#include "lopcodes.h"

static void mix(uint64_t *h, const void *data, size_t n)
{
    for (size_t i = 0; i < n; ++i) *h = (*h ^ ((const unsigned char *)data)[i]) * 0x100000001b3ull;
}

static void shape(uint64_t *h, const Proto *p)
{
    const int head[] = { p->numparams, p->is_vararg, p->sizecode, p->sizek, p->sizep, p->sizeupvalues };
    mix(h, head, sizeof head);
    mix(h, p->code, (size_t)p->sizecode * sizeof *p->code);
    for (int i = 0; i < p->sizek; ++i) {
        const TValue *k = &p->k[i];
        const int type = ttype(k);
        mix(h, &type, sizeof type);
        if (ttisnumber(k)) {
            const int32_t bits = (int32_t)nvalue(k);
            mix(h, &bits, sizeof bits);
        } else if (ttisstring(k)) {
            mix(h, svalue(k), tsvalue(k)->len);
        } else if (ttisboolean(k)) {
            const int b = bvalue(k);
            mix(h, &b, sizeof b);
        }
    }
    for (int i = 0; i < p->sizeupvalues; ++i) {
        const int where[] = { p->upvalues[i].instack, p->upvalues[i].idx };
        mix(h, where, sizeof where);
    }
    for (int i = 0; i < p->sizep; ++i) shape(h, p->p[i]);
}

static void list(const Proto *p, int depth)
{
    for (int i = 0; i < p->sizecode; ++i) {
        const Instruction c = p->code[i];
        const OpCode op = GET_OPCODE(c);
        printf("%*s%-9s %d", 2 * depth, "", luaP_opnames[op], GETARG_A(c));
        if (getOpMode(op) == iABC) printf(" %d %d", GETARG_B(c), GETARG_C(c));
        else if (getOpMode(op) == iABx) printf(" %d", GETARG_Bx(c));
        else if (getOpMode(op) == iAsBx) printf(" %d", GETARG_sBx(c));
        putchar('\n');
    }
    for (int i = 0; i < p->sizek; ++i) {
        if (ttisstring(&p->k[i])) printf("%*sk%d '%s'\n", 2 * depth, "", i, svalue(&p->k[i]));
        else if (ttisnumber(&p->k[i])) printf("%*sk%d %08x\n", 2 * depth, "", i, (uint32_t)nvalue(&p->k[i]));
    }
    for (int i = 0; i < p->sizep; ++i) list(p->p[i], depth + 1);
}

static void scope(const Proto *p)
{
    fputs("up", stdout);
    for (int i = 0; i < p->sizeupvalues; ++i)
        printf(" %s:%d", getstr(p->upvalues[i].name), p->upvalues[i].instack);
    fputs(" local", stdout);
    for (int i = 0; i < p->sizelocvars; ++i)
        if (getstr(p->locvars[i].varname)[0] != '(') printf(" %s", getstr(p->locvars[i].varname));
    putchar('\n');
    for (int i = 0; i < p->sizep; ++i) scope(p->p[i]);
}

static int hash_writer(lua_State *L, const void *data, size_t n, void *arg)
{
    (void)L;
    uint64_t *h = arg;
    for (size_t i = 0; i < n; ++i) *h = (*h ^ ((const unsigned char *)data)[i]) * 0x100000001b3ull;
    return 0;
}

int main(int argc, char **argv)
{
    static char in[1 << 26];
    size_t n = fread(in, 1, sizeof in - 1, stdin);
    if (n == sizeof in - 1) return 1;
    lua_State *L = luaL_newstate();
    for (size_t at = 0; at < n; at += strlen(in + at) + 1) {
        const char *lit = in + at;
        size_t len = strlen(lit);
        char *code = malloc(len + 16);
        const int dump = argc > 1 && !strcmp(argv[1], "dump");
        const int form = argc > 1 && !strcmp(argv[1], "shape");
        const int code_list = argc > 1 && !strcmp(argv[1], "list");
        const int names = argc > 1 && !strcmp(argv[1], "scope");
        int used = sprintf(code, "%s%s", dump || form || code_list || names ? "" : "return ", lit);
        if (luaL_loadbuffer(L, code, (size_t)used, "=lit")) {
            puts("error");
            if (names) putchar('\0');
        } else if (names) {
            scope(clLvalue(L->top - 1)->p);
            putchar('\0');
        } else if (code_list) {
            list(clLvalue(L->top - 1)->p, 0);
            puts("end");
        } else if (form) {
            uint64_t h = 0xcbf29ce484222325ull;
            shape(&h, clLvalue(L->top - 1)->p);
            printf("shape %016llx\n", (unsigned long long)h);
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
