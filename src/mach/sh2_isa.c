#include "../platform/saturn/saturn_platform.h"

static int flow(const uint8_t *b, uint32_t pc, DpFlowInfo *f)
{
    const uint16_t op = (uint16_t)b[0] << 8 | b[1];
    const SaturnInsn i = saturn_decode(op);
    *f = (DpFlowInfo){ .length = 2 + i.delay * 2, .target = -1,
        .cond = -1, .pair = DP_REG_PAIR_NONE };
    switch (i.kind) {
    case SATURN_SEQ: f->kind = DP_FLOW_SEQ; f->fall = 1; break;
    case SATURN_CONDITIONAL:
        f->kind = DP_FLOW_COND;
        f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        f->cond = (op & 0x0200) != 0;
        f->fall = 1;
        f->replay_condition = i.delay;
        break;
    case SATURN_BRANCH:
        f->kind = DP_FLOW_JUMP;
        f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        break;
    case SATURN_CALL:
        f->kind = DP_FLOW_CALL;
        f->fall = f->call = 1;
        if ((op >> 12) == 11) f->target = (int32_t)(pc + 4 + (uint32_t)i.displacement);
        else f->pair = i.reg;
        break;
    case SATURN_INDIRECT: f->kind = DP_FLOW_INDIRECT; f->pair = i.reg; break;
    case SATURN_RETURN: f->kind = DP_FLOW_RET; break;
    case SATURN_TRAP: f->kind = DP_FLOW_CALL; f->fall = f->call = 1; break;
    case SATURN_HALT: f->halt = 1; break;
    case SATURN_INVALID: f->kind = DP_FLOW_ILLEGAL; break;
    }
    if (i.delay && saturn_decode((uint16_t)b[2] << 8 | b[3]).kind != SATURN_SEQ)
        f->kind = DP_FLOW_ILLEGAL;
    return 1;
}

static int length(uint8_t byte)
{
    (void)byte;
    return 2;
}

static uint32_t reg_target(const uint8_t *b, uint32_t pc, uint32_t value)
{
    return (b[0] >> 4) == 0 ? pc + 4 + value : value;
}

// -- register constants (R0-R15, PR, GBR) ----------------------------------------------------------------------------
// The SH-2 loads nearly every constant with a PC-relative literal (mov.l @(disp,PC),Rn), so the walk's proven ROM reads
// carry the call targets of `jsr @Rn` / `jmp @Rn`.  Anything not modelled kills its destination, never guesses.
static uint16_t rd16(const uint8_t *b) { return (uint16_t)(b[0] << 8 | b[1]); }
static void kill(DpRegState *s, unsigned r) { if (r < DP_SH2R_NREGS) s->known[r] = 0; }
static void put(DpRegState *s, unsigned r, uint32_t v) { s->v[r] = v; s->known[r] = 0x0F; }
static int get(const DpRegState *s, unsigned r, uint32_t *v)
{
    if ((s->known[r] & 0x0F) != 0x0F) return 0;
    *v = s->v[r];
    return 1;
}
static void set(DpRegState *s, unsigned r, int ok, uint32_t v) { if (ok) put(s, r, v); else kill(s, r); }
// dst = f(src): the source is read first (argument evaluation order is unspecified in C)
#define DERIVE(s, dst, ok_expr, var, val) do { int ok_ = (ok_expr); set((s), (dst), ok_, ok_ ? (val) : 0); } while (0)
static void adjust(DpRegState *s, unsigned r, int32_t d)
{
    uint32_t v = 0;
    DERIVE(s, r, get(s, r, &v), v, v + (uint32_t)d);
}
static int rom_read(const DpProvRom *rom, uint32_t a, unsigned width, uint32_t *v)
{
    if (!rom || !rom->read) return 0;
    uint32_t x = 0;
    for (unsigned i = 0; i < width; i++) {
        uint8_t byte;
        if (!rom->read(rom->ctx, a + i, &byte)) return 0;
        x = x << 8 | byte;
    }
    *v = x;
    return 1;
}

