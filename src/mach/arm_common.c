// arm_common.c: what every ARMv4T machine shares (GP32, GBA).
#include <stdlib.h>
#include <string.h>

#include "../core/dpmachine.h"
#include "../platform/platform.h"

// force the negation of an ARM condition by editing the flags
int dp_arm_invert_condition(uint32_t *cpsr, int cond) {
    const uint32_t N = 1u << 31, Z = 1u << 30, C = 1u << 29, V = 1u << 28;
    uint32_t f = *cpsr;
    int n = !!(f & N), z = !!(f & Z), cy = !!(f & C), v = !!(f & V);
    switch (cond) {
    case 0: case 1: f ^= Z; break;
    case 2: case 3: f ^= C; break;
    case 4: case 5: case 10: case 11: f ^= N; break;
    case 6: case 7: f ^= V; break;
    case 8: case 9: if (cy && !z) f &= ~C; else f = (f | C) & ~Z; break;
    case 12: case 13: if (!z && n == v) f |= Z; else f = (f & ~(Z | N)) | (v ? N : 0); break;
    default: return 0;
    }
    *cpsr = f;
    return 1;
}

// whether an instruction can read a port: a single load with a base register that can hold an I/O address
int dp_arm_may_load(const uint8_t *b, uint32_t thumb) {
    if (thumb) {
        unsigned op = b[0] | b[1] << 8, top = op >> 11;
        return top == 0x0b || top == 0x0d || top == 0x0f || top == 0x11 || (op >> 9) == 0x2b;
    }
    uint32_t op = b[0] | b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    int single = (op & 0x0c100000u) == 0x04100000u, half = (op & 0x0e100090u) == 0x00100090u;
    return (single || half) && (op >> 16 & 15u) < 13u;
}

// The address a single load reads, before it runs.  0: not a single load.
int dp_arm_load_address(const uint8_t *b, uint32_t thumb, const uint32_t *r, uint32_t cpsr, uint32_t *address) {
    if (!dp_arm_may_load(b, thumb)) return 0;
    if (thumb) {
        unsigned op = b[0] | b[1] << 8, n = op >> 6 & 31, base = r[op >> 3 & 7];
        switch (op >> 12) {
        case 5: *address = base + r[op >> 6 & 7]; return 1;
        case 6: *address = base + 4 * n; return 1;
        case 7: *address = base + n; return 1;
        default: *address = base + 2 * n; return 1;
        }
    }
    uint32_t op = b[0] | b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24, offset;
    if (op & 0x04000000u) {
        offset = op & 0xfff;
        if (op & 0x02000000u) {
            uint32_t v = r[op & 15];
            unsigned n = op >> 7 & 31;
            switch (op >> 5 & 3) {
            case 0: offset = v << n; break;
            case 1: offset = n ? v >> n : 0; break;
            case 2: offset = (uint32_t)((int32_t)v >> (n ? n : 31)); break;
            default: offset = n ? v >> n | v << (32 - n) : (cpsr >> 29 & 1) << 31 | v >> 1; break;
            }
        }
    } else offset = op & 0x00400000u ? (op >> 4 & 0xf0) | (op & 15) : r[op & 15];
    *address = r[op >> 16 & 15];
    if (op & 0x01000000u) *address += op & 0x00800000u ? offset : 0u - offset;
    return 1;
}

// Static register references: a linear sweep of the image, in ARM then in Thumb,
// following the constants loaded in the low registers until the next return or
// unconditional branch.  An address counts when a literal holds it or a load or
// store reaches it from a known base.  Candidates only: nothing says the code runs.
static uint32_t word_at(const uint8_t *image, size_t size, size_t at) {
    uint32_t v = 0;
    if (at + 4 <= size) memcpy(&v, image + at, 4);
    return v;
}

static void note_ref(const DpPlatform *p, uint8_t *refs, uint32_t address) {
    int i = p->find(address);
    if (i >= 0) refs[i] = 1;
}

static uint32_t rotated_imm(uint32_t op) {
    unsigned r = (op >> 7) & 30u;
    uint32_t v = op & 255u;
    return r ? v >> r | v << (32 - r) : v;
}

