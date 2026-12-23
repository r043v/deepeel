#include "desync/json.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *p; int err; } P;
static void ws(P *p) { while (*p->p == ' ' || *p->p == '\t' || *p->p == '\n' || *p->p == '\r') p->p++; }
static JVal *push(JVal *a, const char *key) {
    if (a->n == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 8;
        a->kids = realloc(a->kids, a->cap * sizeof *a->kids);
        if (a->t == J_OBJ) a->keys = realloc(a->keys, a->cap * sizeof *a->keys);
    }
    if (a->t == J_OBJ) a->keys[a->n] = key ? strdup(key) : NULL;
    memset(&a->kids[a->n], 0, sizeof *a->kids);
    return &a->kids[a->n++];
}
static char *pstr(P *p) {
    if (*p->p != '"') { p->err = 1; return NULL; }
    p->p++;
    size_t cap = 32, n = 0; char *s = malloc(cap);
    while (*p->p && *p->p != '"') {
        unsigned c = (unsigned char)*p->p++;
        if (c == '\\') {
            c = (unsigned char)*p->p++;
            switch (c) {
            case 'n': c = '\n'; break; case 't': c = '\t'; break; case 'r': c = '\r'; break;
            case 'b': c = '\b'; break; case 'f': c = '\f'; break;
            case 'u': {
                unsigned u = 0;
                for (int i = 0; i < 4 && p->p[i]; i++) u = u * 16 + (unsigned)(p->p[i] <= '9' ? p->p[i] - '0' : (p->p[i] | 32) - 'a' + 10);
                p->p += 4;
                if (u < 0x80) c = u;
                else {   // UTF-8 encode (BMP only)
                    if (n + 4 >= cap) s = realloc(s, cap *= 2);
                    if (u < 0x800) { s[n++] = (char)(0xC0 | u >> 6); c = 0x80 | (u & 0x3F); }
                    else { s[n++] = (char)(0xE0 | u >> 12); s[n++] = (char)(0x80 | ((u >> 6) & 0x3F)); c = 0x80 | (u & 0x3F); }
                }
                break; }
            default: break;
            }
        }
        if (n + 2 >= cap) s = realloc(s, cap *= 2);
        s[n++] = (char)c;
    }
    if (*p->p != '"') { p->err = 1; free(s); return NULL; }
    p->p++; s[n] = 0;
    return s;
}
static void pval(P *p, JVal *v) {
    ws(p);
    if (*p->p == '{' || *p->p == '[') {
        char close = *p->p == '{' ? '}' : ']';
        v->t = close == '}' ? J_OBJ : J_ARR; p->p++; ws(p);
        if (*p->p == close) { p->p++; return; }
        for (;;) {
            char *key = NULL;
            ws(p);
            if (v->t == J_OBJ) { key = pstr(p); if (p->err) return; ws(p); if (*p->p++ != ':') { p->err = 1; free(key); return; } }
            JVal *k = push(v, key); free(key);
            pval(p, k);
            if (p->err) return;
            ws(p);
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == close) { p->p++; return; }
            p->err = 1; return;
        }
    }
    if (*p->p == '"') { v->t = J_STR; v->str = pstr(p); return; }
    if (!strncmp(p->p, "true", 4)) { v->t = J_BOOL; v->boolean = 1; p->p += 4; return; }
    if (!strncmp(p->p, "false", 5)) { v->t = J_BOOL; p->p += 5; return; }
    if (!strncmp(p->p, "null", 4)) { v->t = J_NULL; p->p += 4; return; }
    char *end; v->num = strtod(p->p, &end);
    if (end == p->p) { p->err = 1; return; }
    v->t = J_NUM; p->p = end;
}
JVal *dpj_parse(const char *text) {
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB) text += 3;   // BOM
    P p = { text, 0 };
    JVal *v = calloc(1, sizeof *v);
    pval(&p, v);
    if (p.err) { dpj_free(v); return NULL; }
    return v;
}
static void clear(JVal *v) {
    free(v->str);
    for (size_t i = 0; i < v->n; i++) { clear(&v->kids[i]); if (v->keys) free(v->keys[i]); }
    free(v->kids); free(v->keys);
}
void dpj_free(JVal *v) { if (v) { clear(v); free(v); } }
const JVal *dpj_get(const JVal *o, const char *key) {
    if (!o || o->t != J_OBJ) return NULL;
    for (size_t i = 0; i < o->n; i++) if (o->keys[i] && !strcmp(o->keys[i], key)) return &o->kids[i];
    return NULL;
}
const JVal *dpj_at(const JVal *a, size_t i) { return a && a->t == J_ARR && i < a->n ? &a->kids[i] : NULL; }
const char *dpj_str(const JVal *v, const char *d) { return v && v->t == J_STR ? v->str : d; }
double dpj_num(const JVal *v, double d) { return v && v->t == J_NUM ? v->num : d; }
int dpj_is(const JVal *v, JType t) { return v && v->t == t; }

