/* Capture-only translation unit. Read closure sizes without changing the runtime ABI. */
#include "p8rt.c"

#include "identities.h"
#define P8_NATIVE(name, fn) extern int fn(Val *, int, Clo *);
#include "p8_natives.def"
#undef P8_NATIVE
static const struct { P8Fn fn; const char *name; } natives[] = {
#define P8_NATIVE(name, fn) {fn, #name},
#include "p8_natives.def"
#undef P8_NATIVE
    {NULL, NULL}
};

static int compare_binding(const void *a, const void *b) {
    return strcmp(((const P8Binding *)a)->name, ((const P8Binding *)b)->name);
}

static void prepare_bindings(void) {
    unsigned n = 0;
    while (p8_bindings[n].name) ++n;
    qsort(p8_bindings, n, sizeof *p8_bindings, compare_binding);
    for (unsigned i = 1; i < n; ++i)
        if (!compare_binding(p8_bindings + i - 1, p8_bindings + i)) fail("duplicate global");
}

/* Number objects breadth first. Sort scalar keys before assigning child IDs.
 * For object keys retain the observable iteration order, never pointer bits. */
enum { UPVALUE = 7, BOUND_RECEIVER = 8, SUSPENDED = 9 };
typedef struct { const void *ptr; int kind; } Object;
typedef struct { Val key, value; unsigned order; } Entry;
static Object objects[P8_HEAP_BYTES / sizeof(uintptr_t) + 1024];
static Entry entries[P8_HEAP_BYTES / sizeof(Val)];
static uint8_t logic[1024 * 1024];
static uint32_t used, object_count;

static void put32(uint32_t n) {
    if (used > sizeof logic - 4) fail("logic buffer full");
    le32(logic + used, n);
    used += 4;
}

static void put_name(const char *name) {
    size_t n = strlen(name);
    put32(n);
    if (n > sizeof logic - used) fail("logic name too large");
    memcpy(logic + used, name, n);
    used += n;
}

static void native_name(P8Fn fn) {
    const char *name = NULL;
    for (unsigned i = 0; natives[i].fn; ++i)
        if (fn == natives[i].fn && (!name || strcmp(natives[i].name, name) < 0))
            name = natives[i].name;
    if (!name) fail("unknown native");
    put_name(name);
}

static void reference(int kind, const void *p) {
    for (unsigned i = 0; i < object_count; ++i)
        if (objects[i].ptr == p && objects[i].kind == kind) { put32(i); return; }
    if (object_count == sizeof objects / sizeof *objects) fail("too many objects");
    objects[object_count] = (Object){p, kind};
    put32(object_count++);
}

static void value(Val *v) {
    put32(v->t);
    switch (v->t) {
    case P8_NIL: break;
    case P8_NUM: put32(v->u.n); break;
    case P8_BOOL: put32(!!v->u.b); break;
    case P8_CFN: native_name(v->u.f); break;
#ifdef P8_SAVED_UPVAL
    case P8_SAVED_UPVAL: reference(UPVALUE, v->u.uv); break;
#endif
#ifdef V_THREAD
    case P8_THREAD:
#ifdef P8_CAPTURE_OPAQUE_FRAMES
        /* The saved stack of a coroutine is laid out as its C was emitted: to
         * compare two emitters, record what it runs and whether it may resume. */
        reference(SUSPENDED, v->u.t);
        break;
#endif
#endif
    case P8_TAB: reference(P8_TAB, v->u.t); break;
    case P8_FUN: reference(P8_FUN, v->u.c); break;
    case P8_STR: {
        const Str *s = v->u.s;
        put32(s->len);
        if (s->len > sizeof logic - used) fail("logic string too large");
        memcpy(logic + used, s->s, s->len);
        used += s->len;
        break;
    }
    default: fail("invalid value");
    }
}

static int compare_entry(const void *pa, const void *pb) {
    const Entry *a = pa, *b = pb;
    if (a->key.t != b->key.t) return (int)a->key.t - (int)b->key.t;
    VU x = a->key.u, y = b->key.u;
    switch (a->key.t) {
    case P8_BOOL: return x.b - y.b;
    case P8_NUM: return (x.n > y.n) - (x.n < y.n);
    case P8_STR: {
        unsigned n = x.s->len < y.s->len ? x.s->len : y.s->len;
        int cmp = memcmp(x.s->s, y.s->s, n);
        return cmp ? cmp : (x.s->len > y.s->len) - (x.s->len < y.s->len);
    }
    default: return (int)a->order - (int)b->order;
    }
}

