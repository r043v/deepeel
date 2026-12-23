// arm_isa.c: the ARMv4T (ARM920T) instruction set as a DpIsa.  A code address
// carries the instruction set in DP_ARM_THUMB: ARM and Thumb are one ISA with a
// mode bit, so every path, root and static walk decodes the way the core would.
// ARMv4T interworks through BX only; BL is two halfwords in Thumb and the
// classic `mov lr, pc ; bx rN` pair is one call here (the machine runs both).
#include "../core/dpmachine.h"
#include <../../common/runtime/armv4t_thumb.h>
#include <../../common/runtime/armv4t_alu.h>
#include <string.h>

#define TAG DP_ARM_THUMB
#define COND_AL 14

static uint32_t rd32(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static uint16_t rd16(const uint8_t *b) { return (uint16_t)(b[0] | b[1] << 8); }
static uint32_t ror32(uint32_t v, unsigned n) { n &= 31u; return n ? v >> n | v << (32u - n) : v; }

// -- flow ---------------------------------------------------------------------
static void set_flow(DpFlowInfo *f, unsigned kind, int cond) {
    f->kind = (uint8_t)kind;
    f->cond = (int8_t)cond;
    if (kind == DP_FLOW_COND) f->fall = 1;
    if (kind == DP_FLOW_CALL) { f->call = 1; f->fall = 1; }
}
// a computed transfer: conditional ones fork on their flags (COND without a target)
static void set_computed(DpFlowInfo *f, unsigned kind, int cond) {
    set_flow(f, cond >= 0 ? DP_FLOW_COND : kind, cond);
}

static int arm_plain_mov(Armv4tArm t) {
    return t.op == A4_MOV && !t.flags && t.rm != A4_NONE && t.rs == A4_NONE &&
           t.shift == A4_LSL && !t.amount;
}

// Only the static walk combines the LR setup and transfer.
static int arm_call_pair(Armv4tArm t, const uint8_t *b, uint8_t *reg) {
    if (!arm_plain_mov(t) || t.rd != 14 || t.rm != 15) return 0;
    Armv4tArm next = armv4t_arm(rd32(b + 4));
    if (next.cond != t.cond) return 0;
    if (next.op == A4_LDR && next.rd == 15) {
        *reg = DP_REG_PAIR_NONE;
        return 1;
    }
    if (next.rm == 14 || !(next.op == A4_BX || (arm_plain_mov(next) && next.rd == 15))) return 0;
    *reg = next.rm == 15 ? DP_REG_PAIR_NONE : next.rm;
    return 1;
}

static void arm_flow(const uint8_t *b, uint32_t at, DpFlowInfo *f) {
    Armv4tArm t = armv4t_arm(rd32(b));
    int cond = t.cond == COND_AL ? -1 : t.cond;
    f->length = 4;
    if (arm_call_pair(t, b, &f->pair)) {
        f->length = 8;
        set_flow(f, DP_FLOW_CALL, cond);
        return;
    }
    switch (t.op) {
    case A4_INVALID: case A4_CDP: case A4_LDC: case A4_STC:
        set_flow(f, DP_FLOW_ILLEGAL, -1);
        return;
    case A4_B: case A4_BL:
        f->target = (int32_t)(at + 8u + t.imm);
        set_flow(f, t.op == A4_BL ? DP_FLOW_CALL : cond >= 0 ? DP_FLOW_COND : DP_FLOW_JUMP, cond);
        return;
    case A4_BX:
        if (t.rm == 15) {
            f->target = (int32_t)(at + 8u);
            set_computed(f, DP_FLOW_JUMP, cond);
            return;
        }
        break;
    case A4_LDM:
        if (t.list & 0x8000)
            set_computed(f, t.rn == 13 || t.rn == 11 ? DP_FLOW_RET : DP_FLOW_INDIRECT, cond);
        return;
    case A4_LDR: case A4_LDRB:
        if (t.rd != 15) return;
        break;
    default:
        if (t.op > A4_MVN || t.rd != 15) return;
        if (t.flags) {
            set_computed(f, DP_FLOW_RET, cond);
            return;
        }
    }
    if (t.op == A4_BX || arm_plain_mov(t)) {
        if (t.rm == 14) {
            set_computed(f, DP_FLOW_RET, cond);
            return;
        }
        f->pair = t.rm;
    }
    // Conditional switch tables have a fallthrough and multiple targets.
    if (cond >= 0 && t.rn == 15 && t.rm != A4_NONE && t.rs == A4_NONE &&
        t.shift == A4_LSL && t.amount == 2 &&
        (t.op == A4_ADD || (t.op == A4_LDR && t.pre && t.up && !t.writeback))) {
        set_flow(f, DP_FLOW_INDIRECT, cond);
        f->fall = 1;
        return;
    }
    set_computed(f, (t.op == A4_LDR || t.op == A4_LDRB) && t.rn == 13 ?
                 DP_FLOW_RET : DP_FLOW_INDIRECT, cond);
}

static void thumb_flow(const uint8_t *b, uint32_t at, DpFlowInfo *f) {
    Armv4tThumb t = armv4t_thumb(rd16(b));
    f->length = 2;
    switch (t.op) {
    case T4_INVALID:
        set_flow(f, DP_FLOW_ILLEGAL, -1);
        break;
    case T4_BRANCH:
        f->target = (int32_t)((at + 4u + (uint32_t)t.imm) | TAG);
        if (t.cond == COND_AL) set_flow(f, DP_FLOW_JUMP, -1);
        else set_flow(f, DP_FLOW_COND, t.cond);
        break;
    case T4_BL_HIGH: {
        Armv4tThumb next = armv4t_thumb(rd16(b + 2));
        if (next.op == T4_BL_LOW) {
            f->length = 4;
            f->target = (int32_t)((at + 4u + (uint32_t)(t.imm + next.imm)) | TAG);
            set_flow(f, DP_FLOW_CALL, -1);
        }
        break;
    }
    case T4_BL_LOW:
        set_flow(f, DP_FLOW_CALL, -1);
        break;
    case T4_MOV_HI:
        if (t.rd == 14 && t.rm == 15) {
            Armv4tThumb next = armv4t_thumb(rd16(b + 2));
            if (next.rm < 14 && (next.op == T4_BX || (next.op == T4_MOV_HI && next.rd == 15))) {
                f->length = 4;
                f->pair = next.rm;
                set_flow(f, DP_FLOW_CALL, -1);
            }
        }
        if (t.rd != 15) break;
        // fall through
    case T4_BX:
        if (t.rm == 14) set_flow(f, DP_FLOW_RET, -1);
        else if (t.op == T4_BX && t.rm == 15) {
            f->target = (int32_t)((at + 4u) & ~3u);
            set_flow(f, DP_FLOW_JUMP, -1);
        } else {
            f->pair = t.rm;
            set_flow(f, DP_FLOW_INDIRECT, -1);
        }
        break;
    case T4_ADD_HI:
        if (t.rd == 15) set_flow(f, DP_FLOW_INDIRECT, -1);
        break;
    case T4_POP:
        if (t.list & 0x8000) set_flow(f, DP_FLOW_RET, -1);
        break;
    default:
        break;
    }
}

static int isa_flow(const uint8_t *b, uint32_t pc, DpFlowInfo *f) {
    memset(f, 0, sizeof *f);
    f->kind = DP_FLOW_SEQ;
    f->cond = -1;
    f->target = -1;
    f->pair = DP_REG_PAIR_NONE;
    if (pc & TAG) thumb_flow(b, pc & ~TAG, f);
    else arm_flow(b, pc, f);
    if (f->kind == DP_FLOW_SEQ) f->fall = 1;
    return 1;
}

static int isa_length(uint8_t op) { (void)op; return 4; }   // only a fallback: flow always answers
static int isa_cond_of(uint8_t op) { (void)op; return -1; }  // the condition is not in the first byte
static uint8_t isa_cond_flag(int cond) {   // the CPSR flags (N Z C V as bits 3..0) the condition reads
    static const uint8_t m[16] = { 4, 4, 2, 2, 8, 8, 1, 1, 6, 6, 9, 9, 13, 13, 0, 0 };
    return m[cond & 15];
}

// -- register constants ---------------------------------------------------------
static void kill(DpRegState *s, unsigned r) { if (r < 15u) s->known[r] = 0; }
static void put(DpRegState *s, unsigned r, uint32_t v) { if (r < 15u) { s->v[r] = v; s->known[r] = 0x0F; } }
static int get(const DpRegState *s, unsigned r, uint32_t pcv, uint32_t *v) {
    if (r == 15u) { *v = pcv; return 1; }
    if ((s->known[r] & 0x0F) != 0x0F) return 0;
    *v = s->v[r];
    return 1;
}
static void clobber_call(DpRegState *s) { for (unsigned r = 0; r < 4u; r++) kill(s, r); kill(s, 12); kill(s, 14); }
static int rom_word(const DpProvRom *rom, uint32_t a, uint32_t *v) {
    uint8_t b[4];
    if (!rom || !rom->read) return 0;
    for (unsigned i = 0; i < 4u; i++) if (!rom->read(rom->ctx, a + i, &b[i])) return 0;
    *v = rd32(b);
    return 1;
}
static void load_literal(DpRegState *s, unsigned r, const DpProvRom *rom, uint32_t a) {
    uint32_t v;
    if (rom_word(rom, a, &v)) put(s, r, v); else kill(s, r);
}

static void arm_effect(const uint8_t *b, uint32_t at, const DpRegState *in, DpRegState *out, const DpProvRom *rom) {
    Armv4tArm t = armv4t_arm(rd32(b));
    uint32_t pcv = at + 8u, a = 0, m, count = t.amount;
    uint8_t pair;
    if (arm_call_pair(t, b, &pair) || t.op == A4_BL || t.op == A4_SWI) {
        clobber_call(out);
        return;
    }
    if (t.op <= A4_MVN) {
        if (t.rd >= 15) return;
        // A register-controlled shift reads Rm and Rn one pipeline cycle later.
        uint32_t visible = pcv + (t.rs != A4_NONE ? 4u : 0u);
        Armv4tShift rhs = {t.imm, 0};
        int ok = t.cond == COND_AL && t.shift != A4_RRX &&
                 t.op != A4_ADC && t.op != A4_SBC && t.op != A4_RSC;
        if (t.rn != A4_NONE) ok = ok && get(in, t.rn, visible, &a);
        if (t.rs != A4_NONE) ok = ok && t.rs != 15 && get(in, t.rs, pcv, &count);
        if (t.rm != A4_NONE) {
            ok = ok && get(in, t.rm, visible, &m);
            if (ok) rhs = armv4t_shift(m, t.shift, count, 0);
        }
        if (ok) put(out, t.rd, armv4t_alu(t.op, a, rhs, 0).value);
        else kill(out, t.rd);
        return;
    }
    switch (t.op) {
    case A4_UMULL: case A4_UMLAL: case A4_SMULL: case A4_SMLAL:
        kill(out, t.rn);
        // fall through
    case A4_MUL: case A4_MLA: case A4_MRS: case A4_MRC: case A4_SWP: case A4_SWPB:
        kill(out, t.rd);
        break;
    case A4_LDR: case A4_LDRB: case A4_LDRH: case A4_LDRSB: case A4_LDRSH:
        if (t.op == A4_LDR && t.cond == COND_AL && t.pre && !t.writeback &&
            t.rn == 15 && t.rm == A4_NONE)
            load_literal(out, t.rd, rom, t.up ? pcv + t.imm : pcv - t.imm);
        else kill(out, t.rd);
        // fall through
    case A4_STR: case A4_STRB: case A4_STRH:
        if (!t.pre || t.writeback) kill(out, t.rn);
        break;
    case A4_LDM: case A4_STM:
        if (t.op == A4_LDM)
            for (unsigned r = 0; r < 15; ++r) if (t.list & (1u << r)) kill(out, r);
        if (t.writeback) kill(out, t.rn);
        break;
    default: break;
    }
}

static void thumb_effect(const uint8_t *b, uint32_t at, const DpRegState *in, DpRegState *out, const DpProvRom *rom) {
    Armv4tThumb t = armv4t_thumb(rd16(b));
    uint32_t pcv = at + 4u, a = 0, c = (uint32_t)t.imm;
    switch (t.op) {
    case T4_BL_HIGH: case T4_BL_LOW: case T4_SWI:
        clobber_call(out);
        return;
    case T4_MOV_HI:
        if (t.rd == 14 && t.rm == 15) { clobber_call(out); return; }
        break;
    case T4_PUSH: case T4_POP: case T4_LDM: case T4_STM:
        if (t.op == T4_POP || t.op == T4_LDM)
            for (unsigned r = 0; r < 8; ++r) if (t.list & (1u << r)) kill(out, r);
        kill(out, t.rn);
        return;
    case T4_LDR: case T4_LDRB: case T4_LDRH: case T4_LDRSB: case T4_LDRSH:
        if (t.rn == 15) load_literal(out, t.rd, rom, (pcv & ~3u) + c);
        else kill(out, t.rd);
        return;
    case T4_STR: case T4_STRB: case T4_STRH: case T4_CMP: case T4_CMP_REG:
    case T4_CMP_HI: case T4_TST: case T4_CMN: case T4_BRANCH: case T4_BX: case T4_INVALID:
        return;
    default: break;
    }
    if (t.rd >= 15) return;
    if (t.op == T4_ADDRESS) pcv &= ~3u;
    if ((t.rn != T4_NONE && !get(in, t.rn, pcv, &a)) ||
        (t.rm != T4_NONE && !get(in, t.rm, pcv, &c))) {
        kill(out, t.rd);
        return;
    }
    uint32_t v;
    switch (t.op) {
    case T4_LSL: case T4_LSL_REG: v = armv4t_shift(a, A4_LSL, c, 0).value; break;
    case T4_LSR: case T4_LSR_REG: v = armv4t_shift(a, A4_LSR, c, 0).value; break;
    case T4_ASR: case T4_ASR_REG: v = armv4t_shift(a, A4_ASR, c, 0).value; break;
    case T4_ROR: v = armv4t_shift(a, A4_ROR, c, 0).value; break;
    case T4_ADD: case T4_ADD_HI: case T4_ADDRESS: case T4_ADJUST_SP: v = a + c; break;
    case T4_SUB: v = a - c; break;
    case T4_MOV: case T4_MOV_HI: v = c; break;
    case T4_AND: v = a & c; break;
    case T4_EOR: v = a ^ c; break;
    case T4_NEG: v = 0u - c; break;
    case T4_ORR: v = a | c; break;
    case T4_MUL: v = a * c; break;
    case T4_BIC: v = a & ~c; break;
    case T4_MVN: v = ~c; break;
    default: kill(out, t.rd); return; // ADC and SBC depend on unknown carry.
    }
    put(out, t.rd, v);
}

static void isa_reg_effect(const uint8_t *b, uint32_t pc, const DpRegState *in, DpRegState *out, const DpProvRom *rom) {
    *out = *in;
    if (pc & TAG) thumb_effect(b, pc & ~TAG, in, out, rom);
    else arm_effect(b, pc, in, out, rom);
}

// BX selects the instruction set from bit 0 of the register; the other computed transfers keep the current one
static uint32_t isa_reg_target(const uint8_t *b, uint32_t pc, uint32_t v) {
    int bx = 1;
    if (b) {
        if (pc & TAG) { uint16_t h = rd16(b); if (h == 0x46FEu) h = rd16(b + 2); bx = (h & 0xFF87u) == 0x4700u; }
        else { uint32_t w = rd32(b); if ((w & 0x0FFFFFFFu) == 0x01A0E00Fu) w = rd32(b + 4); bx = (w & 0x0FFFFFF0u) == 0x012FFF10u; }
    }
    if (!bx) return pc & TAG ? (v & ~1u & ~TAG) | TAG : v & ~3u & ~TAG;
    return v & 1u ? (v & ~1u) | TAG : v & ~3u & ~TAG;
}

// -- code tables ----------------------------------------------------------------
static uint32_t fetch32(DpMachine *m, uint32_t a) {
    uint8_t b[4];
    for (unsigned i = 0; i < 4u; i++) b[i] = m->fetch(m, a + i);
    return rd32(b);
}
// entries of a switch indexed by `reg`: the bound of the `cmp reg, #n` just above (0: no bound found)
static unsigned arm_bound(DpMachine *m, uint32_t pc, unsigned reg, unsigned cond) {
    for (uint32_t back = 4; back <= 12u; back += 4u) {
        uint32_t w = fetch32(m, pc - back);
        if ((w & 0x0FF0F000u) == 0x03500000u && (w >> 16 & 15u) == reg) {
            uint32_t n = ror32(w & 255u, (w >> 7) & 30u) + (cond == 3u ? 0u : 1u);   // ls: n+1 cases, lo: n
            return n > 256u ? 256u : n;
        }
    }
    return 0;
}
static int isa_code_table(struct DpMachine *m, uint32_t pc, const uint8_t *b, DpCodeTable *out, uint32_t *load_pc) {
    memset(out, 0, sizeof *out);
    out->base_reg = -1;
    out->stride = 4;
    *load_pc = 0;
    if (!(pc & TAG)) {
        uint32_t w = rd32(b);
        if ((w & 0x0FFFFFF0u) == 0x008FF100u || (w & 0x0FFFFFF0u) == 0x079FF100u) {
            unsigned n = arm_bound(m, pc, w & 15u, w >> 28);
            if (!n) return 0;
            out->slots = (w & 0x0FFFFFF0u) == 0x008FF100u;
            out->base = pc + 8u;
            out->count = (uint16_t)n;
            return 1;
        }
        if ((w & 0x0F7FF000u) == 0x051FF000u) {   // ldr pc, [pc, #imm]: a veneer or an exception vector
            out->base = w & 0x00800000u ? pc + 8u + (w & 4095u) : pc + 8u - (w & 4095u);
            out->count = 1;
            return 1;
        }
        if ((w & 0x0FF0FFF0u) == 0x0790F100u && (w >> 16 & 15u) != 15u) {   // ldr pc, [rB, rN, lsl #2]
            out->base_reg = (int8_t)(w >> 16 & 15u);
            out->count = (uint16_t)arm_bound(m, pc, w & 15u, 9u);
            return 1;
        }
        return 0;
    }
    uint16_t h = rd16(b);
    if ((h & 0xFF87u) != 0x4687u) return 0;   // mov pc, rm after `ldr rT, =table ; ldr rm, [rT, rI]`
    uint32_t at = pc & ~TAG, table = 0;
    unsigned bound = 0;
    for (uint32_t back = 2; back <= 16u; back += 2u) {
        uint16_t p = (uint16_t)(m->fetch(m, at - back) | m->fetch(m, at - back + 1u) << 8);
        if (!table && (p & 0xF800u) == 0x4800u) {
            uint32_t v = fetch32(m, ((at - back + 4u) & ~3u) + (p & 255u) * 4u);
            if (m->rom_index(m, v) >= 0 && !(v & 3u)) table = v;
        }
        if (!bound && (p & 0xF800u) == 0x2800u) bound = (p & 255u) + 1u;
    }
    if (!table || !bound) return 0;
    out->base = table;
    out->hi = TAG;
    out->count = (uint16_t)bound;
    return 1;
}

// -- static analysis ----------------------------------------------------------
static int isa_entry_data_sig(const uint8_t *w, unsigned n) {
    if (n < 8u) return 0;
    uint32_t v = rd32(w);
    if (!v || !(w[2] | w[3])) return 1;                                  // a small constant
    if (v >= 0x0C000000u && v < 0x0C800000u) return 1;                   // a RAM pointer (condition EQ as ARM)
    if (v >= 0x14000000u && v < 0x16000000u) return 1;                   // an I/O address
    unsigned text = 0;
    for (unsigned i = 0; i < 8u; i++) text += w[i] >= 0x20u && w[i] < 0x7Fu;
    return text == 8u;
}

static int arm_terminator(uint32_t w) {
    if (w == 0xE12FFF1Eu || w == 0xE1A0F00Eu) return 1;                  // bx lr, mov pc, lr
    if ((w & 0xFF108000u) == 0xE8108000u) return 1;                      // ldm ..., {..., pc}
    if ((w & 0xFF000000u) == 0xEA000000u) return 1;                      // b
    return (w & 0xFFFFFFF0u) == 0xE12FFF10u;                             // bx
}
static int thumb_terminator(uint16_t h) {
    return (h & 0xFF87u) == 0x4700u || (h & 0xFF00u) == 0xBD00u || (h & 0xF800u) == 0xE000u || h == 0x46F7u || h == 0x0000u || h == 0x46C0u;
}
static int thumb_push_lr(uint16_t h) { return (h & 0xFF00u) == 0xB500u; }
static int arm_push_lr(uint32_t w) { return (w & 0xFFFF4000u) == 0xE92D4000u; }

// Routine heads visible in the image: ARM `stmfd sp!, {..., lr}` (with the APCS
// `mov ip, sp` before it), Thumb `push {..., lr}` after a terminator or a
// literal pool, and pointer words that designate code (an odd value: a Thumb
// function pointer; an even one: an ARM routine placed after a terminator).
static size_t isa_static_roots(const uint8_t *rom, size_t n, uint32_t base, uint32_t *out, size_t max) {
    size_t c = 0;
    for (size_t k = 0; k + 4 <= n && c < max; k += 4) {
        uint32_t w = rd32(rom + k);
        if (arm_push_lr(w)) {
            size_t head = k >= 4 && rd32(rom + k - 4) == 0xE1A0C00Du ? k - 4 : k;
            out[c++] = base + (uint32_t)head;
        }
    }
    for (size_t k = 2; k + 4 <= n && c < max; k += 2) {
        if (!thumb_push_lr(rd16(rom + k)) || !rd16(rom + k + 2)) continue;
        uint16_t p = rd16(rom + k - 2);
        uint32_t pool = k >= 4 && !(k & 3u) ? rd32(rom + k - 4) : 0;
        if (thumb_terminator(p) || (pool >= base && pool - base < n)) out[c++] = (base + (uint32_t)k) | TAG;
    }
    for (size_t k = 0; k + 4 <= n && c < max; k += 4) {
        uint32_t v = rd32(rom + k);
        if (v < base || v - base >= n) continue;
        size_t t = (v - base) & ~(size_t)1;
        if (v & 1u) {
            if (t >= 2 && t + 4 <= n && (thumb_push_lr(rd16(rom + t)) || thumb_terminator(rd16(rom + t - 2)))) out[c++] = (base + (uint32_t)t) | TAG;
        } else if (!(v & 2u) && t >= 4 && t + 8 <= n && arm_terminator(rd32(rom + t - 4)) && rd32(rom + t) >> 28 == COND_AL) {
            out[c++] = v;
        }
    }
    return c;
}

const DpIsa *dp_isa_arm920t(void) {
    static const DpIsa isa = {
        .name = "arm920t", .ptr_width = 4, .big_endian = 0, .length = isa_length, .flow = isa_flow, .cond_of = isa_cond_of,
        .cond_flag = isa_cond_flag, .reg_effect = isa_reg_effect, .sp_slot = DP_ARMR_SP, .sp_width = 0,
        .entry_data_sig = isa_entry_data_sig, .code_table = isa_code_table, .mode_mask = DP_ARM_THUMB, .no_ptr16_guard = 1,
        .reg_target = isa_reg_target, .static_roots = isa_static_roots,
    };
    return &isa;
}
