/* Test driver: parse NUL-separated sources from stdin and print each tree back
 * as Lua 5.2 with long forms only, every operation parenthesized. With an
 * argument, "?" keeps its spelling: the dialect compiles it differently from a
 * plain call of "print". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p8_parse.h"

static P8Tree tree;
static int keep_print;

static void expr(uint32_t n);
static void stmts(uint32_t n);

static void text(uint32_t n)
{
    fwrite(tree.pool + tree.node[n].value, 1, tree.node[n].size, stdout);
}

static void list(uint32_t n)
{
    for (; n; n = tree.node[n].next) {
        expr(n);
        if (tree.node[n].next) putchar(',');
    }
}

static void quoted(uint32_t n)
{
    const P8Node *s = &tree.node[n];
    putchar('"');
    for (uint32_t i = 0; i < s->size; ++i) {
        const unsigned char c = (unsigned char)tree.pool[s->value + i];
        if (c >= 32 && c < 127 && c != '"' && c != '\\') putchar(c);
        else printf("\\%03d", c);
    }
    putchar('"');
}

static void function(uint32_t n, int skip_self)
{
    const P8Node *f = &tree.node[n];
    uint32_t param = skip_self ? tree.node[f->a].next : f->a;
    putchar('(');
    list(param);
    if (f->flags & P8F_VARARG) printf("%s...", param ? "," : "");
    fputs(")\n", stdout);
    stmts(tree.node[f->b].a);
    fputs("end ", stdout);
}

static void expr(uint32_t n)
{
    const P8Node *e = &tree.node[n];
    switch (e->kind) {
    case P8N_NIL: fputs("nil", stdout); break;
    case P8N_TRUE: fputs("true", stdout); break;
    case P8N_FALSE: fputs("false", stdout); break;
    case P8N_NUMBER: printf("0x%04x.%04x", e->value >> 16, e->value & 0xffff); break;
    case P8N_STRING: quoted(n); break;
    case P8N_VARARG: fputs("...", stdout); break;
    case P8N_NAME: text(n); break;
    case P8N_PAREN: {
        /* kept only where it changes the result or the grammar */
        const int inner = tree.node[e->a].kind;
        const int redundant = inner == P8N_NAME || inner == P8N_INDEX || inner == P8N_UNARY ||
                              inner == P8N_BINARY || inner == P8N_PAREN;
        if (!redundant) putchar('(');
        expr(e->a);
        if (!redundant) putchar(')');
        break;
    }
    case P8N_UNARY:
        printf("(%s ", p8_kind_name(e->op));
        expr(e->a);
        putchar(')');
        break;
    case P8N_BINARY:
        putchar('(');
        expr(e->a);
        printf(" %s ", p8_kind_name(e->op));
        expr(e->b);
        putchar(')');
        break;
    case P8N_INDEX:
        expr(e->a);
        putchar('[');
        expr(e->b);
        putchar(']');
        break;
    case P8N_CALL:
        expr(e->a);
        putchar('(');
        list(e->b);
        putchar(')');
        break;
    case P8N_METHOD:
        expr(e->a);
        putchar(':');
        text(n);
        putchar('(');
        list(e->b);
        putchar(')');
        break;
    case P8N_TABLE:
        putchar('{');
        for (uint32_t f = e->a; f; f = tree.node[f].next) {
            if (tree.node[f].a) {
                putchar('[');
                expr(tree.node[f].a);
                fputs("]=", stdout);
            }
            expr(tree.node[f].b);
            putchar(',');
        }
        putchar('}');
        break;
    case P8N_FUNCTION:
        fputs("function", stdout);
        function(n, 0);
        break;
    default:
        fputs("<?>", stdout);
    }
}

static void block(uint32_t n) { stmts(tree.node[n].a); }

