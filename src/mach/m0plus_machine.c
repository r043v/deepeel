// m0plus_machine.c: deepeel's DpMachine over m0boy's Cortex-M0+ runtime
// (targets/m0plus/runtime: m0_cpu.c + m0_machine.c).  Flash/RAM bases follow
// the selected board: META (flash 0x4000, RAM 0x20000000) or Pokitto
// (flash 0, RAM 0x10000000).  The common board model models SysTick, NVIC
// and work RAM; unknown peripherals fault as the runtime does.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "../core/dpmachine.h"
#include "../platform/m0plus/m0plus_platform.h"
#include "m0_cpu.h"
#include "m0_machine.h"

typedef struct M0Wrap {
    M0Machine m;
    uint8_t *flash;
    size_t flash_size;
    uint32_t flash_base, ram_base;
    const DpObservers *obs;
    void *user;
    uint32_t step_pc, step_end;
} M0Wrap;

static uint32_t m0w_read(void *board, uint32_t a, unsigned width) {
    M0Wrap *w = (M0Wrap *)board;
    const uint32_t v = m0_machine_read(&w->m, a, width);
    if (w->obs && w->obs->on_read && (width == 1 || width == 2 || width == 4)) {
        if (w->step_end && (a + width <= w->step_pc || a >= w->step_end)) {
            for (unsigned i = 0; i < width; i++)
                w->obs->on_read(w->user, a + i, (uint8_t)(v >> (8 * i)));
        } else if (!w->step_end) {
            for (unsigned i = 0; i < width; i++)
                w->obs->on_read(w->user, a + i, (uint8_t)(v >> (8 * i)));
        }
    }
    return v;
}
static void m0w_write(void *board, uint32_t a, uint32_t v, unsigned width) {
    M0Wrap *w = (M0Wrap *)board;
    m0_machine_write(&w->m, a, v, width);
    if (w->obs && w->obs->on_write && (width == 1 || width == 2 || width == 4))
        for (unsigned i = 0; i < width; i++)
            w->obs->on_write(w->user, a + i, (uint8_t)(v >> (8 * i)));
}

