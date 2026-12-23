// SH-2 DpIsa closure hooks: literal-pool constants, PR/stack effects and switch tables.
#include "../src/core/dpmachine.h"
const struct DpIsa *dp_isa_sh2(void);
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint8_t mem[0x400];
static int rom_read(void *ctx, uint32_t a, uint8_t *v) { (void)ctx; if (a >= sizeof mem) return 0; *v = mem[a]; return 1; }
static uint8_t fetch(DpMachine *m, uint32_t a) { (void)m; return a < sizeof mem ? mem[a] : 0; }
static int64_t rom_index(DpMachine *m, uint32_t a) { (void)m; return a < sizeof mem ? (int64_t)a : -1; }
static void put16(uint32_t a, uint16_t v) { mem[a] = v >> 8; mem[a + 1] = (uint8_t)v; }
static void put32(uint32_t a, uint32_t v) { put16(a, v >> 16); put16(a + 2, (uint16_t)v); }

static void step(const DpIsa *isa, uint32_t pc, DpRegState *rs, const DpProvRom *rom)
{
    DpRegState out;
    isa->reg_effect(mem + pc, pc, rs, &out, rom);
    *rs = out;
}
static int known(const DpRegState *rs, unsigned r, uint32_t v) { return (rs->known[r] & 15) == 15 && rs->v[r] == v; }

int main(void)
{
    const DpIsa *isa = dp_isa_sh2();
    DpProvRom rom = { NULL, rom_read };
    DpRegState rs; memset(&rs, 0, sizeof rs);
    // mov.l @(disp,PC),R1 at 0x100: literal at ((0x100+4)&~3)+2*4 = 0x10C
    put16(0x100, 0xD102); put32(0x10C, 0x06004000);
    step(isa, 0x100, &rs, &rom);
    CHECK(known(&rs, 1, 0x06004000), "mov.l literal");
    put16(0x102, 0x7110); step(isa, 0x102, &rs, &rom);                       // add #16,R1
    CHECK(known(&rs, 1, 0x06004010), "add imm");
    put16(0x104, 0x6213); step(isa, 0x104, &rs, &rom);                       // mov R1,R2
    CHECK(known(&rs, 2, 0x06004010), "mov rm,rn");
    put16(0x106, 0xE3FE); step(isa, 0x106, &rs, &rom);                       // mov #-2,R3
    CHECK(known(&rs, 3, 0xFFFFFFFEu), "mov imm sign extend");
    put16(0x108, 0x6322); step(isa, 0x108, &rs, &rom);                       // mov.l @R2,R3 -> unknown
    CHECK(!(rs.known[3] & 15), "load kills");
    put16(0x110, 0x4F22); step(isa, 0x110, &rs, &rom);                       // sts.l PR,@-R15
    CHECK(!(rs.known[15] & 15) , "sp unknown stays unknown");
    // jsr @R1 at 0x120 with delay slot mov #1,R4: PR = pc+4, R0-R7 clobbered except the delay slot is applied first
    put16(0x120, 0x410B); put16(0x122, 0xE401);
    rs.v[0] = 5; rs.known[0] = 15; rs.v[8] = 9; rs.known[8] = 15;
    step(isa, 0x120, &rs, &rom);
    CHECK(!(rs.known[4] & 15) && !(rs.known[DP_SH2R_PR] & 15), "jsr drops argument registers and the stale PR");
    CHECK(!(rs.known[0] & 15) && known(&rs, 8, 9), "call clobbers scratch only");
    // mova @(2,PC),R0 at 0x130 -> ((0x130+4)&~3)+8 = 0x13C
    put16(0x130, 0xC702); step(isa, 0x130, &rs, &rom);
    CHECK(known(&rs, 0, 0x13C), "mova");

    // switch: mov #3,R5 ; cmp/hi R5,R4 ; bt ; mova table,R0 ; mov.l @(R0,R4),R1 ; jmp @R1
    DpMachine m; memset(&m, 0, sizeof m); m.fetch = fetch; m.rom_index = rom_index;
    put16(0x200, 0xE503); put16(0x202, 0x3456); put16(0x204, 0x8B10);
    put16(0x206, 0xC702);                                                    // mova -> ((0x206+4)&~3)+8 = 0x210
    put16(0x208, 0x0E4E);                                                    // mov.l @(R0,R4),R1? encoded 0x014E style
    put16(0x208, 0x014E); put16(0x20A, 0x412B); put16(0x20C, 0x0009);
    put32(0x210, 0x300); put32(0x214, 0x302); put32(0x218, 0x304); put32(0x21C, 0x306);
    for (uint32_t a = 0x300; a < 0x310; a += 2) put16(a, 0x0009);            // nop landing pads
    DpCodeTable ct; uint32_t lp;
    CHECK(isa->code_table(&m, 0x20A, mem + 0x20A, &ct, &lp), "code_table jmp");
    CHECK(ct.base == 0x210 && ct.stride == 4 && ct.count == 4, "table shape base=%x stride=%u count=%u", ct.base, ct.stride, ct.count);
    DpCodeTable none;
    put16(0x230, 0x412B);
    CHECK(!isa->code_table(&m, 0x230, mem + 0x230, &none, &lp), "bare jmp is not a table");

    // routine heads: after `rts ; nop`, after a literal pool, by a pointer word; a push inside a run and random data are not heads
    memset(mem, 0xFF, 0x80);
    put16(0x00, 0x000B); put16(0x02, 0x0009);
    put16(0x04, 0x2FE6); put16(0x06, 0x4F22); put16(0x08, 0x000B); put16(0x0A, 0x0009);
    put32(0x0C, 0x06004014); put32(0x10, 0x05F80000);
    put16(0x14, 0x4F22); put16(0x16, 0x000B); put16(0x18, 0x0009); put16(0x1A, 0x0009);
    put32(0x1C, 0x06004024); put16(0x20, 0xAFFE); put16(0x22, 0x0009);
    put16(0x24, 0xE001); put16(0x26, 0x000B); put16(0x28, 0x0009);
    put32(0x30, 0x06004030);                                                 // names itself: not after the end of a routine
    uint32_t roots[16];
    const size_t nr = isa->static_roots(mem, 0x40, 0x06004000, roots, 16);
    int head4 = 0, head14 = 0, head24 = 0, other = 0;
    for (size_t i = 0; i < nr; i++) {
        if (roots[i] == 0x06004004) head4 = 1;
        else if (roots[i] == 0x06004014) head14 = 1;
        else if (roots[i] == 0x06004024) head24 = 1;
        else { other = 1; printf("unexpected head %08x\n", (unsigned)roots[i]); }
    }
    CHECK(head4 && head14 && head24 && !other, "static roots: %d %d %d", head4, head14, head24);

    if (!fails) printf("ok\n");
    return fails != 0;
}