static void stmt(uint32_t n)
{
    const P8Node *s = &tree.node[n];
    switch (s->kind) {
    case P8N_LOCAL:
        fputs("local ", stdout);
        list(s->a);
        if (s->b) {
            putchar('=');
            list(s->b);
        }
        break;
    case P8N_LOCAL_FUNCTION:
        fputs("local function ", stdout);
        text(s->a);
        function(s->b, 0);
        break;
    case P8N_ASSIGN:
        if (tree.node[s->b].kind == P8N_FUNCTION && (tree.node[s->b].flags & P8F_METHOD)) {
            const P8Node *target = &tree.node[s->a];
            fputs("function ", stdout);
            /* the object is a chain of names */
            uint32_t chain[64];
            int depth = 0;
            for (uint32_t o = target->a; depth < 64; o = tree.node[o].a) {
                chain[depth++] = o;
                if (tree.node[o].kind != P8N_INDEX) break;
            }
            while (depth--) {
                const P8Node *o = &tree.node[chain[depth]];
                text(o->kind == P8N_INDEX ? o->b : chain[depth]);
                if (depth) putchar('.');
            }
            putchar(':');
            text(target->b);
            function(s->b, 1);
        } else {
            list(s->a);
            putchar('=');
            list(s->b);
        }
        break;
    case P8N_COMPOUND:
        expr(s->a);
        printf(" %s= ", p8_kind_name(s->op));
        expr(s->b);
        break;
    case P8N_DO:
        fputs("do\n", stdout);
        block(s->a);
        fputs("end", stdout);
        break;
    case P8N_WHILE:
        fputs("while ", stdout);
        expr(s->a);
        fputs(" do\n", stdout);
        block(s->b);
        fputs("end", stdout);
        break;
    case P8N_REPEAT:
        fputs("repeat\n", stdout);
        block(s->a);
        fputs("until ", stdout);
        expr(s->b);
        break;
    case P8N_IF:
        fputs("if ", stdout);
        expr(s->a);
        fputs(" then\n", stdout);
        block(s->b);
        while (s->c) {
            /* an "else" holding only an "if" reads back as "elseif" */
            const uint32_t only = tree.node[s->c].a;
            if (only && tree.node[only].kind == P8N_IF && !tree.node[only].next) {
                s = &tree.node[only];
                fputs("elseif ", stdout);
                expr(s->a);
                fputs(" then\n", stdout);
                block(s->b);
            } else {
                fputs("else\n", stdout);
                block(s->c);
                break;
            }
        }
        fputs("end", stdout);
        break;
    case P8N_NUMERIC_FOR:
        fputs("for ", stdout);
        text(s->a);
        putchar('=');
        expr(s->b);
        putchar(',');
        expr(s->c);
        if (s->e) {
            putchar(',');
            expr(s->e);
        }
        fputs(" do\n", stdout);
        block(s->d);
        fputs("end", stdout);
        break;
    case P8N_GENERIC_FOR:
        fputs("for ", stdout);
        list(s->a);
        fputs(" in ", stdout);
        list(s->b);
        fputs(" do\n", stdout);
        block(s->d);
        fputs("end", stdout);
        break;
    case P8N_RETURN:
        fputs("return ", stdout);
        list(s->a);
        break;
    case P8N_BREAK: fputs("break", stdout); break;
    case P8N_GOTO: fputs("goto ", stdout); text(n); break;
    case P8N_LABEL: fputs("::", stdout); text(n); fputs("::", stdout); break;
    default: expr(n); break;
    }
}

/* The semicolon keeps a line starting with "(" from calling the previous one. */
static void stmts(uint32_t n)
{
    for (; n; n = tree.node[n].next) {
        const P8Node *s = &tree.node[n];
        if (keep_print && s->kind == P8N_CALL && (s->flags & P8F_PRINT)) {
            putchar('?');
            list(s->b);
            putchar('\n');
        } else {
            stmt(n);
            fputs(";\n", stdout);
        }
    }
}

int main(int argc, char **argv)
{
    (void)argv;
    keep_print = argc > 1;
    size_t size = 0, used = 0;
    char *input = NULL;
    size_t got;
    do {
        if (used == size) {
            size = size ? size * 2 : 1 << 16;
            input = realloc(input, size);
            if (!input) return 1;
        }
        got = fread(input + used, 1, size - used, stdin);
        used += got;
    } while (got);
    for (size_t at = 0; at < used;) {
        const char *end = memchr(input + at, 0, used - at);
        if (!end) return 1;
        const size_t length = (size_t)(end - (input + at));
        P8Error err;
        if (p8_parse(input + at, length, &tree, &err)) {
            printf("error %u %u %s\n", err.line, err.col, err.message);
        } else {
            block(tree.node[tree.root].b);
            p8_tree_free(&tree);
        }
        putchar('\0');
        at += length + 1;
    }
    free(input);
    return 0;
}
