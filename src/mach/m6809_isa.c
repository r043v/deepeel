// m6809_isa.c: static 6809 decoding for the Vectrex machine's exploration.
// Lengths, transfer classes and condition codes follow the MC6809 opcode map.
#include "../core/dpmachine.h"
#include <stdio.h>
#include <string.h>

// a postbyte the 6809 does not define makes the whole length negative: the instruction is illegal
static int indexed_len(const uint8_t *b, int pos) {
    const uint8_t pb = b[pos];
    if (!(pb & 0x80)) return 1;
    const unsigned kind = pb & 15, indirect = pb & 0x10;
    if (kind == 7 || kind == 10 || kind == 14 || (kind == 15 && !indirect) || (indirect && (kind == 0 || kind == 2)))
        return -64;
    switch (pb & 15) {
    case 8: case 12: return 2;
    case 9: case 13: case 15: return 3;
    default: return 1;
    }
}

static int decode_len(const uint8_t *b) {
    const unsigned op = b[0];
    if (op == 0x10 || op == 0x11) {
        const unsigned o = b[1];
        if (op == 0x10 && o >= 0x21 && o <= 0x2f) return 4;
        if (o == 0x3f) return 2;
        if (o < 0x80) return 0;
        const unsigned mode = (o >> 4) & 3, lo = o & 15;
        const bool compare = (o < 0xc0 && (lo == 3 || lo == 12));
        const bool load16 = (op == 0x10 && lo == 14);
        const bool store16 = (op == 0x10 && lo == 15 && mode != 0);
        if (!compare && !load16 && !store16) return 0;
        if (mode == 0) return 2 + 2;
        if (mode == 1) return 2 + 1;
        if (mode == 2) return 2 + indexed_len(b, 2);
        return 2 + 2;
    }
    const unsigned hi = op >> 4, lo = op & 15;
    if (hi == 0) {
        if (lo == 1 || lo == 2 || lo == 5 || lo == 11) return 0;
        return 2;
    }
    if (hi == 1) {
        switch (op) {
        case 0x12: case 0x13: case 0x19: case 0x1d: return 1;
        case 0x14: case 0x15: case 0x18: case 0x1b: return 0;
        case 0x16: case 0x17: return 3;
        case 0x1a: case 0x1c: case 0x1e: case 0x1f: return 2;
        default: return 1;
        }
    }
    if (hi == 2) return 2;
    if (hi == 3) {
        if (op >= 0x30 && op <= 0x33) return 1 + indexed_len(b, 1);
        if (op == 0x34 || op == 0x35 || op == 0x36 || op == 0x37 || op == 0x3c) return 2;
        if (op == 0x39 || op == 0x3a || op == 0x3b || op == 0x3d || op == 0x3f) return 1;
        return 0;
    }
    if (hi == 4 || hi == 5) {
        if (lo == 1 || lo == 2 || lo == 5 || lo == 11 || lo == 14) return 0;
        return 1;
    }
    if (hi == 6) {
        if (lo == 1 || lo == 2 || lo == 5 || lo == 11) return 0;
        return 1 + indexed_len(b, 1);
    }
    if (hi == 7) {
        if (lo == 1 || lo == 2 || lo == 5 || lo == 11) return 0;
        return 3;
    }
    const unsigned mode = (op >> 4) & 3;
    const bool isb = op >= 0xc0;
    if ((lo == 7 || lo == 15) && mode == 0) return 0;
    if (lo == 13 && isb && mode == 0) return 0;
    if (lo == 4 || lo == 6 || lo == 10) {
        /* inherent accumulator operations in the 4x/5x pages only */
    }
    unsigned oplen;
    if (lo == 13 && !isb) {
        if (mode == 0) oplen = 1;                       /* BSR rel8 */
        else if (mode == 1) oplen = 1;                  /* JSR direct */
        else if (mode == 2) oplen = (unsigned)indexed_len(b, 1);
        else oplen = 2;
    } else if (mode == 0) {
        oplen = (lo == 3 || lo == 12 || lo == 14) ? 2u : 1u;
    } else if (mode == 1) {
        oplen = 1;
    } else if (mode == 2) {
        oplen = (unsigned)indexed_len(b, 1);
    } else {
        oplen = 2;
    }
    return 1 + (int)oplen;
}

static int m6809_length(uint8_t op) {
    uint8_t b[2] = { op, 0 };
    int n = decode_len(b);
    return n > 0 ? n : 1;
}

