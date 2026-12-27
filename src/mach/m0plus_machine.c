// m0plus_machine.c: Cortex-M0+ machines for deepeel.  The META board uses
// m0boy's SAMD21 runtime; the Pokitto board models the LPC11U68 registers
// and memory map needed by its firmwares.  Both expose CPU data reads and
// writes through DpObservers and index flash by file offset.
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../core/dpmachine.h"
#include "../explore/core.h"

#include "m0_cpu.h"
#include "m0_machine.h"
#include "samd21.h"

enum { M0_FLASH = 0x40000, M0_SRAM = 0xA000 };

typedef struct {
    uint32_t syscon[256];
    uint32_t iocon[88];
    uint32_t ct[2][14];
    uint32_t usart[19];
    uint32_t adc[22];
    uint32_t rtc[4];
    uint32_t spi[2][10];
    uint32_t sct[2][64];
    uint32_t pdir[3], pmask[3], pout[3];
    uint32_t isel, ienr, ienf, rise, fall, ist;
    uint32_t systick_csr, systick_rvr, systick_cvr;
    uint32_t vtor, aircr;
    uint32_t rom[16];
    uint8_t sram1[0x800];
    uint8_t usbsram[0x800];
    uint8_t eeprom[0x1000];
    uint8_t eeprom_dirty;
    uint32_t tick;
    uint8_t buttons;
} PkBoard;

typedef struct {
    M0Machine m;
    PkBoard b;
} PkMachine;