static uint8_t m0_peek(const M0Wrap *w, uint32_t a) {
    if (a >= w->flash_base && (uint64_t)a < (uint64_t)w->flash_base + w->flash_size)
        return w->flash[a - w->flash_base];
    if (a >= w->ram_base && (uint64_t)a < (uint64_t)w->ram_base + sizeof w->m.ram)
        return w->m.ram[a - w->ram_base];
    return 0xff;
}
static uint16_t m0_peek16(const M0Wrap *w, uint32_t a) {
    return (uint16_t)(m0_peek(w, a) | (m0_peek(w, a + 1) << 8));
}
static uint8_t m0_fetch(DpMachine *m, uint32_t a) { return m0_peek(m->impl, a); }
static void m0_fetch_n(DpMachine *m, uint32_t a, uint8_t *o, unsigned n) {
    for (unsigned i = 0; i < n; i++) o[i] = m0_fetch(m, a + i);
}
static int64_t m0_rom_index(DpMachine *m, uint32_t a) {
    M0Wrap *w = m->impl;
    return a >= w->flash_base && (uint64_t)a < (uint64_t)w->flash_base + w->flash_size
               ? (int64_t)(a - w->flash_base) : -1;
}
static int64_t m0_ram_index(DpMachine *m, uint32_t a) {
    M0Wrap *w = m->impl;
    return a >= w->ram_base && (uint64_t)a < (uint64_t)w->ram_base + sizeof w->m.ram
               ? (int64_t)(a - w->ram_base) : -1;
}
static uint32_t m0_ram_addr(DpMachine *m, uint32_t i) { return ((M0Wrap *)m->impl)->ram_base + i; }
static const uint8_t *m0_ram_view(DpMachine *m) { return ((M0Wrap *)m->impl)->m.ram; }
static uint32_t m0_run_pc(DpMachine *m) { return ((M0Wrap *)m->impl)->m.cpu.r[15]; }
static void m0_run_set_pc(DpMachine *m, uint32_t pc) { ((M0Wrap *)m->impl)->m.cpu.r[15] = pc & ~1u; }
static int m0_run_step(DpMachine *m) {
    M0Wrap *w = m->impl;
    const uint32_t pc = w->m.cpu.r[15];
    const uint16_t op = m0_peek16(w, pc);
    const unsigned len = ((op & 0xf800u) >= 0xe800u) ? 4u : 2u;
    w->step_pc = pc; w->step_end = pc + len;
    if (w->obs && w->obs->on_step)
        w->obs->on_step(w->user, pc, (uint8_t)(op & 0xffu), 0);
    m0_cpu_step(&w->m.cpu);
    w->step_end = 0;
    return !w->m.cpu.fault;
}
static int m0_invert_condition(DpMachine *m, int cond) {
    M0Wrap *w = m->impl;
    M0Cpu *c = &w->m.cpu;
    const int n = c->n, z = c->z, v = c->v, cf = c->c;
    int cur = 0;
    switch (cond & 15) {
    case 0: cur = z; break; case 1: cur = !z; break;
    case 2: cur = cf; break; case 3: cur = !cf; break;
    case 4: cur = n; break; case 5: cur = !n; break;
    case 6: cur = v; break; case 7: cur = !v; break;
    case 8: cur = cf && !z; break; case 9: cur = !cf || z; break;
    case 10: cur = n == v; break; case 11: cur = n != v; break;
    case 12: cur = !z && n == v; break; case 13: cur = z || n != v; break;
    default: return 0;
    }
    const int target = !cur;
    int nn = n, zz = z, vv = v, cc = cf;
    switch (cond & 15) {
    case 0: zz = target ? 1 : 0; break;
    case 1: zz = target ? 0 : 1; break;
    case 2: cc = target ? 1 : 0; break;
    case 3: cc = target ? 0 : 1; break;
    case 4: nn = target ? 1 : 0; break;
    case 5: nn = target ? 0 : 1; break;
    case 6: vv = target ? 1 : 0; break;
    case 7: vv = target ? 0 : 1; break;
    case 8: if (target) { cc = 1; zz = 0; } else zz = 1; break;
    case 9: if (target) zz = 1; else { cc = 1; zz = 0; } break;
    case 10: vv = target ? nn : (nn ^ 1); break;
    case 11: vv = target ? (nn ^ 1) : nn; break;
    case 12: if (target) { zz = 0; vv = nn; } else zz = 1; break;
    default: if (target) zz = 1; else { zz = 0; vv = nn; } break;
    }
    c->n = (uint8_t)nn; c->z = (uint8_t)zz; c->v = (uint8_t)vv; c->c = (uint8_t)cc;
    return 1;
}
static uint32_t m0_state_bytes(DpMachine *m) { (void)m; return (uint32_t)sizeof(M0Machine); }
static void m0_save(DpMachine *m, uint8_t *buf) {
    M0Wrap *w = m->impl;
    M0Machine t = w->m;
    t.flash = NULL;
    t.peripheral = NULL;
    t.peripheral_read = NULL; t.peripheral_write = NULL; t.peripheral_tick = NULL;
    t.cpu.board = NULL; t.cpu.read = NULL; t.cpu.write = NULL; t.cpu.event = NULL;
    memcpy(buf, &t, sizeof t);
}
static void m0_restore_ptrs(M0Wrap *w) {
    w->m.flash = w->flash;
    w->m.peripheral = NULL;
    w->m.peripheral_read = NULL; w->m.peripheral_write = NULL; w->m.peripheral_tick = NULL;
    w->m.cpu.board = &w->m;
    w->m.cpu.read = m0w_read;
    w->m.cpu.write = m0w_write;
    w->m.cpu.event = m0_machine_tick;
}
static void m0_load(DpMachine *m, const uint8_t *buf) {
    M0Wrap *w = m->impl;
    M0Machine t;
    memcpy(&t, buf, sizeof t);
    w->m = t;
    m0_restore_ptrs(w);
}
static uint64_t m0_hash(uint64_t h, const void *d, size_t n) {
    const uint8_t *p = d;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= UINT64_C(1099511628211); }
    return h;
}
static uint64_t m0_state_hash(DpMachine *m) {
    M0Wrap *w = m->impl;
    M0Machine t = w->m;
    t.cpu.cycles = 0; t.cpu.stores = 0; t.accounted_cycles = 0;
    t.systick_val = 0; t.systick_ctrl &= ~(1u << 16);
    t.flash = NULL;
    t.peripheral = NULL;
    t.peripheral_read = NULL; t.peripheral_write = NULL; t.peripheral_tick = NULL;
    t.cpu.board = NULL; t.cpu.read = NULL; t.cpu.write = NULL; t.cpu.event = NULL;
    return m0_hash(UINT64_C(14695981039346656037), &t, sizeof t);
}
static uint64_t m0_ctx_hash(DpMachine *m) {
    M0Wrap *w = m->impl;
    uint64_t h = UINT64_C(14695981039346656037);
    h = m0_hash(h, w->m.cpu.r, sizeof w->m.cpu.r);
    uint8_t f[6] = { w->m.cpu.n, w->m.cpu.z, w->m.cpu.c, w->m.cpu.v, w->m.cpu.primask, w->m.cpu.exception };
    return m0_hash(h, f, sizeof f);
}
static int m0_get_regs(DpMachine *m, DpRegState *out) {
    M0Wrap *w = m->impl;
    dp_regstate_clear(out);
    for (unsigned i = 0; i < 16; i++) {
        out->v[i] = w->m.cpu.r[i];
        out->known[i] = 0x0f;
    }
    return 1;
}
static void m0_poke(DpMachine *m, uint32_t a, uint8_t v) {
    M0Wrap *w = m->impl;
    if (a >= w->ram_base && (uint64_t)a < (uint64_t)w->ram_base + sizeof w->m.ram)
        w->m.ram[a - w->ram_base] = v;
}
static void m0_observe(DpMachine *m, const DpObservers *o, void *user) {
    M0Wrap *w = m->impl; w->obs = o; w->user = user;
}
static void m0_close(DpMachine *m) {
    M0Wrap *w = m->impl;
    free(w->flash); free(w); free(m);
}
static DpMachine *m0_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    M0Wrap *o = m->impl;
    M0Wrap *w = calloc(1, sizeof *w);
    DpMachine *c = calloc(1, sizeof *c);
    if (!w || !c) { free(w); free(c); return NULL; }
    *c = *m; c->impl = w; c->clone = m0_clone;
    w->flash_size = o->flash_size; w->flash_base = o->flash_base; w->ram_base = o->ram_base;
    w->flash = malloc(o->flash_size);
    if (!w->flash) { free(w); free(c); return NULL; }
    memcpy(w->flash, o->flash, o->flash_size);
    m0_machine_init(&w->m, w->flash, w->flash_size, w->flash_base, w->ram_base);
    m0_restore_ptrs(w);
    return c;
}