static void arm_refs(const DpPlatform *p, uint8_t *refs, const uint8_t *image, size_t size) {
    uint32_t value[16];
    unsigned known = 0;
    for (size_t at = 0; at + 4 <= size; at += 4) {
        uint32_t op = word_at(image, size, at);
        if (op >> 28 == 15u) { known = 0; continue; }
        unsigned rn = (op >> 16) & 15u, rd = (op >> 12) & 15u;
        if ((op & 0x0f7f0000u) == 0x051f0000u) {   // ldr rd, [pc, #imm]
            size_t literal = op & 0x00800000u ? at + 8 + (op & 0xfffu) : at + 8 - (op & 0xfffu);
            if (literal + 4 <= size) {
                value[rd] = word_at(image, size, literal);
                known |= 1u << rd;
                note_ref(p, refs, value[rd]);
            } else known &= ~(1u << rd);
        } else if ((op & 0x0e000000u) == 0x04000000u) {   // ldr, str with an immediate offset
            if (known & 1u << rn) {
                uint32_t offset = op & 0xfffu, base = value[rn];
                uint32_t moved = op & 0x00800000u ? base + offset : base - offset;
                int pre = (op >> 24) & 1u;
                note_ref(p, refs, pre ? moved : base);
                if (!pre || (op & 0x00200000u)) value[rn] = moved;
            }
            if (op & 0x00100000u) known &= ~(1u << rd);
        } else if ((op & 0x0e400090u) == 0x00400090u && (op & 0x60u)) {   // halfword, signed byte, immediate
            if ((known & 1u << rn) && (op & 0x01000000u)) {
                uint32_t offset = (op >> 4 & 0xf0u) | (op & 15u);
                note_ref(p, refs, op & 0x00800000u ? value[rn] + offset : value[rn] - offset);
            }
            if (op & 0x00100000u) known &= ~(1u << rd);
        } else if ((op & 0x0e000000u) == 0x02000000u) {   // data processing, immediate
            unsigned code = (op >> 21) & 15u;
            uint32_t imm = rotated_imm(op);
            if (code == 13u) { value[rd] = imm; known |= 1u << rd; }
            else if ((code == 4u || code == 2u || code == 12u) && (known & 1u << rn)) {
                value[rd] = code == 4u ? value[rn] + imm : code == 2u ? value[rn] - imm : value[rn] | imm;
                known |= 1u << rd;
            } else if (code < 8u || code > 11u) known &= ~(1u << rd);
        } else if ((op & 0x0c000000u) == 0) {
            known &= ~(1u << rd);
        } else if ((op & 0x0e000000u) == 0x08000000u) {   // block transfer
            if (op & 0x00100000u) known &= ~(op & 0xffffu);
            if (op & 0x00200000u) known &= ~(1u << rn);
            if ((op & 0xf0108000u) == 0xe0108000u) known = 0;
        } else if ((op & 0x0f000000u) == 0x0b000000u) {
            known &= ~0x500fu;   // a call clobbers r0-r3, ip, lr
        } else if ((op & 0xff000000u) == 0xea000000u) {
            known = 0;
        }
        if (op == 0xe12fff1eu || op == 0xe1a0f00eu) known = 0;
    }
}

static void thumb_refs(const DpPlatform *p, uint8_t *refs, const uint8_t *image, size_t size) {
    uint32_t value[8];
    unsigned known = 0;
    for (size_t at = 0; at + 2 <= size; at += 2) {
        uint16_t op = (uint16_t)(image[at] | image[at + 1] << 8);
        unsigned low = op & 7u, base = (op >> 3) & 7u, high = (op >> 8) & 7u, imm5 = (op >> 6) & 31u;
        if ((op & 0xf800u) == 0x4800u) {
            size_t literal = ((at + 4) & ~(size_t)3) + (op & 255u) * 4u;
            if (literal + 4 <= size) {
                value[high] = word_at(image, size, literal);
                known |= 1u << high;
                note_ref(p, refs, value[high]);
            } else known &= ~(1u << high);
        } else if (op >= 0x6000u && op < 0x9000u) {
            unsigned scale = op < 0x7000u ? 4u : op < 0x8000u ? 1u : 2u;
            if (known & 1u << base) note_ref(p, refs, value[base] + imm5 * scale);
            if (op & 0x0800u) known &= ~(1u << low);
        } else if ((op & 0xf800u) == 0x3000u) {
            value[high] += op & 255u;
        } else if ((op & 0xf800u) == 0x2000u) {
            value[high] = op & 255u;
            known |= 1u << high;
        } else if ((op & 0xff00u) == 0x4700u || (op & 0xff00u) == 0xbd00u || (op & 0xf800u) == 0xe000u) {
            known = 0;
        } else if ((op & 0xf800u) == 0xf800u) {
            known &= ~15u;
        } else if (op < 0x6000u) {
            known &= ~(1u << (op >= 0x2000u && op < 0x4000u ? high : low));
        }
    }
}

void dp_arm_report_refs(const DpPlatform *p, const uint8_t *image, size_t size, FILE *out, const uint64_t *reads, const uint64_t *writes) {
    uint8_t *refs = calloc((size_t)p->io_reg_count, 1);
    if (!refs || !image) { free(refs); return; }
    arm_refs(p, refs, image, size);
    thumb_refs(p, refs, image, size);
    int referenced = 0, only = 0, either = 0;
    for (int i = 0; i < p->io_reg_count; i++) {
        int touched = reads[i] || writes[i];
        referenced += refs[i];
        only += refs[i] && !touched;
        either += refs[i] || touched;
    }
    fprintf(out, "%s: static register references: %d of %d entries referenced by the image, %d of them never touched at run time; %d covered by one or the other\n",
            p->name, referenced, p->io_reg_count, only, either);
    for (int pass = 0; pass < 2; pass++) {
        int n = 0;
        for (int i = 0; i < p->io_reg_count; i++) {
            if (reads[i] || writes[i] || refs[i] == (pass != 0)) continue;
            if (!n++) fprintf(out, "%s: %s:", p->name, pass ? "neither touched nor referenced" : "referenced, never touched");
            fprintf(out, " %s", p->io_regs[i].name);
        }
        if (n) fputc('\n', out);
    }
    free(refs);
}