typedef struct {
    union { Samd21 meta; PkMachine pk; } u;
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
_Static_assert(offsetof(PkMachine, m) == 0, "PkMachine.m must be first");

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

static uint32_t pk_get32(M0Wrap *w, uint32_t a);
static void pk_put32(M0Wrap *w, uint32_t a, uint32_t v, uint32_t mask);

static uint32_t pk_pin_index(uint32_t a) {
    uint32_t off = a - 0xa0000000u;
    if (off < 0x1000u) return off & 0x3f;
    if (off < 0x2000u) return ((off - 0x1000u) >> 2) & 0x3f;
    return 0;
}

static int pk_pin_level(const M0Wrap *w, unsigned port, unsigned pin) {
    const PkBoard *b = &w->u.pk.b;
    const uint32_t mask = 1u << (pin & 31);
    const unsigned p = port < 3 ? port : 0;
    if (b->pdir[p] & mask) return (b->pout[p] & mask) != 0;
    /* active-low Pokitto buttons on GPIO (P1_9 A, P1_4 B, P1_10 menu,
       P1_13 up, P1_3 down, P1_25 left, P1_7 right, P0_1 D/light) */
    const uint32_t btn = b->buttons;
    int pressed = 0;
    if (port == 1) {
        if (pin == 9) pressed = (btn & 16u) != 0;
        else if (pin == 4) pressed = (btn & 32u) != 0;
        else if (pin == 10) pressed = (btn & 64u) != 0;
        else if (pin == 13) pressed = (btn & 8u) != 0;
        else if (pin == 3) pressed = (btn & 1u) != 0;
        else if (pin == 25) pressed = (btn & 2u) != 0;
        else if (pin == 7) pressed = (btn & 4u) != 0;
    } else if (port == 0 && pin == 1) {
        pressed = (btn & 128u) != 0;
    }
    return !pressed;
}

static uint32_t pk_gpio_pin(const M0Wrap *w, unsigned port, unsigned pin) {
    return (uint32_t)(pk_pin_level(w, port, pin) & 1);
}

static uint32_t pk_gpio_read(M0Wrap *w, uint32_t a, unsigned width) {
    const uint32_t off = a - 0xa0000000u;
    if (off < 0x1000u) {
        uint32_t v = 0;
        for (unsigned i = 0; i < width; ++i) {
            uint32_t idx = pk_pin_index(a + i);
            v |= pk_gpio_pin(w, idx >> 5, idx & 31) << (8 * i);
        }
        return v;
    }
    if (off < 0x2000u) {
        const uint32_t idx = (off - 0x1000u) >> 2;
        const uint32_t word = pk_gpio_pin(w, idx >> 5, idx & 31) ? 0xffffffffu : 0u;
        return (word >> (8 * (a & 3u))) &
               (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u);
    }
    if (off >= 0x2000u && off < 0x3000u) {
        const PkBoard *b = &w->u.pk.b;
        uint32_t idx = (off - 0x2000u) >> 2;
        uint32_t v = 0;
        if (idx < 3) v = b->pdir[idx];
        else if (idx >= 32 && idx < 35) v = b->pmask[idx - 32];
        else if (idx >= 64 && idx < 67) {
            for (unsigned i = 0; i < 32; ++i) v |= pk_gpio_pin(w, idx - 64, i) << i;
        } else if (idx >= 96 && idx < 99) {
            v = (b->pout[idx - 96] & b->pmask[idx - 96]) |
                (~b->pmask[idx - 96] & 0xffffffffu);
        }
        return (v >> (8 * (a & 3))) & (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u);
    }
    if (off >= 0x4000u && off < 0x5000u) {
        const PkBoard *b = &w->u.pk.b;
        uint32_t idx = (off - 0x4000u) >> 2;
        switch (idx) {
        case 0: return b->isel;
        case 1: case 2: case 3: return b->ienr;
        case 4: case 5: case 6: return b->ienf;
        case 7: return b->rise;
        case 8: return b->fall;
        case 9: return b->ist;
        default: return 0;
        }
    }
    return 0;
}

static void pk_gpio_write(M0Wrap *w, uint32_t a, uint32_t v, unsigned width) {
    PkBoard *b = &w->u.pk.b;
    const uint32_t off = a - 0xa0000000u;
    if (off < 0x1000u) {
        for (unsigned i = 0; i < width; ++i) {
            const uint32_t idx = pk_pin_index(a + i), port = idx >> 5, pin = idx & 31;
            const unsigned pp = port < 3 ? port : 0;
            if ((v >> (8 * i)) & 1u) b->pout[pp] |= 1u << pin;
            else b->pout[pp] &= ~(1u << pin);
        }
        return;
    }
    if (off < 0x2000u) {
        const uint32_t idx = (off - 0x1000u) >> 2;
        const uint32_t p = idx >> 5, bit = 1u << (idx & 31u);
        if (v) b->pout[p & 3u] |= bit;
        else b->pout[p & 3u] &= ~bit;
        return;
    }
    if (off >= 0x2000u && off < 0x3000u) {
        uint32_t idx = (off - 0x2000u) >> 2;
        uint32_t shift = (a & 3u) * 8u;
        uint32_t mask = (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u) << shift;
        uint32_t val = v << shift;
        if (idx < 3) { b->pdir[idx] = (b->pdir[idx] & ~mask) | (val & mask); return; }
        if (idx >= 32 && idx < 35) { b->pmask[idx - 32] = (b->pmask[idx - 32] & ~mask) | (val & mask); return; }
        if (idx >= 64 && idx < 67) {
            b->pout[idx - 64] = (b->pout[idx - 64] & ~mask) | (val & mask);
            return;
        }
        if (idx >= 96 && idx < 99) {
            uint32_t k = idx - 96;
            b->pout[k] = (b->pout[k] & b->pmask[k]) | (val & ~b->pmask[k]);
            return;
        }
        if (idx >= 128 && idx < 131) { b->pout[idx - 128] |= val & mask; return; }
        if (idx >= 160 && idx < 163) { b->pout[idx - 160] &= ~(val & mask); return; }
        if (idx >= 192 && idx < 195) { b->pout[idx - 192] ^= val & mask; return; }
        return;
    }
    if (off >= 0x4000u && off < 0x5000u) {
        uint32_t idx = (off - 0x4000u) >> 2;
        switch (idx) {
        case 0: b->isel = v; break;
        case 1: b->ienr = v; break;
        case 2: b->ienr |= v; break;
        case 3: b->ienr &= ~v; break;
        case 4: b->ienf = v; break;
        case 5: b->ienf |= v; break;
        case 6: b->ienf &= ~v; break;
        case 7: b->rise = v; break;
        case 8: b->fall = v; break;
        case 9: b->ist &= ~v; b->rise &= ~v; b->fall &= ~v; break;
        default: break;
        }
    }
}

static uint32_t pk_periph_read(void *context, uint32_t addr, unsigned width) {
    M0Wrap *w = context;
    PkBoard *b = &w->u.pk.b;
    if (addr >= 0x20000000u && addr < 0x30000000u) {
        uint8_t *p = ((addr >> 14) & 1) ? b->usbsram : b->sram1;
        uint32_t base = ((addr >> 14) & 1) ? 0x20004000u : 0x20000000u;
        uint32_t off = addr - base, v = 0;
        for (unsigned i = 0; i < width; ++i)
            if (off + i < 0x800u) v |= (uint32_t)p[off + i] << (8 * i);
        return v;
    }
    if (addr >= 0x30000000u && addr < 0x40000000u) {
        uint32_t idx = (addr - 0x30000000u) >> 2;
        uint32_t v = idx < 16 ? b->rom[idx] : 0;
        return (v >> (8 * (addr & 3))) & (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u);
    }
    if (addr >= 0xa0000000u && addr < 0xb0000000u) return pk_gpio_read(w, addr, width);
    if (addr >= 0x50000000u && addr < 0x60000000u) {
        uint32_t sel = (addr >> 13) & 0xf;
        uint32_t base = sel == 6 ? 0x5000c000u : 0x5000e000u;
        if (sel == 6 || sel == 7) {
            uint32_t idx = (addr - base) >> 2;
            uint32_t v = idx < 64 ? b->sct[sel == 7][idx] : 0;
            return (v >> (8 * (addr & 3))) & (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u);
        }
        return 0;
    }
    if (addr >= 0x40000000u && addr < 0x50000000u) {
        const uint32_t al = addr & ~3u;
        return (pk_get32(w, al) >> (8 * (addr & 3))) &
               (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u);
    }
    return 0;
}

static void pk_periph_write(void *context, uint32_t addr, uint32_t v, unsigned width) {
    M0Wrap *w = context;
    PkBoard *b = &w->u.pk.b;
    if (addr >= 0x20000000u && addr < 0x30000000u) {
        uint8_t *p = ((addr >> 14) & 1) ? b->usbsram : b->sram1;
        uint32_t base = ((addr >> 14) & 1) ? 0x20004000u : 0x20000000u;
        uint32_t off = addr - base;
        for (unsigned i = 0; i < width; ++i)
            if (off + i < 0x800u) p[off + i] = (uint8_t)(v >> (8 * i));
        return;
    }
    if (addr < 0x40000000u) {
        if (addr >= 0x30000000u) {
            uint32_t idx = (addr - 0x30000000u) >> 2;
            if (idx < 16) b->rom[idx] = v;
        }
        return;
    }
    if (addr >= 0xa0000000u && addr < 0xb0000000u) { pk_gpio_write(w, addr, v, width); return; }
    if (addr >= 0x50000000u && addr < 0x60000000u) {
        uint32_t sel = (addr >> 13) & 0xf;
        if (sel == 6 || sel == 7) {
            uint32_t base = sel == 6 ? 0x5000c000u : 0x5000e000u;
            uint32_t idx = (addr - base) >> 2;
            if (idx < 64) {
                uint32_t sh = (addr & 3u) * 8u;
                uint32_t mask = (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u) << sh;
                b->sct[sel == 7][idx] = (b->sct[sel == 7][idx] & ~mask) | ((v << sh) & mask);
            }
        }
        return;
    }
    if (addr < 0x40000000u || addr >= 0x50000000u) return;
    const uint32_t al = addr & ~3u;
    const uint32_t sh = (addr & 3u) * 8u;
    const uint32_t mask = (width == 4 ? 0xffffffffu : (1u << (8 * width)) - 1u) << sh;
    pk_put32(w, al, v << sh, mask);
}

static uint32_t pk_get32(M0Wrap *w, uint32_t a) {
    PkBoard *b = &w->u.pk.b;
    if (a >= 0x40008000u && a < 0x40008000u + 19 * 4) return b->usart[(a - 0x40008000u) >> 2];
    if (a >= 0x40014000u && a < 0x40014000u + 14 * 4) return b->ct[0][(a - 0x40014000u) >> 2];
    if (a >= 0x40018000u && a < 0x40018000u + 14 * 4) return b->ct[1][(a - 0x40018000u) >> 2];
    if (a >= 0x4001c000u && a < 0x4001c000u + 22 * 4) {
        const uint32_t idx = (a - 0x4001c000u) >> 2;
        if (idx == 16) return 0x800u;
        if (idx == 17) return 0x800u;
        return b->adc[idx];
    }
    if (a >= 0x40024000u && a < 0x40024000u + 16) return b->rtc[(a - 0x40024000u) >> 2];
    if ((a >= 0x40040000u && a < 0x40040000u + 10 * 4)) return b->spi[0][(a - 0x40040000u) >> 2];
    if ((a >= 0x40058000u && a < 0x40058000u + 10 * 4)) return b->spi[1][(a - 0x40058000u) >> 2];
    if (a >= 0x40044000u && a < 0x40044000u + 88 * 4) return b->iocon[(a - 0x40044000u) >> 2];
    if (a >= 0x40048000u && a < 0x40048000u + 256 * 4) return b->syscon[(a - 0x40048000u) >> 2];
    return 0;
}

static void pk_put32(M0Wrap *w, uint32_t a, uint32_t v, uint32_t mask) {
    PkBoard *b = &w->u.pk.b;
    uint32_t *slot = NULL;
    if (a >= 0x40008000u && a < 0x40008000u + 19 * 4)
        slot = &b->usart[(a - 0x40008000u) >> 2];
    else if (a >= 0x40014000u && a < 0x40014000u + 14 * 4)
        slot = &b->ct[0][(a - 0x40014000u) >> 2];
    else if (a >= 0x40018000u && a < 0x40018000u + 14 * 4)
        slot = &b->ct[1][(a - 0x40018000u) >> 2];
    else if (a >= 0x4001c000u && a < 0x4001c000u + 22 * 4) {
        uint32_t idx = (a - 0x4001c000u) >> 2;
        if (idx == 0) { b->adc[0] = 0; return; }
        slot = &b->adc[idx];
    } else if (a >= 0x40024000u && a < 0x40024000u + 16)
        slot = &b->rtc[(a - 0x40024000u) >> 2];
    else if (a >= 0x40040000u && a < 0x40040000u + 10 * 4)
        slot = &b->spi[0][(a - 0x40040000u) >> 2];
    else if (a >= 0x40058000u && a < 0x40058000u + 10 * 4)
        slot = &b->spi[1][(a - 0x40058000u) >> 2];
    else if (a >= 0x40044000u && a < 0x40044000u + 88 * 4)
        slot = &b->iocon[(a - 0x40044000u) >> 2];
    else if (a >= 0x40048000u && a < 0x40048000u + 256 * 4)
        slot = &b->syscon[(a - 0x40048000u) >> 2];
    if (slot) *slot = (*slot & ~mask) | (v & mask);
    /* CT32B control / reload side effects are kept intentionally small: the
       registers are modelled and the timer count advances in pk_tick. */
}

static void pk_tick(void *context, uint32_t delta) {
    M0Wrap *w = context;
    PkMachine *pm = &w->u.pk;
    PkBoard *b = &pm->b;
    b->tick += delta;
    for (unsigned t = 0; t < 2; ++t) {
        if (!(b->ct[t][1] & 1u)) continue;
        uint32_t tc = b->ct[t][2] + delta;
        const uint32_t mr0 = b->ct[t][6];
        if (mr0 && tc >= mr0) {
            tc %= mr0 + 1u;
            b->ct[t][0] |= 1u;
            if (b->ct[t][5] & 1u) {
                const unsigned irq = 16u + t;
                if (irq < 32) pm->m.nvic_pending |= 1u << irq;
            }
        }
        b->ct[t][2] = tc;
    }
}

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

static uint32_t pk_raw_read(M0Wrap *w, uint32_t addr, unsigned width) {
    M0Machine *m = &w->u.pk.m;
    if (addr + width <= m->flash_size) {
        uint32_t v = 0;
        for (unsigned i = 0; i < width; ++i) v |= (uint32_t)m->flash[addr + i] << (8 * i);
        return v;
    }
    if (addr >= m->ram_base && (uint64_t)addr - m->ram_base + width <= sizeof m->ram) {
        uint32_t v = 0;
        for (unsigned i = 0; i < width; ++i) v |= (uint32_t)m->ram[addr - m->ram_base + i] << (8 * i);
        return v;
    }
    if (addr >= 0x20000000u && addr < 0x20006000u) {
        const PkBoard *b = &w->u.pk.b;
        const uint8_t *p = ((addr >> 14) & 1) ? b->usbsram : b->sram1;
        const uint32_t base = ((addr >> 14) & 1) ? 0x20004000u : 0x20000000u;
        const uint32_t off = addr - base;
        uint32_t v = 0;
        for (unsigned i = 0; i < width && off + i < 0x800u; ++i) v |= (uint32_t)p[off + i] << (8 * i);
        return v;
    }
    return 0;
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
    return (uint32_t)(w->pokitto ? sizeof(PkMachine) : sizeof(Samd21));
}

static void m0_save(DpMachine *m, uint8_t *buf) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) {
        PkMachine tmp = w->u.pk;
        tmp.m.flash = NULL;
        tmp.m.peripheral = NULL;
        tmp.m.peripheral_read = NULL;
        tmp.m.peripheral_write = NULL;
        tmp.m.peripheral_tick = NULL;
        tmp.m.cpu.board = NULL;
        tmp.m.cpu.read = NULL;
        tmp.m.cpu.write = NULL;
        tmp.m.cpu.event = NULL;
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
        tmp.sd_read = NULL;
        tmp.sd_write = NULL;
        memcpy(buf, &tmp, sizeof tmp);
    }
}

