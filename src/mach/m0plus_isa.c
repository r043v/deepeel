// m0plus_isa.c: ARMv6-M Thumb static decoding for the Cortex-M0+ machines.
#include "../core/dpmachine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int m0_length(uint8_t op) {
    (void)op;
    return 2;
}

static uint32_t m0_sext(uint32_t v, unsigned bits) {
    const uint32_t sign = 1u << (bits - 1);
    v &= (1u << bits) - 1u;
    return (v ^ sign) - sign;
}

static int m0_flow(const uint8_t *b, uint32_t pc, DpFlowInfo *f) {
    memset(f, 0, sizeof *f);
    f->kind = DP_FLOW_SEQ;
    f->fall = 1;
    f->target = -1;
    f->cond = -1;
    f->pair = DP_REG_PAIR_NONE;
    const uint16_t op = (uint16_t)(b[0] | b[1] << 8);
    const int wide = (op & 0xf800u) >= 0xe800u;
    f->length = (uint8_t)(wide ? 4 : 2);
    if (!wide) {
        if ((op & 0xf000u) == 0xd000u && ((op >> 8) & 15u) < 14u) {
            f->kind = DP_FLOW_COND;
            f->cond = (int8_t)((op >> 8) & 15u);
            f->target = (int32_t)(pc + 4u + (uint32_t)(int32_t)(int8_t)(op & 255u) * 2u);
            return 2;
        }
        if ((op & 0xf800u) == 0xe000u) {
            f->kind = DP_FLOW_JUMP;
            f->fall = 0;
            f->target = (int32_t)(pc + 4u + m0_sext((op & 0x7ffu) << 1, 12));
            return 2;
        }
        if ((op & 0xfc00u) == 0x4400u) {
            const unsigned kind = (op >> 8) & 3u;
            const unsigned dst = (op & 7u) | (((op >> 4) & 8u));
            if (kind == 3) { /* BX / BLX */
                const unsigned rm = (op >> 3) & 15u;
                f->pair = (uint8_t)rm;
                if (op & 0x80u) {
                    f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
                } else if (rm == 14) {
                    f->kind = DP_FLOW_RET; f->fall = 0; f->pair = DP_ARMR_LR;
                } else {
                    f->kind = DP_FLOW_INDIRECT; f->fall = 0;
                }
                return 2;
            }
            if (dst == 15 && (kind == 0 || kind == 2)) {
                f->kind = DP_FLOW_INDIRECT; f->fall = 0;
                return 2;
            }
        }
        if ((op & 0xfe00u) == 0xbc00u && (op & 0x100u)) { /* POP {..., pc} */
            f->kind = DP_FLOW_RET;
            f->fall = 0;
            return 2;
        }
        if ((op & 0xff00u) == 0xdf00u) { /* SVC */
            f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1; f->rst = 1;
            return 2;
        }
        if ((op & 0xff00u) == 0xbe00u) { /* BKPT */
            f->kind = DP_FLOW_ILLEGAL; f->fall = 0;
            return 2;
        }
        return 2;
    }
    if ((op & 0xf800u) == 0xf000u) {
        const uint16_t op2 = (uint16_t)(b[2] | b[3] << 8);
        if ((op2 & 0xd000u) == 0xd000u) { /* BL */
            const uint32_t s = (op >> 10) & 1u;
            const uint32_t i1 = !(((op2 >> 13) & 1u) ^ s);
            const uint32_t i2 = !(((op2 >> 11) & 1u) ^ s);
            const uint32_t imm = (s << 24) | (i1 << 23) | (i2 << 22) |
                                 ((op & 0x3ffu) << 12) | ((op2 & 0x7ffu) << 1);
            f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
            f->target = (int32_t)(pc + 4u + m0_sext(imm, 25));
            return 4;
        }
    }
    return 4;
}

static int m0_cond_of(uint8_t op) {
    if ((op & 0xf0) == 0xd0) return op & 15;
    return -1;
}

static uint8_t m0_cond_flag(int cond) {
    (void)cond;
    return 0;
}

