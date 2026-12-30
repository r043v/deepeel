// m0plus_machine.c: Cortex-M0+ machines for deepeel.  Both boards are m0boy's
// runtime, the same the recompiled programs link: SAMD21 (META, samd21.c) and
// LPC11U68 (Pokitto, lpc11u68.c).  This file only adds the observers on CPU
// data reads and writes, the domains and the save states; flash is indexed by
// file offset.
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../core/dpmachine.h"
#include "../explore/core.h"

#include "lpc11u68.h"
#include "m0_cpu.h"
#include "m0_machine.h"
#include "samd21.h"

enum { M0_FLASH = 0x40000 };

typedef struct {
    union { Samd21 meta; Lpc11u68 pk; } u;
    int pokitto;
    uint8_t *firmware;
    size_t fw_size;
    uint16_t *pixels;
    const DpObservers *obs;
    void *user;
    uint8_t *image;
    size_t image_size;
} M0Wrap;

_Static_assert(offsetof(M0Wrap, u) == 0, "M0Wrap.u must be first");
_Static_assert(offsetof(Lpc11u68, m) == 0, "Lpc11u68.m must be first");

static void m0_notify_read(M0Wrap *w, uint32_t addr, uint32_t value, unsigned width) {
    if (!w->obs || !w->obs->on_read) return;
    for (unsigned i = 0; i < width; ++i)
        w->obs->on_read(w->user, addr + i, (uint8_t)(value >> (8 * i)));
}
static void m0_notify_write(M0Wrap *w, uint32_t addr, uint32_t value, unsigned width) {
    if (!w->obs || !w->obs->on_write) return;
    for (unsigned i = 0; i < width; ++i)
        w->obs->on_write(w->user, addr + i, (uint8_t)(value >> (8 * i)));
}

// ---------------------------------------------------------------- META ---

static uint32_t meta_cpu_read(void *board, uint32_t addr, unsigned width) {
    M0Wrap *w = board;
    uint32_t v = m0_machine_read(&w->u.meta.m, addr, width);
    m0_notify_read(w, addr, v, width);
    return v;
}
static void meta_cpu_write(void *board, uint32_t addr, uint32_t value, unsigned width) {
    M0Wrap *w = board;
    m0_machine_write(&w->u.meta.m, addr, value, width);
    m0_notify_write(w, addr, value, width);
}

static uint32_t meta_raw_read(M0Wrap *w, uint32_t addr, unsigned width) {
    M0Machine *m = &w->u.meta.m;
    if (addr >= m->flash_base && (uint64_t)addr - m->flash_base + width <= m->flash_size) {
        uint32_t v = 0;
        for (unsigned i = 0; i < width; ++i) v |= (uint32_t)m->flash[addr - m->flash_base + i] << (8 * i);
        return v;
    }
    if (addr >= m->ram_base && (uint64_t)addr - m->ram_base + width <= sizeof m->ram) {
        uint32_t v = 0;
        for (unsigned i = 0; i < width; ++i) v |= (uint32_t)m->ram[addr - m->ram_base + i] << (8 * i);
        return v;
    }
    return m0_machine_read(m, addr, width);
}

// ------------------------------------------------------------- Pokitto ---

static uint32_t pk_cpu_read(void *board, uint32_t addr, unsigned width) {
    M0Wrap *w = board;
    uint32_t v = m0_machine_read(&w->u.pk.m, addr, width);
    m0_notify_read(w, addr, v, width);
    return v;
}
static void pk_cpu_write(void *board, uint32_t addr, uint32_t value, unsigned width) {
    M0Wrap *w = board;
    m0_machine_write(&w->u.pk.m, addr, value, width);
    m0_notify_write(w, addr, value, width);
}
// Puts the observers on the board's CPU accesses.  cpu.board is the M0Machine, at the same address as the wrapper.
static void pk_bind(M0Wrap *w) {
    M0Machine *m = &w->u.pk.m;
    m->cpu.read = pk_cpu_read;
    m->cpu.write = pk_cpu_write;
}