static void m0_load(DpMachine *m, const uint8_t *buf) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto) {
        M0Machine keep = w->u.pk.m;
        M0PeripheralRead pr = keep.peripheral_read;
        M0PeripheralWrite pw = keep.peripheral_write;
        M0PeripheralTick pt = keep.peripheral_tick;
        memcpy(&w->u.pk, buf, sizeof w->u.pk);
        M0Machine *mm = &w->u.pk.m;
        mm->flash = w->firmware;
        mm->flash_size = w->fw_size;
        mm->peripheral = w;
        mm->peripheral_read = pr;
        mm->peripheral_write = pw;
        mm->peripheral_tick = pt;
        mm->cpu.board = mm;
        mm->cpu.read = pk_cpu_read;
        mm->cpu.write = pk_cpu_write;
        mm->cpu.event = m0_machine_tick;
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
        s->sd_read = keep.sd_read;
        s->sd_write = keep.sd_write;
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
    return mmachine(m)->cpu.cycles / 800000u;
}

static void m0_observe(DpMachine *m, const DpObservers *o, void *user) {
    M0Wrap *w = m->impl;
    w->obs = o; w->user = user;
}

static int64_t m0_ram_index(DpMachine *m, uint32_t a) {
    const M0Machine *mm = mmachine(m);
    if (a < mm->ram_base) return -1;
    const uint64_t off = (uint64_t)a - mm->ram_base;
    return off < sizeof mm->ram ? (int64_t)off : -1;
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
        M0Machine *mm = &w->u.pk.m;
        if (a >= mm->ram_base && a - mm->ram_base < sizeof mm->ram) mm->ram[a - mm->ram_base] = v;
        else if (a >= 0x20000000u && a < 0x20002000u) w->u.pk.b.sram1[a - 0x20000000u] = v;
        else if (a >= 0x20004000u && a < 0x20006000u) w->u.pk.b.usbsram[a - 0x20004000u] = v;
    } else {
        M0Machine *mm = &w->u.meta.m;
        if (a >= mm->ram_base && a - mm->ram_base < sizeof mm->ram) mm->ram[a - mm->ram_base] = v;
    }
}

