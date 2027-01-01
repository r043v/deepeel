// vectrex_machine.c: the Vectrex (6809 + 6522 VIA + AY-3-8912) as a
// DpMachine.  The m0boy runtime supplies the CPU/VIA reference semantics;
// this wrapper adds the kernel's memory geometry, state snapshots and the
// data read/write observers (on_read/on_write) the explorer needs.
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>

#include "../core/dpmachine.h"
#include "../explore/core.h"

#include "vectrex.h"

VX_CART_TL const uint8_t *vectrex_cart;
VX_CART_TL unsigned vectrex_cart_size;

void vx_draw(Vectrex *v, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
             unsigned z, unsigned cycles) {
    (void)v; (void)x0; (void)y0; (void)x1; (void)y1; (void)z; (void)cycles;
}

typedef struct {
    Vectrex v;
    uint8_t *cart;
    size_t cart_size;
    uint8_t bios[8192];
    int has_bios, index_bios;
    const DpObservers *obs;
    void *user;
    uint8_t *image;
    size_t image_size;
} VxWrap;

static void vx_access(void *context, uint16_t addr, uint8_t value, int write) {
    VxWrap *w = context;
    if (!w || !w->obs) return;
    if (write) {
        if (w->obs->on_write) w->obs->on_write(w->user, addr, value);
    } else if (w->obs->on_read) {
        w->obs->on_read(w->user, addr, value);
    }
}

static void vx_rebind(VxWrap *w) {
    Vectrex *v = &w->v;
    vectrex_cart = w->cart;
    vectrex_cart_size = (unsigned)w->cart_size;
    vx_access_hook = vx_access;
    vx_access_ctx = w;
    v->bios = w->bios;
    for (unsigned page = 0; page < 64; ++page) {
        const unsigned at = page << 10;
        v->rmap[page] = NULL;
        v->wmap[page] = NULL;
        if (at + 1024u <= w->cart_size)
            v->rmap[page] = w->cart + at;
        else if (at >= 0xc800u && at < 0xd000u) {
            v->rmap[page] = v->ram;
            v->wmap[page] = v->ram;
        } else if (at >= 0xe000u)
            v->rmap[page] = w->bios + (at - 0xe000u);
    }
}

// Without a system ROM the reset vector points past the "g GCE" header.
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

static int64_t vx_rom_index(DpMachine *m, uint32_t a) {
    const VxWrap *w = m->impl;
    a &= 0xffffu;
    if (a < w->cart_size) return (int64_t)a;
    if (w->index_bios && a >= 0xe000u) return (int64_t)a;
    return -1;
}

static uint8_t vx_fetch(DpMachine *m, uint32_t a) {
    const VxWrap *w = m->impl;
    a &= 0xffffu;
    if (a < w->cart_size) return w->cart[a];
    if (a >= 0xc800u && a < 0xd000u) return w->v.ram[a & 1023u];
    if (a >= 0xe000u && w->has_bios) return w->bios[a - 0xe000u];
    return 0xff;
}

static void vx_fetch_n(DpMachine *m, uint32_t a, uint8_t *out, unsigned n) {
    for (unsigned i = 0; i < n; ++i) out[i] = vx_fetch(m, a + i);
}

static int vx_run(DpMachine *m) {
    VxWrap *w = m->impl;
    Vectrex *v = &w->v;
    vx_rebind(w);
    const uint32_t stop = v->cpu.cycles + 1u;
    m6809_run(v, stop);
    via_sync(v, v->cpu.cycles);
    // the polling-loop skip stops at the frame's end: keep that end ahead of the clock
    while ((int32_t)(v->cpu.cycles - v->frame_end - VX_FRAME_CYCLES) >= 0) v->frame_end += VX_FRAME_CYCLES;
    return v->cpu.illegal < 1000u;
}

static uint32_t vx_pc(DpMachine *m) { return ((VxWrap *)m->impl)->v.cpu.pc; }
static void vx_set_pc(DpMachine *m, uint32_t pc) { ((VxWrap *)m->impl)->v.cpu.pc = (uint16_t)pc; }