// Flash and SRAM only, without side effects: what an instruction fetch sees.
static uint32_t pk_raw_read(M0Wrap *w, uint32_t addr, unsigned width) {
    const M0Machine *m = &w->u.pk.m;
    const uint8_t *p = addr < m->flash_size && m->flash_size - addr >= width
                       ? m->flash + addr : lpc11u68_ram(&w->u.pk, addr, width);
    if (!p) p = lpc11u68_rom(addr, width);   // the IAP entry
    uint32_t v = 0;
    for (unsigned i = 0; p && i < width; ++i) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

// ------------------------------------------------------------- machine ---

static M0Wrap *wrap_of(DpMachine *m) { return m->impl; }
static M0Machine *mmachine(DpMachine *m) {
    M0Wrap *w = wrap_of(m);
    return w->pokitto ? &w->u.pk.m : &w->u.meta.m;
}

static uint8_t m0_fetch(DpMachine *m, uint32_t addr) {
    M0Wrap *w = wrap_of(m);
    return (uint32_t)(w->pokitto ? pk_raw_read(w, addr, 1) : meta_raw_read(w, addr, 1)) & 0xffu;
}
static void m0_fetch_n(DpMachine *m, uint32_t addr, uint8_t *out, unsigned n) {
    for (unsigned i = 0; i < n; ++i) out[i] = m0_fetch(m, addr + i);
}

static int64_t m0_rom_index(DpMachine *m, uint32_t addr) {
    M0Wrap *w = wrap_of(m);
    const uint32_t base = w->pokitto ? 0u : 0x4000u;
    if (addr < base) return -1;
    uint64_t off = (uint64_t)addr - base;
    return off < w->fw_size ? (int64_t)off : -1;
}

// The handlers of the vector table at the start of the image (entries 1..47, Thumb bit set): code an interrupt that no
// run took never reaches otherwise.
static unsigned m0_vector_seeds(DpMachine *m, uint32_t *out, unsigned max) {
    const uint32_t base = wrap_of(m)->pokitto ? 0u : 0x4000u;
    unsigned n = 0;
    for (uint32_t v = 1; v < 48 && n < max; v++) {
        uint32_t to = 0;
        for (unsigned k = 0; k < 4; k++) to |= (uint32_t)m->fetch(m, base + v * 4 + k) << (8 * k);
        if (!(to & 1u) || m0_rom_index(m, to & ~1u) < 0) continue;
        to &= ~1u;
        unsigned dup = 0;
        for (unsigned j = 0; j < n; j++) dup |= out[j] == to;
        if (!dup) out[n++] = to;
    }
    return n;
}

static int m0_run(DpMachine *m) {
    M0Wrap *w = wrap_of(m);
    M0Machine *mm = mmachine(m);
    M0Cpu *cpu = &mm->cpu;
    if (cpu->fault) return 0;
    const uint32_t pc = cpu->r[15];
    const uint32_t op = w->pokitto ? pk_raw_read(w, pc, 2) : meta_raw_read(w, pc, 2);
    uint32_t op2 = 0;
    if ((op & 0xf800u) >= 0xe800u)
        op2 = w->pokitto ? pk_raw_read(w, pc + 2, 2) : meta_raw_read(w, pc + 2, 2);
    m0_cpu_execute(cpu, pc, (uint16_t)op, (uint16_t)op2);
    return !cpu->fault;
}

static uint32_t m0_pc(DpMachine *m) { return mmachine(m)->cpu.r[15]; }
static void m0_set_pc(DpMachine *m, uint32_t pc) { mmachine(m)->cpu.r[15] = pc; }

static int m0_invert(DpMachine *m, int cond) {
    M0Cpu *c = &mmachine(m)->cpu;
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

static uint32_t m0_state_bytes(DpMachine *m) {
    M0Wrap *w = wrap_of(m);
    return (uint32_t)(w->pokitto ? sizeof(Lpc11u68) : sizeof(Samd21));
}

static void m0_save(DpMachine *m, uint8_t *buf) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) {
        Lpc11u68 tmp = w->u.pk;
        lpc11u68_detach(&tmp);
        memcpy(buf, &tmp, sizeof tmp);
    } else {
        Samd21 tmp = w->u.meta;
        tmp.m.flash = NULL;
        tmp.m.peripheral = NULL;
        tmp.m.peripheral_read = NULL;
        tmp.m.peripheral_write = NULL;
        tmp.m.peripheral_tick = NULL;
        tmp.m.cpu.board = NULL;
        tmp.m.cpu.read = NULL;
        tmp.m.cpu.write = NULL;
        tmp.m.cpu.event = NULL;
        tmp.pix = NULL;
        tmp.step_hook = NULL;
        tmp.hook_ctx = NULL;
        tmp.mmio = NULL;
        tmp.sd.read = NULL;
        tmp.sd.write = NULL;
        tmp.sd.context = NULL;
        tmp.flash_rw = NULL;
        memcpy(buf, &tmp, sizeof tmp);
    }
}