static int m0_disasm(const uint8_t *rom, uint32_t rom_size, uint16_t addr, char *out, size_t outsz) {
    if (addr + 2u > rom_size) return 0;
    const uint16_t op = (uint16_t)(rom[addr] | rom[addr + 1] << 8);
    if ((op & 0xf800u) >= 0xe800u) {
        if (addr + 4u > rom_size) return 0;
        snprintf(out, outsz, ".hword 0x%04x 0x%04x", op, (unsigned)(rom[addr + 2] | rom[addr + 3] << 8));
        return 4;
    }
    snprintf(out, outsz, ".hword 0x%04x", op);
    return 2;
}

// Static analysis of a Cortex-M0+ image: odd function pointers aimed at a
// prologue (`push {..., lr}`) and switch tables (a run of at least three even
// code addresses close to a `mov pc, rm` site), as m0recomp used to discover
// before static analysis moved to deepeel.  The targets are returned as
// untrusted roots: the explorer walks them as provisional, speculative code
// and never counts them as executed.
static uint16_t m0_rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t m0_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static int m0_add_root(uint32_t *out, size_t *c, size_t max, uint32_t v) {
    for (size_t i = 0; i < *c; i++) if (out[i] == v) return 0;
    if (*c >= max) return 0;
    out[(*c)++] = v;
    return 1;
}
static size_t m0_static_roots(const uint8_t *rom, size_t n, uint32_t base, uint32_t *out, size_t max) {
    size_t c = 0;
    if (!rom || n < 4 || !max) return 0;
    // Odd function pointers: (pointer & 1) with target halfword `push {..., lr}` (0xb5xx).
    for (size_t k = 0; k + 4 <= n; k += 4) {
        const uint32_t v = m0_rd32(rom + k);
        if (!(v & 1u)) continue;
        const uint32_t t = v & ~1u;
        if (t < base || (uint64_t)t - base + 2 > n) continue;
        if ((m0_rd16(rom + (t - base)) & 0xff00u) != 0xb500u) continue;
        if (!m0_add_root(out, &c, max, t)) { if (c >= max) break; }
    }
    // Switch tables: collect `mov pc, rm` sites, then runs of >=3 aligned even
    // words whose targets stay within 4 KiB of one of those sites.
    uint32_t *sites = malloc((n / 2 + 1) * sizeof *sites);
    if (sites) {
        size_t ns = 0;
        for (size_t k = 0; k + 2 <= n; k += 2) {
            const uint16_t h = m0_rd16(rom + k);
            if ((h & 0xff87u) == 0x4687u) sites[ns++] = base + (uint32_t)k;
        }
        if (ns) {
            uint32_t run[3] = {0, 0, 0};
            unsigned rn = 0;
            for (size_t k = 0; k + 4 <= n; k += 4) {
                const uint32_t v = m0_rd32(rom + k);
                int near = 0;
                if (!(v & 1u) && v >= base && (uint64_t)v - base + 2 <= n) {
                    for (size_t j = 0; j < ns && !near; j++) {
                        if ((uint32_t)(v - sites[j] + 4096u) < 8192u) near = 1;
                    }
                }
                if (!near) { rn = 0; continue; }
                if (rn < 3) {
                    run[rn++] = v;
                    if (rn == 3)
                        for (unsigned q = 0; q < 3; q++) m0_add_root(out, &c, max, run[q]);
                } else {
                    run[0] = run[1]; run[1] = run[2]; run[2] = v;
                    m0_add_root(out, &c, max, v);
                }
            }
        }
        free(sites);
    }
    return c;
}

static const DpIsa isa = {
    .name = "armv6m",
    .ptr_width = 4,
    .big_endian = 0,
    .length = m0_length,
    .flow = m0_flow,
    .cond_of = m0_cond_of,
    .cond_flag = m0_cond_flag,
    .disasm = m0_disasm,
    .sp_slot = 13, .sp_width = 4, .sp_addr_mask = 0xffffffffu,
    .static_roots = m0_static_roots,
};

const DpIsa *dp_isa_m0plus(void) { return &isa; }
