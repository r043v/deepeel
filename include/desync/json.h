// dpjson.h: a small JSON reader/writer for the desync session files (manifest.json, report.json, the
// `desync inspect --json` output, BizHawk SyncSettings.json).  A value tree owned by its root.
#ifndef DP_JSON_H
#define DP_JSON_H
#include <stddef.h>
#include <stdio.h>

struct JBufS;
typedef enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } JType;
typedef struct JVal {
    JType t;
    double num;
    int boolean;
    char *str;                  // J_STR; also the key of an object member
    struct JVal *kids;          // J_ARR items / J_OBJ members (each with its key in .str of the member's `key`)
    char **keys;                // J_OBJ: member names, parallel to kids
    size_t n, cap;
} JVal;

JVal *dpj_parse(const char *text);                       // NULL on a syntax error
void dpj_free(JVal *v);
const JVal *dpj_get(const JVal *obj, const char *key);   // NULL when absent
const JVal *dpj_at(const JVal *arr, size_t i);
const char *dpj_str(const JVal *v, const char *dflt);
double dpj_num(const JVal *v, double dflt);
int dpj_is(const JVal *v, JType t);

// builders (values move by shallow copy: build children first, then set/push them into the parent)
JVal dpj_new(JType t);
JVal dpj_s(const char *s);
JVal dpj_n(double n);
JVal dpj_b(int b);
void dpj_set(JVal *obj, const char *key, JVal v);   // appends (keys are not deduplicated)
void dpj_push(JVal *arr, JVal v);
void dpj_dump(const JVal *v, struct JBufS *out);    // json.dumps(indent=2) layout

// writer: a growing buffer built with the helpers below, then dumped with indentation
typedef struct JBufS { char *p; size_t n, cap; } JBuf;
void jb_puts(JBuf *b, const char *s);
void jb_printf(JBuf *b, const char *fmt, ...);
void jb_str(JBuf *b, const char *s);                     // quoted, escaped
#endif