static void m0_load(DpMachine *m, const uint8_t *buf) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) {
        memcpy(&w->u.pk, buf, sizeof w->u.pk);
        lpc11u68_attach(&w->u.pk, w->firmware, w->fw_size);
        w->u.pk.lcd = w->pixels;    // lpc11u68_screen would clear the picture
        pk_bind(w);
    } else {
        Samd21 keep = w->u.meta;
        M0PeripheralRead pr = keep.m.peripheral_read;
        M0PeripheralWrite pw = keep.m.peripheral_write;
        M0PeripheralTick pt = keep.m.peripheral_tick;
        memcpy(&w->u.meta, buf, sizeof w->u.meta);
        Samd21 *s = &w->u.meta;
        s->m.flash = w->firmware;
        s->m.flash_size = w->fw_size;
        s->m.peripheral = s;
        s->m.peripheral_read = pr;
        s->m.peripheral_write = pw;
        s->m.peripheral_tick = pt;
        s->m.cpu.board = &s->m;
        s->m.cpu.read = meta_cpu_read;
        s->m.cpu.write = meta_cpu_write;
        s->m.cpu.event = m0_machine_tick;
        s->pix = w->pixels;
        s->step_hook = keep.step_hook;
        s->hook_ctx = keep.hook_ctx;
        s->mmio = keep.mmio;
        s->sd.read = keep.sd.read;
        s->sd.write = keep.sd.write;
        s->sd.context = keep.sd.context;
        s->flash_rw = keep.flash_rw;
    }
}

static uint64_t m0_fnv(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * UINT64_C(1099511628211);
    return h;
}

static uint64_t m0_state_hash(DpMachine *m) {
    const uint32_t n = m0_state_bytes(m);
    uint8_t *buf = malloc(n ? n : 1);
    if (!buf) return 0;
    m0_save(m, buf);
    M0Machine *t = (M0Machine *)buf;   // first member of both board structs
    t->cpu.cycles = 0;                 // free-running counters: a loop must hash equal
    t->cpu.stores = 0;
    t->accounted_cycles = 0;
    t->systick_val = 0;
    t->systick_ctrl &= ~(1u << 16);
    if (wrap_of(m)->pokitto) {
        Lpc11u68 *pk = (Lpc11u68 *)buf;
        pk->frames = 0;
        pk->frame_phase = 0;
    }
    uint64_t h = m0_fnv(UINT64_C(14695981039346656037), buf, n);
    free(buf);
    return h;
}

static uint64_t m0_ctx_hash(DpMachine *m) {
    const M0Cpu *c = &mmachine(m)->cpu;
    uint64_t h = UINT64_C(14695981039346656037);
    h = m0_fnv(h, c->r, sizeof c->r);
    h = m0_fnv(h, &c->n, 1); h = m0_fnv(h, &c->z, 1);
    h = m0_fnv(h, &c->c, 1); h = m0_fnv(h, &c->v, 1);
    h = m0_fnv(h, &c->primask, 1); h = m0_fnv(h, &c->exception, 1);
    return h;
}

static uint64_t m0_frame(DpMachine *m) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) return w->u.pk.frames; // 1/60 s at the clock the PLL registers give
    return w->u.meta.m.cpu.cycles / 800000u;
}

static void m0_observe(DpMachine *m, const DpObservers *o, void *user) {
    M0Wrap *w = m->impl;
    w->obs = o; w->user = user;
}

static int64_t m0_ram_index(DpMachine *m, uint32_t a) {
    const M0Machine *mm = mmachine(m);
    if (a < mm->ram_base) return -1;
    const uint64_t off = (uint64_t)a - mm->ram_base;
    return off < mm->ram_size ? (int64_t)off : -1;
}
static uint32_t m0_ram_addr(DpMachine *m, uint32_t i) { return mmachine(m)->ram_base + i; }
static const uint8_t *m0_ram_view(DpMachine *m) { return mmachine(m)->ram; }

static int m0_get_regs(DpMachine *m, DpRegState *out) {
    const M0Cpu *c = &mmachine(m)->cpu;
    dp_regstate_clear(out);
    for (unsigned i = 0; i < 16; i++) {
        out->v[i] = c->r[i];
        out->known[i] = 0x0f;
    }
    return 1;
}

