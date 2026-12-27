// vectrex_isa.c: the Motorola 6809 as a DpIsa for the Vectrex machine.
// Instruction lengths and flow follow the CPU's own addressing-mode table
// (the m0boy Vectrex emitter decodes the same set); the runtime interpreter
// remains the execution oracle.
#include "../core/dpmachine.h"
#include <string.h>

static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

static int vx_operand_len(const uint8_t *b, unsigned *len) {
    unsigned p = *len;
    const unsigned pb = b[p++];
    if (!(pb & 0x80)) { *len = p; return 1; }
    const unsigned idx = pb & 15;
    if (idx == 7 || idx == 10 || idx == 14) return 0;
    if (idx == 8 || idx == 12) p += 1;
    else if (idx == 9 || idx == 13 || idx == 15) p += 2;
    if (p > 15) return 0;
    *len = p;
    return 1;
}

static int vx_decode(const uint8_t *b, uint32_t pc, unsigned *len, DpFlowInfo *o) {
    memset(o, 0, sizeof *o);
    o->kind = DP_FLOW_SEQ;
    o->fall = 1;
    o->target = -1;
    o->cond = -1;
    o->pair = DP_REG_PAIR_NONE;
    unsigned p = 0, page = 0, op = b[p++];
    if (op == 0x10 || op == 0x11) { page = op; op = b[p++]; }
    auto_mode:
    if (page) {
        if (page == 0x10 && op >= 0x21 && op <= 0x2f) {
            p += 2;
            if (p > 15) return 0;
            const int32_t rel = (int16_t)be16(b + p - 2);
            const uint32_t cond = op & 15;
            if (cond == 0) { o->kind = DP_FLOW_JUMP; o->fall = 0; o->target = (int32_t)(pc + p + rel); }
            else if (cond == 1) { o->kind = DP_FLOW_SEQ; o->fall = 1; }
            else { o->kind = DP_FLOW_COND; o->fall = 1; o->cond = (int8_t)cond; o->target = (int32_t)(pc + p + rel); }
            *len = p; return 1;
        }
        if (page == 0x10 && op == 0x16) {
            p += 2; if (p > 15) return 0;
            o->kind = DP_FLOW_JUMP; o->fall = 0;
            o->target = (int32_t)(pc + p + (int16_t)be16(b + p - 2));
            *len = p; return 1;
        }
        if (page == 0x10 && op == 0x17) {
            p += 2; if (p > 15) return 0;
            o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1;
            o->target = (int32_t)(pc + p + (int16_t)be16(b + p - 2));
            *len = p; return 1;
        }
        /* 0x10xx/0x11xx ALU16/compare/LD/ST addressing modes */
        const unsigned mode = (op >> 4) & 3, lo = op & 15;
        if (op < 0x80 || op == 0x3f) { *len = 1; o->kind = DP_FLOW_ILLEGAL; o->fall = 0; return 1; }
        if (mode == 0) p += (lo == 3 || lo == 12 || lo == 14) ? 2 : 1;
        else if (mode == 1) p += 1;
        else if (mode == 2) { if (!vx_operand_len(b, &p)) return 0; }
        else p += 2;
        if (p > 15) return 0;
        *len = p; return 1;
    }
    if (op >= 0x80) {
        const unsigned hi = op >> 4, lo = op & 15, mode = hi & 3;
        const int isb = op >= 0xc0;
        if ((lo == 7 || lo == 15) && mode == 0) return 0;
        if (lo == 13 && isb && mode == 0) return 0;
        if (lo == 13 && !isb) {
            if (mode == 0) {
                p += 1; if (p > 15) return 0;
                o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1;
                o->target = (int32_t)(pc + p + (int8_t)b[p - 1]);
            } else {
                if (mode == 1) p += 1;
                else if (mode == 2) { if (!vx_operand_len(b, &p)) return 0; }
                else p += 2;
                if (p > 15) return 0;
                o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1;
                o->target = mode == 3 ? (int32_t)be16(b + p - 2) : -1;
            }
            *len = p; return 1;
        }
        const bool wide = lo == 3 || lo == 12 || lo == 14;
        if (mode == 0) p += wide ? 2 : 1;
        else if (mode == 1) p += 1;
        else if (mode == 2) { if (!vx_operand_len(b, &p)) return 0; }
        else p += 2;
        if (p > 15) return 0;
        *len = p; return 1;
    }
    const unsigned hi = op >> 4, lo = op & 15;
    const bool hole = lo == 1 || lo == 2 || lo == 5 || lo == 11;
    if (hi == 0 || hi == 6 || hi == 7) {
        if (hole) return 0;
        const unsigned mode = hi == 0 ? 1 : hi == 6 ? 2 : 3;
        if (mode == 1) p += 1;
        else if (mode == 2) { if (!vx_operand_len(b, &p)) return 0; }
        else p += 2;
        if (p > 15) return 0;
        if (lo == 14) {
            o->fall = 0;
            if (mode == 3) { o->kind = DP_FLOW_JUMP; o->target = (int32_t)be16(b + p - 2); }
            else o->kind = DP_FLOW_INDIRECT;
        }
        *len = p; return 1;
    }
    if (hi == 4 || hi == 5) {
        if (lo == 14) return 0;
        *len = 1; return 1;
    }
    if (hi == 2) {
        if (p + 1 > 15) return 0;
        const uint32_t cond = lo;
        const int32_t rel = (int8_t)b[p++];
        if (cond == 0) { o->kind = DP_FLOW_JUMP; o->fall = 0; o->target = (int32_t)(pc + p + rel); }
        else if (cond == 1) { o->kind = DP_FLOW_SEQ; o->fall = 1; }
        else { o->kind = DP_FLOW_COND; o->fall = 1; o->cond = (int8_t)cond; o->target = (int32_t)(pc + p + rel); }
        *len = p; return 1;
    }
    if (hi == 1) {
        switch (op) {
        case 0x16: p += 2; if (p > 15) return 0; o->kind = DP_FLOW_JUMP; o->fall = 0;
            o->target = (int32_t)(pc + p + (int16_t)be16(b + p - 2)); *len = p; return 1;
        case 0x17: p += 2; if (p > 15) return 0; o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1;
            o->target = (int32_t)(pc + p + (int16_t)be16(b + p - 2)); *len = p; return 1;
        case 0x12: case 0x19: case 0x1d: case 0x3a: case 0x3d:
            *len = p; return 1;
        case 0x1a: case 0x1c: case 0x1e: case 0x1f:
            p += 1; if (p > 15) return 0; *len = p; return 1;
        case 0x39: case 0x3b:
            o->kind = DP_FLOW_RET; o->fall = 0; *len = 1; return 1;
        case 0x3f:
            o->kind = DP_FLOW_CALL; o->call = 1; o->fall = 1; o->target = -1; *len = 1; return 1;
        default: return 0;
        }
    }
    if (hi == 3) {
        if (op <= 0x33) {
            if (!vx_operand_len(b, &p)) return 0;
            *len = p; return 1;
        }
        if (op >= 0x34 && op <= 0x37) {
            p += 1; if (p > 15) return 0;
            if ((op & 1) && (b[p - 1] & 0x80)) { o->kind = DP_FLOW_RET; o->fall = 0; }
            *len = p; return 1;
        }
        if (op == 0x39 || op == 0x3b) { o->kind = DP_FLOW_RET; o->fall = 0; *len = 1; return 1; }
        if (op == 0x3a || op == 0x3d) { *len = 1; return 1; }
        return 0;
    }
    if (hi == 4 || hi == 5) { *len = 1; return 1; }
    goto auto_mode;
}