static int vx_invert(DpMachine *m, int cond) {
    uint8_t *cc = &((VxWrap *)m->impl)->v.cpu.cc;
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
    const VxWrap *w = m->impl;
    Vectrex tmp = w->v;
    tmp.bios = NULL;
    memset(tmp.rmap, 0, sizeof tmp.rmap);
    memset(tmp.wmap, 0, sizeof tmp.wmap);
    memcpy(buf, &tmp, sizeof tmp);
}

static void vx_load(DpMachine *m, const uint8_t *buf) {
    VxWrap *w = m->impl;
    memcpy(&w->v, buf, sizeof w->v);
    vx_rebind(w);
}

static uint64_t vx_fnv(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * UINT64_C(1099511628211);
    return h;
}

static uint64_t vx_state_hash(DpMachine *m) {
    Vectrex t = ((VxWrap *)m->impl)->v;
    t.bios = NULL;
    memset(t.rmap, 0, sizeof t.rmap);
    memset(t.wmap, 0, sizeof t.wmap);
    t.cpu.cycles = 0; t.cpu.start = 0; t.cpu.writes = 0;
    t.via.time = t.via.accesses = t.via.segments = 0;
    t.via.ay_epoch = t.via.pen_cycles = t.via.pen_sig = t.via.calm = 0;
    t.via.spin_cycles = t.via.spin_accesses = t.via.spin_writes = t.via.skipped = 0;
    t.via.spin_pc = t.via.spin_x = t.via.spin_y = t.via.spin_u = t.via.spin_s = 0;   // the spin detector's snapshot
    t.via.spin_a = t.via.spin_b = t.via.spin_dp = t.via.spin_cc = t.via.spin_ifr = 0;
    t.frame_end = 0;
    return vx_fnv(UINT64_C(14695981039346656037), &t, sizeof t);
}

static uint64_t vx_ctx_hash(DpMachine *m) {
    const Vectrex *v = &((VxWrap *)m->impl)->v;
    uint64_t h = UINT64_C(14695981039346656037);
    h = vx_fnv(h, &v->cpu.a, 1);
    h = vx_fnv(h, &v->cpu.b, 1);
    h = vx_fnv(h, &v->cpu.dp, 1);
    h = vx_fnv(h, &v->cpu.cc, 1);
    h = vx_fnv(h, &v->cpu.x, 2);
    h = vx_fnv(h, &v->cpu.y, 2);
    h = vx_fnv(h, &v->cpu.u, 2);
    h = vx_fnv(h, &v->cpu.s, 2);
    h = vx_fnv(h, &v->cpu.pc, 2);
    return h;
}

static uint64_t vx_wrap_frame(DpMachine *m) {
    return ((VxWrap *)m->impl)->v.cpu.cycles / VX_FRAME_CYCLES;
}

static void vx_observe(DpMachine *m, const DpObservers *o, void *user) {
    VxWrap *w = m->impl;
    w->obs = o; w->user = user;
    vx_rebind(w);
}

static int64_t vx_ram_index(DpMachine *m, uint32_t a) {
    (void)m;
    a &= 0xffffu;
    return a >= 0xc800u && a < 0xcc00u ? (int64_t)(a - 0xc800u) : -1;
}
static uint32_t vx_ram_addr(DpMachine *m, uint32_t i) { (void)m; return 0xc800u + i; }
static const uint8_t *vx_ram_view(DpMachine *m) { return ((VxWrap *)m->impl)->v.ram; }

static void vx_poke(DpMachine *m, uint32_t a, uint8_t v) {
    VxWrap *w = m->impl;
    a &= 0xffffu;
    if (a >= 0xc800u && a < 0xcc00u) w->v.ram[a & 1023u] = v;
}

