// Saturn: what a differing byte of its captures means (VDP2 registers, clocks, SH-2 registers and known wait loops).
#include "desync/decode.h"
#include <string.h>
#include "regs_saturn.h"
typedef DsyBlk Blk;
typedef DsyRec Rec;
#define find dsy_find
#define ignored dp_dsy_ignored

static void explain_vdp2(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const struct { uint16_t at; const char *name; } regs[] = {
        { 0x000, "TVMD" }, { 0x004, "TVSTAT" }, { 0x008, "HCNT" }, { 0x00a, "VCNT" },
        { 0x00e, "RAMCTL" },
        { 0x020, "BGON" }, { 0x028, "CHCTLA" }, { 0x02a, "CHCTLB" },
        { 0x0e0, "SPCTL" }, { 0x0e4, "CRAOFA" }, { 0x0e6, "CRAOFB" }, { 0x0ec, "CCCTL" },
        { 0x110, "CLOFEN" }, { 0x112, "CLOFSL" },
        { 0x114, "COAR" }, { 0x116, "COAG" }, { 0x118, "COAB" },
        { 0x11a, "COBR" }, { 0x11c, "COBG" }, { 0x11e, "COBB" },
    };
    for (size_t i = 0; i < sizeof regs / sizeof regs[0]; ++i) {
        const unsigned at = regs[i].at;
        if (at + 1 >= a->len || at + 1 >= b->len) continue;
        if ((a->d[at] == b->d[at] || ignored(o, a->name, at)) &&
            (a->d[at + 1] == b->d[at + 1] || ignored(o, a->name, at + 1))) continue;
        const unsigned x = a->d[at] << 8 | a->d[at + 1];
        const unsigned y = b->d[at] << 8 | b->d[at + 1];
        fprintf(out, "    VDP2 %-6s A=%04x B=%04x\n", regs[i].name, x, y);
    }
}

static void explain_satclock(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const char *const fields[] = {
        "master cycles", "frame", "slave cycles", "video phase",
        "pending IRQ mask", "SMPC completion", "RTC next tick", "VDP1 draw end",
        "queued IRQ observations", "dropped IRQ observations",
    };
    if (a->len != sizeof fields / sizeof *fields * 8 || a->len != b->len) return;
    for (unsigned i = 0; i < sizeof fields / sizeof *fields; ++i) {
        uint64_t x = 0, y = 0;
        int differs = 0;
        for (unsigned j = 0; j < 8; ++j) {
            const unsigned k = i * 8 + j;
            x |= (uint64_t)a->d[k] << (8 * j);
            y |= (uint64_t)b->d[k] << (8 * j);
            if (a->d[k] != b->d[k] && !ignored(o, a->name, k)) differs = 1;
        }
        if (differs)
            fprintf(out, "    %s: A=%llu B=%llu\n", fields[i], (unsigned long long)x, (unsigned long long)y);
    }
}

