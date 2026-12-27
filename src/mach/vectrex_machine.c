// vectrex_machine.c: deepeel's DpMachine wrapper over m0boy's Vectrex
// runtime (Motorola 6809 + 6522 VIA + AY-3-8912).  The cartridge is copied
// into the runtime's ROM array; a supplied 4/8 KiB BIOS is placed at
// E000-FFFF, otherwise a minimal system ROM sets the reset vector to the
// cartridge entry after its "g GCE" header so cartridge exploration needs
// no BIOS file.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "../core/dpmachine.h"
#include "../platform/vectrex/vectrex_platform.h"
#define M0_ROM_EXTERNAL 1
#include "vectrex.h"

static uint8_t vx_cart_bytes[32768];
const uint8_t *vectrex_cart = vx_cart_bytes;
const unsigned vectrex_cart_size = 32768;
static uint32_t vx_cart_len = 0;

void vx_draw(Vectrex *v, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
             unsigned z, unsigned cycles) {
    (void)v; (void)x0; (void)y0; (void)x1; (void)y1; (void)z; (void)cycles;
}

typedef struct {
    Vectrex v;
    uint8_t bios[8192];
    const DpObservers *obs;
    void *user;
} VxWrap;

static unsigned cart_entry(const uint8_t *c, size_t n) {
    if (n > 16 && c[0] == 'g') {
        size_t i = 0;
        while (i < n && c[i] != 0x80) i++;
        i += 3;
        while (i < n && c[i] != 0) {
            i += 4;
            while (i < n && c[i] != 0x80) i++;
            i++;
        }
        if (i + 1 < n) return (unsigned)(i + 1);
    }
    return 0;
}

static void vx_maps(Vectrex *v) {
    for (unsigned page = 0; page < 64; page++) {
        const unsigned at = page << 10;
        v->rmap[page] = 0;
        v->wmap[page] = 0;
        if (at + 1024 <= vectrex_cart_size)
            v->rmap[page] = vectrex_cart + at;
        else if (at >= 0xc800 && at < 0xd000) {
            v->rmap[page] = v->ram;
            v->wmap[page] = v->ram;
        } else if (at >= 0xe000)
            v->rmap[page] = v->bios + (at - 0xe000);
    }
}

static uint8_t vx_peek_bus(const VxWrap *w, uint16_t a) {
    if (a < 0x8000) return a < vectrex_cart_size ? vectrex_cart[a] : 0xff;
    if (a >= 0xe000) return w->bios[a & 8191];
    if ((a & 0xf800) == 0xc800) return w->v.ram[a & 1023];
    return 0xff;
}