// the effect of a non-branching instruction at `pc` (the delay slot of a branch included, at its own address)
static void seq_effect(uint16_t op, uint32_t pc, DpRegState *s, const DpProvRom *rom)
{
    const unsigned n = op >> 8 & 15, m = op >> 4 & 15, lo = op & 15;
    uint32_t a = 0, b = 0, v = 0;
    switch (op >> 12) {
    case 0:
        switch (lo) {
        case 2: if (m == 1) DERIVE(s, n, get(s, DP_SH2R_GBR, &v), v, v); else kill(s, n); break;   // STC SR/GBR/VBR,Rn
        case 9: if (m == 2) kill(s, n); break;                                                  // MOVT
        case 10: if (m == 2) DERIVE(s, n, get(s, DP_SH2R_PR, &v), v, v); else kill(s, n); break;      // STS MACH/MACL/PR,Rn
        case 12: case 13: case 14: kill(s, n); break;                                           // MOV.x @(R0,Rm),Rn
        case 15: kill(s, n); kill(s, m); break;                                                 // MAC.L @Rm+,@Rn+
        default: break;                                                                         // stores, MUL.L, flag ops, BRAF/BSRF/RTS
        }
        break;
    case 2:
        if (lo >= 4 && lo <= 6) adjust(s, n, -(int32_t)(1u << (lo - 4)));                       // MOV.x Rm,@-Rn
        else if (lo >= 9 && lo <= 11) {                                                         // AND, XOR, OR
            int ok = get(s, n, &a) && get(s, m, &b);
            set(s, n, ok, lo == 9 ? a & b : lo == 10 ? a ^ b : a | b);
        } else if (lo == 13) kill(s, n);                                                        // XTRCT
        break;
    case 3:
        switch (lo) {
        case 8: case 12: {                                                                      // SUB, ADD
            int ok = get(s, n, &a) && get(s, m, &b);
            set(s, n, ok, lo == 8 ? a - b : a + b);
            break;
        }
        case 4: case 10: case 11: case 14: case 15: kill(s, n); break;                          // DIV1, SUBC, SUBV, ADDC, ADDV
        default: break;                                                                         // CMP, DMUL
        }
        break;
    case 4:
        if (lo == 15) { kill(s, n); kill(s, m); break; }                                        // MAC.W @Rm+,@Rn+
        switch (op & 0xFF) {
        case 0x00: case 0x20: DERIVE(s, n, get(s, n, &a), a, a << 1); break;                          // SHLL, SHAL
        case 0x01: DERIVE(s, n, get(s, n, &a), a, a >> 1); break;                                     // SHLR
        case 0x21: DERIVE(s, n, get(s, n, &a), a, (uint32_t)((int32_t)a >> 1)); break;                // SHAR
        case 0x08: DERIVE(s, n, get(s, n, &a), a, a << 2); break;
        case 0x09: DERIVE(s, n, get(s, n, &a), a, a >> 2); break;
        case 0x18: DERIVE(s, n, get(s, n, &a), a, a << 8); break;
        case 0x19: DERIVE(s, n, get(s, n, &a), a, a >> 8); break;
        case 0x28: DERIVE(s, n, get(s, n, &a), a, a << 16); break;
        case 0x29: DERIVE(s, n, get(s, n, &a), a, a >> 16); break;
        case 0x10: adjust(s, n, -1); break;                                                     // DT
        case 0x04: case 0x05: case 0x24: case 0x25: kill(s, n); break;                          // ROTL, ROTR, ROTCL, ROTCR
        case 0x02: case 0x12: case 0x22: case 0x03: case 0x13: case 0x23: adjust(s, n, -4); break;   // STS.L/STC.L ...,@-Rn
        case 0x06: case 0x16: case 0x07: case 0x27: adjust(s, n, 4); break;                     // LDS.L/LDC.L @Rn+,...
        case 0x17: adjust(s, n, 4); kill(s, DP_SH2R_GBR); break;                                // LDC.L @Rn+,GBR
        case 0x26: adjust(s, n, 4); kill(s, DP_SH2R_PR); break;                                 // LDS.L @Rn+,PR
        case 0x2A: DERIVE(s, DP_SH2R_PR, get(s, n, &v), v, v); break;                                 // LDS Rn,PR
        case 0x1E: DERIVE(s, DP_SH2R_GBR, get(s, n, &v), v, v); break;                                // LDC Rn,GBR
        default: break;                                                                         // JSR, JMP, CMP, TAS, LDS/LDC to unfollowed registers
        }
        break;
    case 5: kill(s, n); break;                                                                  // MOV.L @(disp,Rm),Rn
    case 6:
        switch (lo) {
        case 3: DERIVE(s, n, get(s, m, &v), v, v); break;                                             // MOV Rm,Rn
        case 4: case 5: case 6: adjust(s, m, 1 << (lo - 4)); kill(s, n); break;                 // MOV.x @Rm+,Rn (a load into Rm wins)
        case 7: DERIVE(s, n, get(s, m, &v), v, ~v); break;                                            // NOT
        case 8: DERIVE(s, n, get(s, m, &v), v, (v & 0xFFFF0000u) | ((v & 0xFF) << 8) | ((v >> 8) & 0xFF)); break;   // SWAP.B
        case 9: DERIVE(s, n, get(s, m, &v), v, (v << 16) | (v >> 16)); break;                             // SWAP.W
        case 11: DERIVE(s, n, get(s, m, &v), v, 0u - v); break;                                       // NEG
        case 12: DERIVE(s, n, get(s, m, &v), v, v & 0xFF); break;                                     // EXTU.B
        case 13: DERIVE(s, n, get(s, m, &v), v, v & 0xFFFF); break;                                   // EXTU.W
        case 14: DERIVE(s, n, get(s, m, &v), v, (uint32_t)(int32_t)(int8_t)v); break;                 // EXTS.B
        case 15: DERIVE(s, n, get(s, m, &v), v, (uint32_t)(int32_t)(int16_t)v); break;                // EXTS.W
        default: kill(s, n); break;                                                             // loads, NEGC
        }
        break;
    case 7: DERIVE(s, n, get(s, n, &a), a, a + (uint32_t)(int32_t)(int8_t)op); break;                 // ADD #imm,Rn
    case 8: if (n == 4 || n == 5) kill(s, 0); break;                                            // MOV.x @(disp,Rm),R0
    case 9: DERIVE(s, n, rom_read(rom, pc + 4 + (op & 255u) * 2u, 2, &v), v, (uint32_t)(int32_t)(int16_t)v); break;   // MOV.W @(disp,PC),Rn
    case 12:
        switch (n) {
        case 4: case 5: case 6: kill(s, 0); break;                                              // MOV.x @(disp,GBR),R0
        case 7: put(s, 0, ((pc + 4) & ~3u) + (op & 255u) * 4u); break;                          // MOVA
        case 9: case 10: case 11: {                                                             // AND/XOR/OR #imm,R0
            int ok = get(s, 0, &a);
            b = op & 255u;
            set(s, 0, ok, n == 9 ? a & b : n == 10 ? a ^ b : a | b);
            break;
        }
        default: break;
        }
        break;
    case 13: DERIVE(s, n, rom_read(rom, ((pc + 4) & ~3u) + (op & 255u) * 4u, 4, &v), v, v); break;    // MOV.L @(disp,PC),Rn
    case 14: put(s, n, (uint32_t)(int32_t)(int8_t)op); break;                                   // MOV #imm,Rn
    default: break;
    }
}