static int m0_cut_pc(DpMachine *m, uint32_t pc) {
    M0Wrap *w = wrap_of(m);
    const uint32_t base = w->pokitto ? 0u : 0x4000u;
    if (pc >= base && (uint64_t)pc - base < w->fw_size) return 0;
    M0Machine *mm = mmachine(m);
    if (pc >= mm->ram_base && (uint64_t)pc - mm->ram_base < sizeof mm->ram) return 0;
    if (w->pokitto && pc >= 0x20000000u && pc < 0x20006000u) return 0;
    return 1;
}
static int m0_cut_sp(DpMachine *m) {
    M0Machine *mm = mmachine(m);
    uint32_t sp = mm->cpu.r[13];
    if (sp >= mm->ram_base && (uint64_t)sp - mm->ram_base < sizeof mm->ram) return 0;
    if (wrap_of(m)->pokitto && sp >= 0x20000000u && sp < 0x20006000u) return 0;
    return 1;
}

static void m0_set_input(DpMachine *m, uint32_t mask) {
    M0Wrap *w = wrap_of(m);
    uint8_t pressed = (uint8_t)(((mask & DP_IN_DOWN) ? 1 : 0) | ((mask & DP_IN_LEFT) ? 2 : 0) |
                                ((mask & DP_IN_RIGHT) ? 4 : 0) | ((mask & DP_IN_UP) ? 8 : 0) |
                                ((mask & DP_IN_B1) ? 16 : 0) | ((mask & DP_IN_B2) ? 32 : 0) |
                                ((mask & DP_IN_START) ? 64 : 0) | ((mask & DP_IN_SELECT) ? 128 : 0));
    if (w->pokitto) w->u.pk.b.buttons = pressed;
    else samd21_buttons(&w->u.meta, pressed);
}