static uint32_t sh2_word(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// Recognize MOV.L @(disp,Rn),R0 / AND #3,R0 / CMP/EQ #1,R0 / BT back.
// The frame sample can land anywhere in the four-instruction loop.
static void sh2_diagnose(FILE *out, const Rec *r, char side)
{
    const Blk *cpu = find(r, "sh2"), *ram = find(r, "wram");
    if (!cpu || cpu->len != 96 || !ram || ram->len != 0x100000) return;
    const uint32_t pc = sh2_word(cpu->d + 64);
    // A failed fetch can leave PC at the target or one word beyond it.
    const uint32_t pr = sh2_word(cpu->d + 68);
    const uint32_t call = pr - 4u - 0x06000000u;
    if ((pc == 0 || pc == 2) && !(pr & 1) && call <= ram->len - 4) {
        const uint8_t *op = ram->d + call;
        unsigned reg = op[0] & 15;
        if ((op[0] >> 4) == 4 && op[1] == 0x0b && !sh2_word(cpu->d + reg * 4)) {
            fprintf(out, "  %c frame %u SH-2 possible null call pc=%08x pr=%08x JSR @R%u at %08x R%u=00000000 delay=%02x%02x\n",
                    side, r->frame, pc, pr, reg, pr - 4u, reg, op[2], op[3]);
            // MOV #disp,R0 / MOV.L @(R0,Rm),Rn pairs ending in a delay-slot load.
            unsigned base = op[3] >> 4;
            if (reg && base && base != reg && op[2] < 16 && op[2] != base &&
                (op[3] & 15) == 14 && call >= 6 && op[-2] == 0xe0) {
                for (unsigned back = 6; back <= 18 && back <= call; back += 4) {
                    const uint8_t *load = op - back;
                    if (load[0] != 0xe0 || load[2] >= 16 || load[2] == base || load[3] != op[3]) break;
                    if (load[2] != reg) continue;
                    uint32_t addr = sh2_word(cpu->d + base * 4) + (uint32_t)(int8_t)load[1];
                    uint32_t off = addr - 0x06000000u;
                    if (!(off & 3) && off >= 4 && off <= ram->len - 4)
                        fprintf(out, "    possible R%u source at %08x via R%u slot=%08x value=%08x preceding=%08x\n",
                                reg, pr - back - 2, base, addr, sh2_word(ram->d + off), sh2_word(ram->d + off - 4));
                    break;
                }
            }
        }
    }
    // A stopped HLE Write leaves its BupDir on the caller's stack in high RAM.
    if (pc == 0x0007d708u) {
        const uint32_t dir = sh2_word(cpu->d + 20) - 0x06000000u;
        if (dir <= ram->len - 32) {
            const uint8_t *d = ram->d + dir;
            char name[12];
            for (unsigned i = 0; i < 11; ++i)
                name[i] = d[i] >= 32 && d[i] < 127 ? (char)d[i] : d[i] ? '?' : 0;
            name[11] = 0;
            fprintf(out, "  %c frame %u possible HLE BUP[4] Write name=%s bytes=%u data=%08x mode=%u pr=%08x\n",
                    side, r->frame, name, sh2_word(d + 28), sh2_word(cpu->d + 24),
                    sh2_word(cpu->d + 28), sh2_word(cpu->d + 68));
        }
        return;
    }
    for (unsigned back = 0; back <= 6; back += 2) {
        uint32_t at = pc - 0x06000000u - back;
        if (at > ram->len - 8) continue;
        const uint8_t *op = ram->d + at;
        if (*op != 0x50 || memcmp(op + 2, "\xc9\x03\x88\x01\x89\xfb", 6)) continue;
        uint32_t addr = sh2_word(cpu->d + 4 * (op[1] >> 4)) + 4 * (op[1] & 15);
        if (addr != 0xffffff8cu && addr != 0xffffff9cu) continue;
        fprintf(out, "  %c frame %u SH-2 pc=%08x polling CHCR%u (%08x) while DE=1 TE=0; check DMAOR.DME and channel enable order\n",
                side, r->frame, pc, (addr >> 4) & 1, addr);
        return;
    }
}

static void explain_sh2(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const char *const regs[] = {
        "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11",
        "r12", "r13", "r14", "r15", "pc", "pr", "sr", "gbr", "vbr", "mach", "macl",
    };
    if (a->len != 0x60 || b->len != 0x60) return;
    for (unsigned i = 0; i < sizeof regs / sizeof *regs; ++i) {
        uint32_t x = 0, y = 0;
        int differs = 0;
        for (unsigned j = 0; j < 4; ++j) {
            const unsigned k = i * 4 + j;
            x = x << 8 | a->d[k];
            y = y << 8 | b->d[k];
            if (a->d[k] != b->d[k] && !ignored(o, a->name, k)) differs = 1;
        }
        if (differs) fprintf(out, "    %s: A=%08x B=%08x\n", regs[i], x, y);
    }
}

static void saturn_block(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    if (!strcmp(a->name, "satclock")) explain_satclock(out, o, a, b);
    else if (!strcmp(a->name, "vdp2reg")) explain_vdp2(out, o, a, b);
    else if (!strcmp(a->name, "sh2") || !strcmp(a->name, "sh2s")) explain_sh2(out, o, a, b);
}

const DpDsyDecoder dp_decoder_saturn = {
    .platform = "saturn", .block = saturn_block, .record = sh2_diagnose,
    .has_wram = 1, .wram_base = 0x6000000, .types = g_sat_regs_txt,
};