static void m0_poke(DpMachine *m, uint32_t a, uint8_t v) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) {
        uint8_t *p = lpc11u68_ram(&w->u.pk, a, 1);
        if (p) *p = v;
    } else {
        M0Machine *mm = &w->u.meta.m;
        if (a >= mm->ram_base && a - mm->ram_base < mm->ram_size) mm->ram[a - mm->ram_base] = v;
    }
}

static int m0_cut_pc(DpMachine *m, uint32_t pc) {
    M0Wrap *w = wrap_of(m);
    const uint32_t base = w->pokitto ? 0u : 0x4000u;
    if (pc >= base && (uint64_t)pc - base < w->fw_size) return 0;
    if (w->pokitto) return lpc11u68_ram(&w->u.pk, pc, 1) == NULL && !lpc11u68_rom(pc, 2);
    const M0Machine *mm = &w->u.meta.m;
    return !(pc >= mm->ram_base && (uint64_t)pc - mm->ram_base < mm->ram_size);
}
static int m0_cut_sp(DpMachine *m) {
    M0Wrap *w = wrap_of(m);
    M0Machine *mm = mmachine(m);
    const uint32_t sp = mm->cpu.r[13];
    if (!w->pokitto) return !(sp >= mm->ram_base && (uint64_t)sp - mm->ram_base < mm->ram_size);
    // a full descending stack may start at the very end of a bank
    return lpc11u68_ram(&w->u.pk, sp - 4u, 4) == NULL && lpc11u68_ram(&w->u.pk, sp, 4) == NULL;
}

static void m0_set_input(DpMachine *m, uint32_t mask) {
    M0Wrap *w = wrap_of(m);
    uint8_t pressed = (uint8_t)(((mask & DP_IN_DOWN) ? 1 : 0) | ((mask & DP_IN_LEFT) ? 2 : 0) |
                                ((mask & DP_IN_RIGHT) ? 4 : 0) | ((mask & DP_IN_UP) ? 8 : 0) |
                                ((mask & DP_IN_B1) ? 16 : 0) | ((mask & DP_IN_B2) ? 32 : 0) |
                                ((mask & DP_IN_START) ? 64 : 0) | ((mask & DP_IN_SELECT) ? 128 : 0));
    if (w->pokitto) lpc11u68_buttons(&w->u.pk, pressed);
    else samd21_buttons(&w->u.meta, pressed);
}

#define SPAN(type, first, end) offsetof(type, first), offsetof(type, end) - offsetof(type, first)

static unsigned m0_domains(DpMachine *m, DpDomain *out, unsigned max) {
    M0Wrap *w = wrap_of(m);
    M0Machine *mm = mmachine(m);
    DpDomain all[8] = {
        {"wram", mm->ram, mm->ram_size},
        {"cpu_regs", (const uint8_t *)mm->cpu.r, sizeof mm->cpu.r},
        /* n z c v primask fault exception */
        {"cpu_flags", &mm->cpu.n, offsetof(M0Cpu, exception) + 1 - offsetof(M0Cpu, n)},
        {"irq", (const uint8_t *)&mm->systick_ctrl,
         offsetof(M0Machine, svcall_priority) + 1 - offsetof(M0Machine, systick_ctrl)},
    };
    unsigned count = 4;
    /* the boards' device state: the spans that hold no host pointer */
    if (w->pokitto) {
        const uint8_t *b = (const uint8_t *)&w->u.pk;
        const struct { const char *name; size_t at, size; } spans[] = {
            {"sram1", offsetof(Lpc11u68, sram1), sizeof w->u.pk.sram1},
            {"usbsram", offsetof(Lpc11u68, usbsram), sizeof w->u.pk.usbsram},
            {"devices", SPAN(Lpc11u68, syscon, flash_rw)},
            {"eeprom", offsetof(Lpc11u68, eeprom), sizeof w->u.pk.eeprom},
        };
        for (unsigned i = 0; i < sizeof spans / sizeof *spans; ++i)
            all[count++] = (DpDomain){spans[i].name, b + spans[i].at, spans[i].size};
    } else {
        const uint8_t *b = (const uint8_t *)&w->u.meta;
        const struct { const char *name; size_t at, size; } spans[] = {
            {"devices", SPAN(Samd21, next_event, pix)},
            {"nvm", SPAN(Samd21, page_buffer, step_hook)},
        };
        for (unsigned i = 0; i < sizeof spans / sizeof *spans; ++i)
            all[count++] = (DpDomain){spans[i].name, b + spans[i].at, spans[i].size};
    }
    unsigned n = 0;
    for (; n < count && n < max; ++n) out[n] = all[n];
    return n;
}