static void clobber_call(DpRegState *s)
{
    for (unsigned r = 0; r < 8; r++) kill(s, r);   // r0-r7 are the callee's scratch and arguments
    kill(s, DP_SH2R_PR);
}

static void reg_effect(const uint8_t *b, uint32_t pc, const DpRegState *in, DpRegState *out, const DpProvRom *rom)
{
    *out = *in;
    const uint16_t op = rd16(b);
    const SaturnInsn i = saturn_decode(op);
    switch (i.kind) {
    case SATURN_SEQ: seq_effect(op, pc, out, rom); return;
    case SATURN_CALL: case SATURN_CONDITIONAL: case SATURN_BRANCH: case SATURN_INDIRECT: case SATURN_TRAP: break;
    default: return;
    }
    if (i.delay) seq_effect(rd16(b + 2), pc + 2, out, rom);
    if (i.kind == SATURN_CALL || i.kind == SATURN_TRAP) clobber_call(out);
}

// -- code tables ---------------------------------------------------------------------------------------------------
// GCC and the Hitachi compilers lower a dense switch to a word-offset table behind `braf Rn` (offsets from the first
// byte after the delay slot) or to a table of long pointers read through `mov.l @(R0,Rm),Rn ; jmp @Rn` with the table
// address from `mova`.  Only the shapes with the load of the jump register in sight are taken; the kernel then checks
// every entry (ROM, even, legal instruction), so a stray match adds no code.
static uint16_t fetch16(DpMachine *m, uint32_t a) { return (uint16_t)(m->fetch(m, a) << 8 | m->fetch(m, a + 1)); }

// entries of a switch whose range check is `cmp/hi Rb,Rn ; bt default` just above, Rb set by `mov #imm` or `mov.w @(disp,PC)`
static unsigned switch_bound(DpMachine *m, uint32_t pc, unsigned jump_reg)
{
    for (uint32_t back = 2; back <= 24; back += 2) {
        const uint16_t w = fetch16(m, pc - back);
        if ((w & 0xF00F) != 0x3006) continue;                       // CMP/HI Rm,Rn
        const unsigned bound_reg = w >> 4 & 15;
        (void)jump_reg;
        for (uint32_t up = back + 2; up <= back + 16; up += 2) {
            const uint32_t at = pc - up;
            const uint16_t x = fetch16(m, at);
            if ((x & 0xF000) == 0xE000 && (x >> 8 & 15) == bound_reg) return ((unsigned)(uint8_t)x) + 1u;
            if ((x & 0xF000) == 0x9000 && (x >> 8 & 15) == bound_reg) {
                const unsigned n = fetch16(m, at + 4 + (x & 255u) * 2u) + 1u;
                return n > 1024u ? 1024u : n;
            }
        }
        return 0;
    }
    return 0;
}

