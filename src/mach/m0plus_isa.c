// m0plus_isa.c: the ARMv6-M Thumb ISA as a DpIsa for Cortex-M0+ firmware
// exploration.  Lengths and control flow cover the Thumb-1 encodings the
// m0boy runtime executes; the execution oracle remains m0_cpu_step.
#include "../core/dpmachine.h"
#include <string.h>

static uint16_t hw(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }

static int m0_flow(const uint8_t *b, uint32_t pc, DpFlowInfo *o) {
    memset(o, 0, sizeof *o);
    o->kind = DP_FLOW_SEQ; o->fall = 1; o->target = -1; o->cond = -1;
    o->pair = DP_REG_PAIR_NONE;
    const uint16_t op = hw(b);
    if ((op & 0xf800u) == 0xf000u && (hw(b + 2) & 0xd000u) == 0xd000u) {
        const uint16_t second = hw(b + 2);
        const uint32_t s = (op >> 10) & 1u;
        const uint32_t i1 = !(((second >> 13) & 1u) ^ s);
        const uint32_t i2 = !(((second >> 11) & 1u) ^ s);
        const uint32_t imm = (s << 24) | (i1 << 23) | (i2 << 22) |
                             ((op & 0x3ffu) << 12) | ((second & 0x7ffu) << 1);
        const uint32_t target = pc + 4u + (uint32_t)((int32_t)(imm << 7) >> 7);
        o->length = 4;
        if ((second & 0x1000u) == 0) { /* BLX immediate: still a call */
            o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1; o->target = (int32_t)target;
        } else {
            o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1; o->target = (int32_t)target;
        }
        return 4;
    }
    o->length = 2;
    if ((op & 0xf800u) == 0xe000u) {
        const int32_t off = (int32_t)((int16_t)((op & 0x7ffu) << 5)) >> 4;
        o->kind = DP_FLOW_JUMP; o->fall = 0; o->target = (int32_t)(pc + 4 + off);
        return 2;
    }
    if ((op & 0xf000u) == 0xd000u) {
        const unsigned cond = (op >> 8) & 15u;
        if (cond < 14u) {
            const int32_t off = (int32_t)(int8_t)(op & 0xffu) * 2;
            o->kind = DP_FLOW_COND; o->fall = 1; o->cond = (int8_t)cond;
            o->target = (int32_t)(pc + 4 + off);
            return 2;
        }
        return 2;
    }
    if ((op & 0xff87u) == 0x4687u) { /* BX/BLX rm */
        const unsigned rm = ((op >> 3) & 7u) | ((op >> 3) & 8u);
        const int link = (op & 0x0080u) != 0;
        if (!link && rm == 14) { o->kind = DP_FLOW_RET; o->fall = 0; o->pair = DP_ARMR_LR; }
        else if (link) { o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1; o->pair = (uint8_t)rm; }
        else { o->kind = DP_FLOW_INDIRECT; o->fall = 0; o->pair = (uint8_t)rm; }
        return 2;
    }
    if ((op & 0xfe00u) == 0xbc00u && (op & 0x0100u)) { /* POP {..., pc} */
        o->kind = DP_FLOW_RET; o->fall = 0;
        return 2;
    }
    if ((op & 0xfc00u) == 0x4400u) { /* high-register MOV/ADD/CMP */
        const unsigned dst = ((op >> 7) & 1u) << 3 | (op & 7u);
        const unsigned src = ((op >> 3) & 1u) << 3 | ((op >> 3) & 7u);
        const unsigned sub = (op >> 8) & 3u;
        (void)src;
        if (dst == 15 && (sub == 2 || sub == 0)) {
            if (sub == 2) { o->kind = DP_FLOW_INDIRECT; o->fall = 0; }
        }
        return 2;
    }
    if ((op & 0xff00u) == 0xbe00u) { /* BKPT */
        o->kind = DP_FLOW_ILLEGAL; o->fall = 0; return 2;
    }
    return 2;
}

static int m0_length(uint8_t op) { return (op & 0xf8u) == 0xf0u ? 4 : 2; }
static int m0_illegal(uint8_t op) { return op == 0xbe; }
static int m0_cond_of(uint8_t op) { (void)op; return -1; }
static uint8_t m0_cond_flag(int cond) { (void)cond; return 0; }
static int m0_disasm(const uint8_t *rom, uint32_t rom_size, uint16_t addr, char *out, size_t outsz) {
    if (addr + 2 > rom_size) return 0;
    const uint16_t op = hw(rom + addr);
    const int len = (op & 0xf800u) == 0xf000u && addr + 4 <= rom_size ? 4 : 2;
    snprintf(out, outsz, "dw $%04x", op);
    return len;
}
static const DpIsa isa = {
    .name = "m0plus", .ptr_width = 4, .big_endian = 0,
    .length = m0_length, .flow = m0_flow, .cond_of = m0_cond_of,
    .cond_flag = m0_cond_flag, .illegal = m0_illegal, .disasm = m0_disasm,
    .sp_slot = 13, .sp_width = 4, .sp_addr_mask = 0xffffffffu,
};
const DpIsa *dp_isa_m0plus(void) { return &isa; }