DpMachine *dp_machine_m0plus(const DpM0plusOptions *o) {
    if (!o || !o->firmware || !o->size) return NULL;
    M0Wrap *w = calloc(1, sizeof *w);
    DpMachine *m = calloc(1, sizeof *m);
    if (!w || !m) { free(w); free(m); return NULL; }
    w->flash_size = o->size;
    w->flash_base = o->pokitto ? 0u : 0x4000u;
    w->ram_base = o->pokitto ? 0x10000000u : 0x20000000u;
    w->flash = malloc(o->size);
    if (!w->flash) { free(w); free(m); return NULL; }
    memcpy(w->flash, o->firmware, o->size);
    m0_machine_init(&w->m, w->flash, w->flash_size, w->flash_base, w->ram_base);
    m0_restore_ptrs(w);
    m->name = "m0plus";
    m->plat = dp_m0plus_platform();
    m->isa = dp_isa_m0plus();
    m->impl = w;
    m->linear = 1;
    m->code_base = w->flash_base;
    m->work_ram_base = w->ram_base; m->work_ram_len = sizeof w->m.ram;
    m->ram_index = m0_ram_index; m->ram_addr = m0_ram_addr;
    m->ram_view = m0_ram_view; m->ram_view_len = sizeof w->m.ram; m->ram_size = sizeof w->m.ram;
    m->state_bytes = m0_state_bytes; m->save = m0_save; m->load = m0_load;
    m->fetch = m0_fetch; m->fetch_n = m0_fetch_n; m->rom_index = m0_rom_index;
    m->run = m0_run_step; m->pc = m0_run_pc; m->set_pc = m0_run_set_pc;
    m->invert_condition = m0_invert_condition;
    m->state_hash = m0_state_hash; m->ctx_reg_hash = m0_ctx_hash;
    m->get_regs = m0_get_regs;
    m->poke = m0_poke; m->observe = m0_observe;
    m->clone = m0_clone; m->close = m0_close;
    return m;
}