static void closure(P8Fn fn, const Clo *c, Tab *receiver) {
    const P8Identity *id = p8_identities;
    while (id->fn && id->fn != fn) ++id;
    if (!id->fn) fail("unknown closure");
    unsigned n = receiver ? 1 : in_heap(c) ? H_OWNER(hdr_of(c)) : 0;
    unsigned order[256];
    if (n > sizeof order / sizeof *order) fail("too many captures");
    for (unsigned i = 0; i < n; ++i) {
        if (!id->names[i]) fail("missing capture");
        unsigned j = i;
        while (j && strcmp(id->names[order[j-1]], id->names[i]) > 0) {
            order[j] = order[j-1];
            --j;
        }
        order[j] = i;
    }
    if (id->names[n]) fail("unexpected capture");
    put32(id->ordinal);
    put32(n);
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = order[i];
        if (i && !strcmp(id->names[order[i-1]], id->names[j])) fail("ambiguous capture");
        put_name(id->names[j]);
        if (receiver) reference(BOUND_RECEIVER, receiver);
        else reference(UPVALUE, c->up[j]);
    }
}

static void capture_logic(void) {
    used = object_count = 0;
    put32(0);
    for (P8Binding *b = p8_bindings; b->name; ++b) {
        put_name(b->name);
        value(b->slot);
    }
    le32(logic, used);
    for (unsigned i = 0; i < object_count; ++i) {
        Object o = objects[i];
        put32(o.kind == BOUND_RECEIVER ? UPVALUE : o.kind);
        if (o.kind == P8_TAB) {
            Val k = V_NIL, v;
            unsigned n = 0;
            while (p8_tab_next(o.ptr, k, &k, &v)) {
                if (n == sizeof entries / sizeof *entries) fail("table too large");
                entries[n] = (Entry){k, v, n};
                ++n;
            }
            qsort(entries, n, sizeof *entries, compare_entry);
#ifdef P8_HAS_METATABLE
            /* A nil key cannot occur in Lua. Reserve it for the metatable edge. */
            Tab *meta = p8_tab_meta(o.ptr);
            if (meta) {
                put32(n + 1);
                put32(P8_NIL);
                put32(P8_TAB);
                reference(P8_TAB, meta);
            } else
#endif
            put32(n);
            for (unsigned j = 0; j < n; ++j) {
                value(&entries[j].key);
                value(&entries[j].value);
            }
        } else if (o.kind == SUSPENDED) {
            /* p8main.c: entry function, argument count, saved stack */
            const Tab *co = o.ptr;
            value(&co->arr[0]);
            value(&co->arr[1]);
            put32(co->arr[2].t != P8_NIL);
        } else if (o.kind == P8_FUN) {
            const Clo *c = o.ptr;
#ifdef P8_IS_METHOD
            // ROM methods share one logical upvalue per receiver. Their
            // encoded handles must never be dereferenced as heap closures.
            if (P8_IS_METHOD(c)) {
                closure(p8_methods[method_index(c)].fn, NULL, method_tab(c));
                continue;
            }
#endif
            closure(c->fn, c, NULL);
        } else if (o.kind == BOUND_RECEIVER) {
            put32(P8_TAB);
            reference(P8_TAB, o.ptr);
        } else {
            value(((const UpV *)o.ptr)->v);
        }
    }
}

/* One byte per mutable global in name order. A nonzero byte is the
 * type of a heap reference omitted from the generated root visitor. */
static const Val *roots[512];
static uint8_t missing_roots[512];
static unsigned root_count, global_count;

static void remember_root(const Val *v) {
    if (root_count == sizeof roots / sizeof *roots) fail("too many GC roots");
    roots[root_count++] = v;
}

static void check_root(Val *v) {
    if (global_count == sizeof missing_roots) fail("too many globals");
    unsigned i = global_count++;
    missing_roots[i] = 0;
    const void *ptr;
    switch (v->t) {
#ifdef V_THREAD
    case P8_THREAD:
#endif
    case P8_TAB: ptr = v->u.t; break;
    case P8_STR: ptr = v->u.s; break;
    case P8_FUN: ptr = v->u.c; break;
    default: return;
    }
    if (!in_heap(ptr)) return;
    for (unsigned j = 0; j < root_count; ++j)
        if (roots[j] == v) return;
    missing_roots[i] = v->t;
}

static void capture_roots(void) {
    root_count = global_count = 0;
    p8_gen_mark_roots(remember_root);
    for (P8Binding *b = p8_bindings; b->name; ++b) check_root(b->slot);
}