static int vx_cut_pc(DpMachine *m, uint32_t pc) {
    const VxWrap *w = m->impl;
    pc &= 0xffffu;
    if (pc < w->cart_size) return 0;
    if (pc >= 0xc800u && pc < 0xcc00u) return 0;
    if (w->has_bios && pc >= 0xe000u) return 0;
    return 1;
}
static int vx_cut_sp(DpMachine *m) {
    uint32_t sp = ((VxWrap *)m->impl)->v.cpu.s;
    return !(sp >= 0xc800u && sp < 0xcc00u);
}

static void vx_set_input(DpMachine *m, uint32_t mask) {
    Vectrex *v = &((VxWrap *)m->impl)->v;
    v->joy_x = (mask & DP_IN_LEFT) ? 0 : (mask & DP_IN_RIGHT) ? 255 : 128;
    v->joy_y = (mask & DP_IN_UP) ? 255 : (mask & DP_IN_DOWN) ? 0 : 128;
    v->buttons = (uint8_t)(((mask & DP_IN_B1) ? 1 : 0) | ((mask & DP_IN_B2) ? 2 : 0) |
                           ((mask & DP_IN_C) ? 4 : 0) | ((mask & DP_IN_X) ? 8 : 0));
    // the second controller: its pots on the multiplexer's channels 2 and 3, its buttons in the high nibble
    const uint32_t two = mask >> DP_IN_PORT2;
    v->joy2_x = (two & DP_IN_LEFT) ? 0 : (two & DP_IN_RIGHT) ? 255 : 128;
    v->joy2_y = (two & DP_IN_UP) ? 255 : (two & DP_IN_DOWN) ? 0 : 128;
    v->buttons |= (uint8_t)(((two & DP_IN_B1) ? 0x10 : 0) | ((two & DP_IN_B2) ? 0x20 : 0) |
                            ((two & DP_IN_C) ? 0x40 : 0) | ((two & DP_IN_X) ? 0x80 : 0));
    v->via.ay[14] = (uint8_t)~v->buttons;
}

static unsigned vx_domains(DpMachine *m, DpDomain *out, unsigned max) {
    const Vectrex *v = &((VxWrap *)m->impl)->v;
    const DpDomain all[] = {
        {"wram", v->ram, sizeof v->ram},
        {"cpu_regs", (const uint8_t *)&v->cpu, offsetof(M6809, pc) + sizeof v->cpu.pc},
        {"via", (const uint8_t *)&v->via, offsetof(VIA, time)},       // ports, timers, the analog side and the PSG registers
        {"psg", (const uint8_t *)&v->sound, sizeof v->sound},
    };
    unsigned n = 0;
    for (; n < sizeof all / sizeof *all && n < max; ++n) out[n] = all[n];
    return n;
}

// The cartridge entry after the "g GCE" header and the CPU vectors of the
// system ROM (SWI3, SWI2, FIRQ, IRQ, SWI, NMI, reset; big-endian 16-bit
// cells at $FFF2-$FFFE).  A handler no run takes is still a code root for
// the explorer: it is queued as a forced start (never counted as executed
// code of the natural flow).
static unsigned vx_vector_seeds(DpMachine *m, uint32_t *out, unsigned max) {
    VxWrap *w = m->impl;
    unsigned n = 0;
    uint32_t entry = cart_entry(w->cart, w->cart_size);
    if (entry && entry < w->cart_size && n < max) out[n++] = entry;
    if (!w->has_bios) return n;
    for (uint32_t cell = 0xfff2; cell <= 0xfffe && n < max; cell += 2) {
        const uint32_t to = ((uint32_t)vx_fetch(m, cell) << 8) | vx_fetch(m, cell + 1);
        if (vx_rom_index(m, to) < 0) continue;
        unsigned pad = 1;
        for (unsigned k = 0; k < 8 && pad; k++) {
            const uint8_t b = vx_fetch(m, to + k);
            pad = b == 0x00 || b == 0xff;
        }
        if (pad) continue;
        unsigned dup = 0;
        for (unsigned j = 0; j < n; j++) dup |= out[j] == to;
        if (!dup) out[n++] = to;
    }
    return n;
}

