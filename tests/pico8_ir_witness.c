/* Historical witness: run each NUL-separated program on the old virtual
 * machine and print what it passes to "log"; records are NUL-ended. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"

static int trace_log(lua_State *L)
{
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        switch (lua_type(L, i)) {
        case LUA_TNIL: fputs("nil", stdout); break;
        case LUA_TBOOLEAN: fputs(lua_toboolean(L, i) ? "true" : "false", stdout); break;
        case LUA_TNUMBER: printf("%08x", (unsigned)(uint32_t)(int32_t)lua_tonumber(L, i)); break;
        case LUA_TSTRING: {
            size_t length;
            const char *s = lua_tolstring(L, i, &length);
            putchar('\'');
            fwrite(s, 1, length, stdout);
            break;
        }
        default: fputs(lua_typename(L, lua_type(L, i)), stdout); break;
        }
        putchar(i < n ? ' ' : '\n');
    }
    if (!n) putchar('\n');
    return 0;
}

static int set_metatable(lua_State *L)
{
    lua_settop(L, 2);
    lua_setmetatable(L, 1);
    return 1;
}

int main(void)
{
    static char in[1 << 26];
    const size_t n = fread(in, 1, sizeof in - 1, stdin);
    if (n == sizeof in - 1) return 1;
    for (size_t at = 0; at < n; at += strlen(in + at) + 1) {
        lua_State *L = luaL_newstate();
        lua_register(L, "log", trace_log);
        lua_register(L, "setmetatable", set_metatable);
        if (luaL_loadbuffer(L, in + at, strlen(in + at), "=program") ||
            lua_pcall(L, 0, 0, 0))
            printf("error %s\n", lua_tostring(L, -1));
        putchar('\0');
        fflush(stdout);
        lua_close(L);
    }
    return 0;
}