static int code_table(DpMachine *m, uint32_t pc, const uint8_t *b, DpCodeTable *out, uint32_t *load_pc)
{
    memset(out, 0, sizeof *out);
    out->base_reg = -1;
    *load_pc = 0;
    const uint16_t op = rd16(b);
    const unsigned jr = op >> 8 & 15;
    if ((op & 0xF0FF) == 0x0023) {                                  // BRAF Rn: word offsets from the end of the delay slot
        int loaded = 0;
        for (uint32_t back = 2; back <= 6 && !loaded; back += 2) {
            const uint16_t w = fetch16(m, pc - back);
            loaded = (w & 0xF00F) == 0x000D && (w >> 8 & 15) == jr;   // MOV.W @(R0,Rm),Rn
        }
        if (!loaded) return 0;
        out->base = pc + 4;
        out->stride = 2;
        out->rel = 1;
        out->count = (uint16_t)switch_bound(m, pc, jr);
        return 1;
    }
    if ((op & 0xF0FF) == 0x402B || (op & 0xF0FF) == 0x400B) {       // JMP/JSR @Rn through a long-pointer table
        uint32_t load = 0;
        for (uint32_t back = 2; back <= 6 && !load; back += 2) {
            const uint16_t w = fetch16(m, pc - back);
            if ((w & 0xF00F) == 0x000E && (w >> 8 & 15) == jr) load = pc - back;   // MOV.L @(R0,Rm),Rn
        }
        if (!load) return 0;
        for (uint32_t back = 2; back <= 12; back += 2) {
            const uint16_t w = fetch16(m, load - back);
            if ((w & 0xFF00) == 0xC700) {                           // MOVA @(disp,PC),R0
                out->base = ((load - back + 4) & ~3u) + (w & 255u) * 4u;
                out->stride = 4;
                out->count = (uint16_t)switch_bound(m, load, jr);
                return 1;
            }
        }
    }
    return 0;
}

// Routine heads visible in the image: a register or PR push (or code named by a pointer word) right after the end of
// another routine.  The end: a transfer without return and its delay slot, then nops, or a literal that is an address.
static int is_push(uint16_t w) { return w == 0x4F22 || (w & 0xFF0F) == 0x2F06; }   // STS.L PR,@-R15; MOV.L Rm,@-R15
static int ends_before(const uint8_t *rom, size_t k, uint32_t base, size_t n)
{
    while (k >= 2 && rd16(rom + k - 2) == 0x0009) k -= 2;
    if (k >= 4) {
        const unsigned kind = saturn_decode(rd16(rom + k - 4)).kind;
        if (kind == SATURN_RETURN || kind == SATURN_BRANCH || kind == SATURN_INDIRECT) return 1;
    }
    if (k >= 2) {   // the delay slot is itself a nop
        const unsigned kind = saturn_decode(rd16(rom + k - 2)).kind;
        if (kind == SATURN_RETURN || kind == SATURN_BRANCH || kind == SATURN_INDIRECT) return 1;
    }
    if (k < 4 || k & 3u) return 0;
    const uint32_t pool = (uint32_t)rd16(rom + k - 4) << 16 | rd16(rom + k - 2), a = pool & 0x1FFFFFFFu;
    return pool - base < n || (a >= SATURN_WRAM_L && a < SATURN_WRAM_L + SATURN_WRAM_SIZE) || (a >= 0x05800000u && a < 0x06100000u);
}

static size_t static_roots(const uint8_t *rom, size_t n, uint32_t base, uint32_t *out, size_t max)
{
    size_t c = 0;
    for (size_t k = 0; k + 4 <= n && c < max; k += 2)
        if (is_push(rd16(rom + k)) && !(k >= 2 && is_push(rd16(rom + k - 2))) && ends_before(rom, k, base, n)) out[c++] = base + (uint32_t)k;
    for (size_t k = 0; k + 4 <= n && c < max; k += 4) {
        const uint32_t v = (uint32_t)rd16(rom + k) << 16 | rd16(rom + k + 2);
        const size_t t = v - base;
        if (v < base || t >= n || t + 4 > n || v & 1u) continue;
        const uint16_t w = rd16(rom + t);
        if (!w || saturn_decode(w).kind == SATURN_INVALID || saturn_decode(rd16(rom + t + 2)).kind == SATURN_INVALID) continue;
        if (is_push(w) ? !(t >= 2 && is_push(rd16(rom + t - 2))) : ends_before(rom, t, base, n)) out[c++] = v;
    }
    return c;
}

const DpIsa *dp_isa_sh2(void)
{
    static const DpIsa isa = {
        .name = "sh2", .ptr_width = 4, .big_endian = 1,
        .length = length, .flow = flow, .reg_target = reg_target,
        .reg_effect = reg_effect, .code_table = code_table, .static_roots = static_roots, .sp_slot = DP_SH2R_SP,
        .code_min = SATURN_WRAM_L,
    };
    return &isa;
}