static int m0_render(DpMachine *m, uint32_t *argb, unsigned cap, int *rw, int *rh) {
    M0Wrap *w = wrap_of(m);
    const unsigned width = w->pokitto ? LPC11U68_LCD_W : SAMD21_W, height = w->pokitto ? LPC11U68_LCD_H : SAMD21_H;
    if (!w->pixels || cap < width * height) return 0;
    for (unsigned i = 0; i < width * height; ++i) {
        const uint16_t c = w->pixels[i];
        const uint32_t r = ((c >> 11) & 31u) << 3, g = ((c >> 5) & 63u) << 2, b = (c & 31u) << 3;
        argb[i] = 0xff000000u | r << 16 | g << 8 | b;
    }
    *rw = (int)width; *rh = (int)height;
    return 1;
}

static DpMachine *m0_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    M0Wrap *w = m->impl;
    return dp_machine_m0plus(w->pokitto, w->firmware, w->fw_size);
}

static void m0_close(DpMachine *m) {
    M0Wrap *w = m->impl;
    free(w->firmware);
    free(w->image);
    free(w->pixels);
    free(w);
    free(m);
}

DpMachine *dp_machine_m0plus(int pokitto, const uint8_t *firmware, size_t size) {
    if (!firmware || size < 8 || size > M0_FLASH) return NULL;
    M0Wrap *w = calloc(1, sizeof *w);
    DpMachine *m = calloc(1, sizeof *m);
    if (!w || !m) { free(w); free(m); return NULL; }
    w->firmware = malloc(size);
    if (!w->firmware) { free(w); free(m); return NULL; }
    memcpy(w->firmware, firmware, size);
    w->fw_size = size;
    w->pokitto = pokitto ? 1 : 0;
    w->image = malloc(size);
    if (w->image) { memcpy(w->image, firmware, size); w->image_size = size; }

    m->impl = w;
    if (pokitto) {
        w->pixels = calloc((size_t)LPC11U68_LCD_W * LPC11U68_LCD_H, sizeof *w->pixels);
        if (!w->pixels || lpc11u68_init(&w->u.pk, w->firmware, size)) {
            free(w->pixels); free(w->firmware); free(w->image); free(w); free(m); return NULL;
        }
        lpc11u68_screen(&w->u.pk, w->pixels);
        pk_bind(w);
        m->code_base = 0;
        m->plat = dp_platform_pokitto();
    } else {
        w->pixels = calloc((size_t)SAMD21_W * SAMD21_H, sizeof *w->pixels);
        if (!w->pixels || samd21_init(&w->u.meta, w->firmware, size, 0x4000u, w->pixels)) {
            free(w->pixels); free(w->firmware); free(w->image); free(w); free(m); return NULL;
        }
        Samd21 *s = &w->u.meta;
        s->m.cpu.read = meta_cpu_read;
        s->m.cpu.write = meta_cpu_write;
        s->m.cpu.event = m0_machine_tick;
        m->code_base = 0x4000u;
        m->plat = dp_platform_meta();
    }
    M0Machine *mm = mmachine(m);
    m->name = pokitto ? "pokitto" : "meta";
    m->isa = dp_isa_m0plus();
    m->linear = 1;
    m->work_ram_base = mm->ram_base;
    m->work_ram_len = mm->ram_size;
    m->rom_index = m0_rom_index;
    m->vector_seeds = m0_vector_seeds;
    m->fetch = m0_fetch;
    m->fetch_n = m0_fetch_n;
    m->run = m0_run;
    m->pc = m0_pc;
    m->set_pc = m0_set_pc;
    m->invert_condition = m0_invert;
    m->state_bytes = m0_state_bytes;
    m->save = m0_save;
    m->load = m0_load;
    m->state_hash = m0_state_hash;
    m->ctx_reg_hash = m0_ctx_hash;
    m->frame = m0_frame;
    m->observe = m0_observe;
    m->ram_index = m0_ram_index;
    m->ram_addr = m0_ram_addr;
    m->ram_view = m0_ram_view;
    m->ram_view_len = mm->ram_size;
    m->ram_size = mm->ram_size;
    m->get_regs = m0_get_regs;
    m->poke = m0_poke;
    m->cut_pc = m0_cut_pc;
    m->cut_sp = m0_cut_sp;
    m->set_input = m0_set_input;
    m->domains = m0_domains;
    m->render = m0_render;
    m->clone = m0_clone;
    m->close = m0_close;
    return m;
}