static unsigned m0_domains(DpMachine *m, DpDomain *out, unsigned max) {
    M0Wrap *w = wrap_of(m);
    M0Machine *mm = mmachine(m);
    const DpDomain all[] = {
        {"wram", mm->ram, sizeof mm->ram},
        {"cpu_regs", (const uint8_t *)mm->cpu.r, sizeof mm->cpu.r},
    };
    unsigned n = 0;
    for (; n < sizeof all / sizeof *all && n < max; ++n) out[n] = all[n];
    (void)w;
    return n;
}

static int m0_render(DpMachine *m, uint32_t *argb, unsigned cap, int *rw, int *rh) {
    M0Wrap *w = wrap_of(m);
    if (w->pokitto || !w->pixels || cap < SAMD21_W * SAMD21_H) return 0;
    for (unsigned i = 0; i < SAMD21_W * SAMD21_H; ++i) {
        const uint16_t c = w->pixels[i];
        const uint32_t r = ((c >> 11) & 31u) << 3, g = ((c >> 5) & 63u) << 2, b = (c & 31u) << 3;
        argb[i] = 0xff000000u | r << 16 | g << 8 | b;
    }
    *rw = SAMD21_W; *rh = SAMD21_H;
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
        PkMachine *pm = &w->u.pk;
        memset(pm, 0, sizeof *pm);
        m0_machine_init(&pm->m, w->firmware, size, 0u, 0x10000000u);
        pm->m.peripheral = w;
        pm->m.peripheral_read = pk_periph_read;
        pm->m.peripheral_write = pk_periph_write;
        pm->m.peripheral_tick = pk_tick;
        pm->m.cpu.read = pk_cpu_read;
        pm->m.cpu.write = pk_cpu_write;
        pm->m.cpu.event = m0_machine_tick;
        pm->b.buttons = 0;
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
    m->work_ram_len = sizeof mm->ram;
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
    m->ram_view_len = sizeof mm->ram;
    m->ram_size = sizeof mm->ram;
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