static int64_t vx_ram_index(DpMachine *m, uint32_t a) {
    (void)m;
    a &= 0xffff;
    return a >= 0xc800 && a < 0xcc00 ? (int64_t)(a - 0xc800) : -1;
}
static uint32_t vx_ram_addr(DpMachine *m, uint32_t i) { (void)m; return 0xc800u + i; }
static const uint8_t *vx_ram_view(DpMachine *m) { return ((VxWrap *)m->impl)->v.ram; }
static uint8_t vx_fetch(DpMachine *m, uint32_t a) {
    return vx_peek_bus(m->impl, (uint16_t)a);
}
static void vx_fetch_n(DpMachine *m, uint32_t a, uint8_t *o, unsigned n) {
    for (unsigned i = 0; i < n; i++) o[i] = vx_fetch(m, a + i);
}
static int64_t vx_rom_index(DpMachine *m, uint32_t a) {
    (void)m;
    return a < vx_cart_len ? (int64_t)a : -1;
}
static uint32_t vx_pc(DpMachine *m) { return ((VxWrap *)m->impl)->v.cpu.pc; }
static void vx_set_pc(DpMachine *m, uint32_t pc) { ((VxWrap *)m->impl)->v.cpu.pc = (uint16_t)pc; }
static int vx_run(DpMachine *m) {
    VxWrap *w = m->impl;
    const uint16_t pc = w->v.cpu.pc;
    if (w->obs && w->obs->on_step)
        w->obs->on_step(w->user, pc, vx_peek_bus(w, pc), 0);
    m6809_step(&w->v);
    via_sync(&w->v, w->v.cpu.cycles);
    return 1;
}
static int vx_invert_condition(DpMachine *m, int cond) {
    VxWrap *w = m->impl;
    uint8_t *cc = &w->v.cpu.cc;
    const int N = 8, Z = 4, V = 2, C = 1;
    const int n = !!(*cc & N), z = !!(*cc & Z), v = !!(*cc & V), c = !!(*cc & C);
    int cur = 0;
    switch (cond & 15) {
    case 0: cur = 1; break;
    case 1: cur = 0; break;
    case 2: cur = !c && !z; break;
    case 3: cur = c || z; break;
    case 4: cur = !c; break;
    case 5: cur = c; break;
    case 6: cur = !z; break;
    case 7: cur = z; break;
    case 8: cur = !v; break;
    case 9: cur = v; break;
    case 10: cur = !n; break;
    case 11: cur = n; break;
    case 12: cur = n == v; break;
    case 13: cur = n != v; break;
    case 14: cur = !z && n == v; break;
    default: cur = z || n != v; break;
    }
    const int target = !cur;
    int nn = n, zz = z, vv = v, cc2 = c;
    switch (cond & 15) {
    case 0: case 1: return 0;
    case 2: if (target) { cc2 = 0; zz = 0; } else cc2 = 1; break;
    case 3: if (target) cc2 = 1; else { cc2 = 0; zz = 0; } break;
    case 4: cc2 = target ? 0 : 1; break;
    case 5: cc2 = target ? 1 : 0; break;
    case 6: zz = target ? 0 : 1; break;
    case 7: zz = target ? 1 : 0; break;
    case 8: vv = target ? 0 : 1; break;
    case 9: vv = target ? 1 : 0; break;
    case 10: nn = target ? 0 : 1; break;
    case 11: nn = target ? 1 : 0; break;
    case 12: vv = target ? nn : (nn ^ 1); break;
    case 13: vv = target ? (nn ^ 1) : nn; break;
    case 14: if (target) { zz = 0; vv = nn; } else zz = 1; break;
    default: if (target) zz = 1; else { zz = 0; vv = nn; } break;
    }
    *cc = (uint8_t)((nn ? N : 0) | (zz ? Z : 0) | (vv ? V : 0) | (cc2 ? C : 0) | (*cc & ~(N | Z | V | C)));
    return 1;
}

static uint32_t vx_state_bytes(DpMachine *m) { (void)m; return (uint32_t)sizeof(Vectrex); }
static void vx_save(DpMachine *m, uint8_t *buf) {
    VxWrap *w = m->impl;
    Vectrex t = w->v;
    t.bios = NULL;
    memset(t.rmap, 0, sizeof t.rmap);
    memset(t.wmap, 0, sizeof t.wmap);
    memcpy(buf, &t, sizeof t);
}
static void vx_load(DpMachine *m, const uint8_t *buf) {
    VxWrap *w = m->impl;
    Vectrex t;
    memcpy(&t, buf, sizeof t);
    t.bios = w->bios;
    w->v = t;
    vx_maps(&w->v);
}
static uint64_t vx_hash_bytes(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= UINT64_C(1099511628211); }
    return h;
}
static uint64_t vx_state_hash(DpMachine *m) {
    VxWrap *w = m->impl;
    Vectrex t = w->v;
    t.bios = NULL;
    memset(t.rmap, 0, sizeof t.rmap);
    memset(t.wmap, 0, sizeof t.wmap);
    t.cpu.cycles = 0; t.cpu.start = 0; t.cpu.writes = 0;
    t.via.time = t.via.accesses = t.via.segments = 0;
    t.via.ay_epoch = t.via.pen_cycles = t.via.pen_sig = t.via.calm = 0;
    t.via.spin_cycles = t.via.spin_accesses = t.via.spin_writes = t.via.skipped = 0;
    t.frame_end = 0;
    return vx_hash_bytes(UINT64_C(14695981039346656037), &t, sizeof t);
}
static uint64_t vx_ctx_hash(DpMachine *m) {
    VxWrap *w = m->impl;
    return vx_hash_bytes(UINT64_C(14695981039346656037), &w->v.cpu, sizeof w->v.cpu);
}
static void vx_poke(DpMachine *m, uint32_t addr, uint8_t v) {
    VxWrap *w = m->impl;
    if ((addr & 0xf800u) == 0xc800u) w->v.ram[addr & 1023u] = v;
}
static void vx_observe(DpMachine *m, const DpObservers *o, void *user) {
    VxWrap *w = m->impl; w->obs = o; w->user = user;
}
static void vx_close(DpMachine *m) {
    free(m->impl);
    free(m);
}
static DpMachine *vx_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    VxWrap *o = m->impl;
    VxWrap *w = calloc(1, sizeof *w);
    DpMachine *c = calloc(1, sizeof *c);
    if (!w || !c) { free(w); free(c); return NULL; }
    *c = *m; c->impl = w; c->clone = vx_clone;
    memcpy(w->bios, o->bios, sizeof w->bios);
    w->v = o->v;
    w->v.bios = w->bios;
    vx_maps(&w->v);
    return c;
}