static DpMachine *vx_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    VxWrap *w = m->impl;
    return dp_machine_vectrex(w->cart, w->cart_size, w->has_bios ? w->bios : NULL,
                              w->has_bios ? 8192 : 0);
}
static void vx_close(DpMachine *m) {
    VxWrap *w = m->impl;
    free(w->cart);
    free(w->image);
    free(w);
    free(m);
}

DpMachine *dp_machine_vectrex(const uint8_t *cart, size_t size, const uint8_t *bios, size_t bios_size) {
    if (!cart || !size || size > 0x8000u) return NULL;
    VxWrap *w = calloc(1, sizeof *w);
    DpMachine *m = calloc(1, sizeof *m);
    if (!w || !m) { free(w); free(m); return NULL; }
    w->cart = malloc(size);
    if (!w->cart) { free(w); free(m); return NULL; }
    memcpy(w->cart, cart, size);
    w->cart_size = size;
    if (bios) {
        if (bios_size == 8192) memcpy(w->bios, bios, 8192);
        else if (bios_size == 4096) {
            memset(w->bios, 0xff, 8192);
            memcpy(w->bios + 4096, bios, 4096);
        } else { free(w->cart); free(w); free(m); return NULL; }
        w->has_bios = 1;
    } else {
        memset(w->bios, 0xff, 8192);
        const unsigned entry = cart_entry(cart, size);
        w->bios[0x1ffe] = (uint8_t)(entry >> 8);
        w->bios[0x1fff] = (uint8_t)entry;
        w->has_bios = 0;
    }
    m->impl = w;
    vx_rebind(w);
    vx_reset(&w->v);
    w->v.fast_boot = 0;
    vx_rebind(w);

    /* Indexed image: the cartridge at 0, the system ROM at E000.  A campaign counts the cartridge alone
     * (DEEPEEL_CART_INDEX): its union, seeds and reports are all the size of the file. */
    if (getenv("DEEPEEL_CART_INDEX")) w->index_bios = 0;
    else w->index_bios = w->has_bios;
    size_t img_size = w->index_bios ? 0x10000u : (size > 0x8000u ? 0x8000u : size);
    w->image = calloc(img_size, 1);
    if (w->image) {
        memcpy(w->image, w->cart, size);
        if (w->index_bios) memcpy(w->image + 0xe000u, w->bios, 8192);
        w->image_size = img_size;
    }

    m->name = "vectrex";
    m->plat = dp_platform_vectrex();
    m->isa = dp_isa_m6809();
    m->code_base = 0;
    m->fixed_high = 0;
    m->work_ram_base = 0xc800u;
    m->work_ram_len = 0x0400u;
    m->rom_index = vx_rom_index;
    m->vector_seeds = vx_vector_seeds;
    m->fetch = vx_fetch;
    m->fetch_n = vx_fetch_n;
    m->run = vx_run;
    m->pc = vx_pc;
    m->set_pc = vx_set_pc;
    m->invert_condition = vx_invert;
    m->state_bytes = vx_state_bytes;
    m->save = vx_save;
    m->load = vx_load;
    m->state_hash = vx_state_hash;
    m->ctx_reg_hash = vx_ctx_hash;
    m->frame = vx_wrap_frame;
    m->observe = vx_observe;
    m->ram_index = vx_ram_index;
    m->ram_addr = vx_ram_addr;
    m->ram_view = vx_ram_view;
    m->ram_view_len = 0x0400u;
    m->ram_size = 0x0400u;
    m->poke = vx_poke;
    m->cut_pc = vx_cut_pc;
    m->cut_sp = vx_cut_sp;
    m->set_input = vx_set_input;
    m->frame_ns = 20000000;
    m->port2 = 1;
    m->domains = vx_domains;
    m->clone = vx_clone;
    m->close = vx_close;
    return m;
}