static int vx_isa_length(uint8_t op) { return op == 0x10 || op == 0x11 ? 3 : 1; }

static int vx_isa_flow(const uint8_t *bytes, uint32_t pc, DpFlowInfo *o) {
    unsigned len = 0;
    if (!vx_decode(bytes, pc, &len, o)) return 0;
    o->length = (uint8_t)len;
    return (int)len;
}

static int vx_isa_illegal(uint8_t op) { return op == 0x01 || op == 0x02 || op == 0x05 || op == 0x0b || op == 0x14 || op == 0x15 || op == 0x4b || op == 0x5b; }
static int vx_isa_cond_of(uint8_t op) { return (op >= 0x20 && op <= 0x2f) ? (int)(op & 15) : -1; }
static uint8_t vx_isa_cond_flag(int cond) { (void)cond; return 0; }
static int vx_isa_disasm(const uint8_t *rom, uint32_t rom_size, uint16_t addr, char *out, size_t outsz) {
    if (addr >= rom_size) return 0;
    DpFlowInfo f;
    unsigned len = 0;
    int ok = addr + 16 <= rom_size ? vx_decode(rom + addr, addr, &len, &f) : 0;
    if (!ok) { snprintf(out, outsz, "db $%02x", rom[addr]); return 1; }
    if (!len) len = 1;
    static const char *const names[] = {"?", "BRN", "BHI", "BLS", "BCC", "BCS", "BNE", "BEQ",
        "BVC", "BVS", "BPL", "BMI", "BGE", "BLT", "BGT", "BLE"};
    if (f.kind == DP_FLOW_COND && f.cond >= 0 && f.cond < 16)
        snprintf(out, outsz, "%s $%04x", names[f.cond], (unsigned)(f.target & 0xffff));
    else if (f.kind == DP_FLOW_RET) snprintf(out, outsz, "RTS");
    else snprintf(out, outsz, "db $%02x", rom[addr]);
    return (int)len;
}

static const DpIsa isa = {
    .name = "m6809", .ptr_width = 2, .big_endian = 1,
    .length = vx_isa_length, .flow = vx_isa_flow, .cond_of = vx_isa_cond_of,
    .cond_flag = vx_isa_cond_flag, .illegal = vx_isa_illegal, .disasm = vx_isa_disasm,
    .sp_slot = 4, .sp_width = 2, .sp_addr_mask = 0xffffu,
};
const DpIsa *dp_isa_m6809(void) { return &isa; }