DpMachine *dp_machine_vectrex(const DpVectrexOptions *o) {
    if (!o || !o->cart_path) return NULL;
    FILE *f = fopen(o->cart_path, "rb");
    if (!f) { perror(o->cart_path); return NULL; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz <= 0 || sz > 32768) { fprintf(stderr, "deepeel: vectrex: cartridge must be 1..32768 bytes\n"); fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    memset(vx_cart_bytes, 0xff, sizeof vx_cart_bytes);
    if (fread(vx_cart_bytes, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return NULL; }
    fclose(f);
    vx_cart_len = (uint32_t)sz;
    VxWrap *w = calloc(1, sizeof *w);
    DpMachine *m = calloc(1, sizeof *m);
    if (!w || !m) { free(w); free(m); return NULL; }
    memset(w->bios, 0xff, sizeof w->bios);
    if (o->bios_path && *o->bios_path) {
        FILE *b = fopen(o->bios_path, "rb");
        if (!b) { perror(o->bios_path); free(w); free(m); return NULL; }
        uint8_t tmp[8192];
        size_t n = fread(tmp, 1, sizeof tmp, b);
        fclose(b);
        if (n != 4096 && n != 8192) { fprintf(stderr, "deepeel: vectrex: BIOS must be 4 or 8 KiB\n"); free(w); free(m); return NULL; }
        memcpy(w->bios + (8192 - n), tmp, n);
        (void)tmp;
    } else {
        const unsigned entry = cart_entry(vx_cart_bytes, vx_cart_len);
        w->bios[0x1ffe] = (uint8_t)(entry >> 8);
        w->bios[0x1fff] = (uint8_t)entry;
    }
    w->v.bios = w->bios;
    vx_reset(&w->v);
    vx_maps(&w->v);
    m->name = "vectrex";
    m->plat = dp_vectrex_platform();
    m->isa = dp_isa_m6809();
    m->impl = w;
    m->linear = 1;
    m->code_base = 0;
    m->work_ram_base = 0xc800u; m->work_ram_len = 0x400u;
    m->ram_index = vx_ram_index; m->ram_addr = vx_ram_addr;
    m->ram_view = vx_ram_view; m->ram_view_len = 0x400u; m->ram_size = 0x400u;
    m->state_bytes = vx_state_bytes; m->save = vx_save; m->load = vx_load;
    m->fetch = vx_fetch; m->fetch_n = vx_fetch_n; m->rom_index = vx_rom_index;
    m->run = vx_run; m->pc = vx_pc; m->set_pc = vx_set_pc;
    m->invert_condition = vx_invert_condition;
    m->state_hash = vx_state_hash; m->ctx_reg_hash = vx_ctx_hash;
    m->poke = vx_poke; m->observe = vx_observe;
    m->clone = vx_clone; m->close = vx_close;
    return m;
}