void jb_puts(JBuf *b, const char *s) {
    size_t l = strlen(s);
    if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2; b->p = realloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, l + 1); b->n += l;
}
void jb_printf(JBuf *b, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char tmp[1024];
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof tmp) {
        char *big = malloc((size_t)n + 1);
        va_start(ap, fmt); vsnprintf(big, (size_t)n + 1, fmt, ap); va_end(ap);
        jb_puts(b, big); free(big);
    } else jb_puts(b, tmp);
}
void jb_str(JBuf *b, const char *s) {
    jb_puts(b, "\"");
    for (; *s; s++) {
        char t[8];
        if (*s == '"' || *s == '\\') { t[0] = '\\'; t[1] = *s; t[2] = 0; jb_puts(b, t); }
        else if (*s == '\n') jb_puts(b, "\\n");
        else if ((unsigned char)*s < 0x20) { snprintf(t, sizeof t, "\\u%04x", *s); jb_puts(b, t); }
        else { t[0] = *s; t[1] = 0; jb_puts(b, t); }
    }
    jb_puts(b, "\"");
}

JVal dpj_new(JType t) { JVal v; memset(&v, 0, sizeof v); v.t = t; return v; }
JVal dpj_s(const char *s) { JVal v = dpj_new(J_STR); v.str = strdup(s ? s : ""); return v; }
JVal dpj_n(double n) { JVal v = dpj_new(J_NUM); v.num = n; return v; }
JVal dpj_b(int b) { JVal v = dpj_new(J_BOOL); v.boolean = b != 0; return v; }
void dpj_push(JVal *a, JVal v) { JVal *k = push(a, NULL); *k = v; }
void dpj_set(JVal *o, const char *key, JVal v) { JVal *k = push(o, key); *k = v; }

static void dump(const JVal *v, JBuf *b, int depth) {
    char pad[256]; int w = (depth + 1) * 2; if (w > 250) w = 250;
    memset(pad, ' ', sizeof pad);
    switch (v->t) {
    case J_NULL: jb_puts(b, "null"); break;
    case J_BOOL: jb_puts(b, v->boolean ? "true" : "false"); break;
    case J_NUM:
        if (v->num == (double)(long long)v->num && v->num > -9e15 && v->num < 9e15) jb_printf(b, "%lld", (long long)v->num);
        else jb_printf(b, "%.17g", v->num);
        break;
    case J_STR: jb_str(b, v->str ? v->str : ""); break;
    case J_ARR: case J_OBJ: {
        int obj = v->t == J_OBJ;
        if (!v->n) { jb_puts(b, obj ? "{}" : "[]"); break; }
        jb_puts(b, obj ? "{\n" : "[\n");
        for (size_t i = 0; i < v->n; i++) {
            pad[w] = 0; jb_puts(b, pad); pad[w] = ' ';
            if (obj) { jb_str(b, v->keys[i] ? v->keys[i] : ""); jb_puts(b, ": "); }
            dump(&v->kids[i], b, depth + 1);
            jb_puts(b, i + 1 < v->n ? ",\n" : "\n");
        }
        pad[w - 2] = 0; jb_puts(b, pad);
        jb_puts(b, obj ? "}" : "]");
        break; }
    }
}
void dpj_dump(const JVal *v, JBuf *b) { dump(v, b, 0); }