static int m6809_flow(const uint8_t *b, uint32_t pc, DpFlowInfo *f) {
    memset(f, 0, sizeof *f);
    f->kind = DP_FLOW_SEQ;
    f->fall = 1;
    f->target = -1;
    f->cond = -1;
    f->pair = DP_REG_PAIR_NONE;
    int len = decode_len(b);
    if (len <= 0) { f->kind = DP_FLOW_ILLEGAL; f->fall = 0; f->length = 1; return 1; }
    f->length = (uint8_t)len;
    unsigned op = b[0];
    if (op == 0x10 || op == 0x11) {
        unsigned o = b[1];
        if (o >= 0x21 && o <= 0x2f) {
            if (o != 0x21) {   // LBRN never branches
             f->kind = DP_FLOW_COND; f->cond = (int)(o & 15); f->target = (int32_t)(pc + len + (int16_t)(b[2] << 8 | b[3])); }
        } else if (o == 0x3f) {
            f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        }
        return len;
    }
    if (op >= 0x20 && op <= 0x2f) {
        if (op == 0x20) { f->kind = DP_FLOW_JUMP; f->fall = 0; f->target = (int32_t)(pc + 2 + (int8_t)b[1]); }
        else if (op != 0x21) {   // BRN never branches
            f->kind = DP_FLOW_COND; f->cond = (int)(op & 15); f->target = (int32_t)(pc + 2 + (int8_t)b[1]); }
        return len;
    }
    if (op == 0x8d) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        f->target = (int32_t)(pc + 2 + (int8_t)b[1]);
        return len;
    }
    if (op == 0x16) {
        f->kind = DP_FLOW_JUMP; f->fall = 0;
        f->target = (int32_t)(pc + 3 + (int16_t)(b[1] << 8 | b[2]));
        return len;
    }
    if (op == 0x17) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        f->target = (int32_t)(pc + 3 + (int16_t)(b[1] << 8 | b[2]));
        return len;
    }
    if (op == 0xbd) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        f->target = (int32_t)(b[1] << 8 | b[2]);
        return len;
    }
    if (op == 0xad) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        return len;
    }
    if (op == 0x9d) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        return len;
    }
    if (op == 0x7e) {
        f->kind = DP_FLOW_JUMP; f->fall = 0;
        f->target = (int32_t)(b[1] << 8 | b[2]);
        return len;
    }
    if (op == 0x6e || op == 0x0e) {
        f->kind = DP_FLOW_INDIRECT; f->fall = 0;
        return len;
    }
    if (op == 0x39 || op == 0x3b) {
        f->kind = DP_FLOW_RET; f->fall = 0;
        return len;
    }
    if ((op == 0x35 || op == 0x37) && len >= 2 && (b[1] & 0x80)) {
        f->kind = DP_FLOW_RET; f->fall = 0;
        return len;
    }
    if (op == 0x3f || ((op == 0x10 || op == 0x11) && b[1] == 0x3f)) {
        f->kind = DP_FLOW_CALL; f->call = 1; f->fall = 1;
        return len;
    }
    return len;
}

static int m6809_cond_of(uint8_t op) {
    if (op >= 0x20 && op <= 0x2f) return (int)(op & 15);
    return -1;
}

static uint8_t m6809_cond_flag(int cond) {
    (void)cond;
    return 0;
}

static int m6809_illegal(uint8_t op) {
    const uint8_t b[3] = { op, 0, 0 };
    return op != 0x10 && op != 0x11 && decode_len(b) == 0;   // a prefix needs its second byte
}

static int m6809_disasm(const uint8_t *rom, uint32_t rom_size, uint16_t addr, char *out, size_t outsz) {
    static const char *const branches[] = {"BRA", "BRN", "BHI", "BLS", "BCC", "BCS", "BNE", "BEQ",
        "BVC", "BVS", "BPL", "BMI", "BGE", "BLT", "BGT", "BLE"};
    if (addr >= rom_size) return 0;
    int n = decode_len(rom + addr);
    if (n <= 0 || (uint32_t)addr + (uint32_t)n > rom_size) return 0;
    unsigned op = rom[addr];
    if (op >= 0x20 && op <= 0x2f)
        snprintf(out, outsz, "%s $%04x", branches[op & 15], (unsigned)(addr + 2 + (int8_t)rom[addr + 1]) & 0xffffu);
    else if (op == 0x39) snprintf(out, outsz, "RTS");
    else if (n == 1) snprintf(out, outsz, "op%02x", op);
    else if (n == 2) snprintf(out, outsz, "op%02x %02x", op, rom[addr + 1]);
    else if (n == 3) snprintf(out, outsz, "op%02x %02x %02x", op, rom[addr + 1], rom[addr + 2]);
    else snprintf(out, outsz, "op%02x %02x %02x %02x", op, rom[addr + 1], rom[addr + 2], rom[addr + 3]);
    return n;
}

static const DpIsa isa = {
    .name = "m6809",
    .ptr_width = 2,
    .big_endian = 1,
    .length = m6809_length,
    .flow = m6809_flow,
    .cond_of = m6809_cond_of,
    .cond_flag = m6809_cond_flag,
    .illegal = m6809_illegal,
    .disasm = m6809_disasm,
    .sp_slot = 4, .sp_width = 2, .sp_addr_mask = 0xffffu,
};

const DpIsa *dp_isa_m6809(void) { return &isa; }
