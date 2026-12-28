// Saturn fidelity cases written from the Sega documents: SH7604 hardware manual (address error saved PC, input
// capture register), SCU User's Manual and SCU Final Specs ST-210 (DMA update bits, timer start factors, A-bus DMA
// reads, DSP DMA word count).  Run with a case name; without one, every case runs.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_scudsp.h"
#include "saturn_hle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SCU 0x25fe0000u
static int fail;

static void check(uint32_t got, uint32_t want, const char *what)
{
    if (got != want) { printf("FAIL: %s: %08x, expected %08x\n", what, got, want); fail = 1; }
}

static void p32(Saturn *s, uint32_t a, uint32_t v) { for (unsigned i = 0; i < 4; i++) saturn_poke(s, a + i, (uint8_t)(v >> (24 - 8 * i))); }
static uint32_t g32(Saturn *s, uint32_t a)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; i++) v = v << 8 | saturn_peek(s, a + i);
    return v;
}
static uint32_t g16(Saturn *s, uint32_t a) { return (uint32_t)saturn_peek(s, a) << 8 | saturn_peek(s, a + 1); }

static void code(Saturn *s, uint32_t at, const uint16_t *op, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        saturn_poke(s, at + 2 * i, (uint8_t)(op[i] >> 8));
        saturn_poke(s, at + 2 * i + 1, (uint8_t)op[i]);
    }
}

// SH7604 manual 4.3.2: the saved PC is the address of the instruction that follows the last one executed.
static void address_error(Saturn *s)
{
    static const uint16_t straight[] = { 0x6212 /* mov.l @r1,r2 */, 0x0009, 0x0009 };
    static const uint16_t handler[] = { 0x0009, 0x0009 };
    for (int delay = 0; delay < 2; delay++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        static const uint16_t slot[] = { 0xa006 /* bra 0x06004010 */, 0x6212, 0x0009 };
        code(s, 0x06004000u, delay ? slot : straight, 3);
        code(s, 0x06004010u, handler, 2);
        code(s, 0x06004100u, handler, 2);
        p32(s, 0x06000024u, 0x06004100u);                  // vector 9
        DP_SAT_CPU_M(&s->state).vbr = 0x06000000u;
        DP_SAT_CPU_M(&s->state).r[1] = 0x06010001u;
        DP_SAT_CPU_M(&s->state).sr = 0;
        for (int i = 0; i < 3 && (DP_SAT_CPU_M(&s->state).pc & ~0xfu) != 0x06004100u; i++) saturn_step(s);
        check(g32(s, 0x06008000u - 8), delay ? 0x06004010u : 0x06004002u,
              delay ? "address error in a delay slot saves the branch target" : "address error saves the next instruction");
        // SH7604 manual 4.1.2: an address error leaves I3-I0 as they are.
        check(DP_SAT_CPU_M(&s->state).sr & 0xf0u, 0u, "address error leaves the interrupt mask");
    }
}

// SH7604 manual 11.2.3: an input capture copies FRC into ICR (H'FFFFFE18) and sets ICF.
static void input_capture(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, 0xfffffe12u, 0x12); saturn_poke(s, 0xfffffe13u, 0x34);
    saturn_ici(s, 0);
    check(g16(s, 0xfffffe18u), 0x1234, "master ICR holds the captured FRC");
    check(saturn_peek(s, 0xfffffe11u) & 0x80u, 0x80, "master ICF");
    s->state.sh2[1].onchip[0x12] = 0xab; s->state.sh2[1].onchip[0x13] = 0xcd;
    saturn_ici(s, 1);
    check((uint32_t)s->state.sh2[1].onchip[0x18] << 8 | s->state.sh2[1].onchip[0x19], 0xabcd, "slave ICR holds the captured FRC");
}

// Runs `op` at 0x06004000 with R1 and R2 loaded, vectors in work RAM, handlers filled with NOP.
static void run_store(Saturn *s, uint16_t op, uint32_t r1, uint32_t r2)
{
    const uint16_t prog[] = { op, 0x0009 };
    code(s, 0x06004000u, prog, 2);
    DP_SAT_CPU_M(&s->state).pc = 0x06004000u;
    DP_SAT_CPU_M(&s->state).r[1] = r1;
    DP_SAT_CPU_M(&s->state).r[2] = r2;
    saturn_step(s);
}

// SH7604 manual 4.3.1, 4.5.3, 4.5.4 and table 4.11: general illegal instruction (vector 4, its own address saved), illegal
// slot instruction (vector 6, the branch destination saved), instruction fetch from an odd address (vector 9).
static void exceptions(Saturn *s)
{
    static const struct { uint16_t op[2]; uint32_t vector, saved; const char *what; } cases[] = {
        { { 0x0000, 0x0009 }, 4, 0x06004000u, "general illegal instruction" },
        { { 0xa006 /* bra 0x06004010 */, 0x0000 }, 6, 0x06004010u, "undefined code in a delay slot" },
        { { 0xa006, 0xa006 }, 6, 0x06004010u, "branch in a delay slot" },
        { { 0x412b /* jmp @r1 */, 0x0009 }, 9, 0x06004021u, "fetch from an odd address" },
    };
    static const uint16_t handler[] = { 0x0009, 0x0009 };
    for (unsigned i = 0; i < 4; i++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        code(s, 0x06004000u, cases[i].op, 2);
        code(s, 0x06004100u, handler, 2);
        p32(s, 0x06000000u + 4u * cases[i].vector, 0x06004100u);
        DP_SAT_CPU_M(&s->state).vbr = 0x06000000u;
        DP_SAT_CPU_M(&s->state).r[1] = 0x06004021u;
        DP_SAT_CPU_M(&s->state).sr = 0;
        for (int k = 0; k < 3 && (DP_SAT_CPU_M(&s->state).pc & ~0xfu) != 0x06004100u; k++) saturn_step(s);
        check(DP_SAT_CPU_M(&s->state).pc & ~0xfu, 0x06004100u, cases[i].what);
        check(g32(s, 0x06008000u - 8), cases[i].saved, cases[i].what);
    }
    // Exploration asks for a stop instead: a forced path that runs into data ends there.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    code(s, 0x06004000u, cases[0].op, 2);
    s->stop_on_fault = 1;
    check((uint32_t)saturn_step(s), 0u, "exploration stops on an illegal instruction");
    check(DP_SAT_CPU_M(&s->state).stop, SATURN_ILLEGAL, "the stop is reported");
    s->stop_on_fault = 0;
}

// SH7604 manual 11.2.5: ICF, OCFA, OCFB and OVF can only be cleared by software, never set; CCLRA is read and written.
static void ftcsr_write(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, 0xfffffe11u, 0);
    run_store(s, 0x2120 /* mov.b r2,@r1 */, 0xfffffe11u, 0x8fu);
    check(saturn_peek(s, 0xfffffe11u), 0x01u, "writing 1 sets CCLRA and no flag");
    saturn_poke(s, 0xfffffe11u, 0x8e);
    run_store(s, 0x2120, 0xfffffe11u, 0x80u);
    check(saturn_peek(s, 0xfffffe11u), 0x80u, "writing 0 clears a flag, writing 1 keeps it");
}

// SH7604 manual 11.2.4 / 11.2.7: OCRA and OCRB share H'FFFFFE14, TOCR.OCRS selects which one is read and written.
static void ocr_read(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    run_store(s, 0x2121 /* mov.w r2,@r1 */, 0xfffffe14u, 0x1234u);
    run_store(s, 0x2120, 0xfffffe17u, 0xf0u);                       // OCRS = 1: OCRB
    check(g16(s, 0xfffffe14u), 0xffffu, "OCRB is read when OCRS is set");
    run_store(s, 0x2121, 0xfffffe14u, 0x5678u);
    run_store(s, 0x2120, 0xfffffe17u, 0xe0u);
    check(g16(s, 0xfffffe14u), 0x1234u, "OCRA is read back");
    run_store(s, 0x2120, 0xfffffe17u, 0xf0u);
    check(g16(s, 0xfffffe14u), 0x5678u, "OCRB is read back");
}

// SH7604 manual 5.2.5, 5.3.1 and 10.2.3: with DVCR.OVFIE an overflow raises the DIVU interrupt, level IPRA 15-12, vector
// VCRDIV.
static void divu_interrupt(Saturn *s)
{
    static const uint16_t handler[] = { 0x0009, 0x0009 };
    for (unsigned enabled = 0; enabled < 2; enabled++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        code(s, 0x06004100u, handler, 2);
        p32(s, 0x06000000u + 4u * 0x60u, 0x06004100u);
        for (unsigned k = 0; k < 16; k++) code(s, 0x06004000u + 2 * k, handler, 1);
        DP_SAT_CPU_M(&s->state).vbr = 0x06000000u;
        DP_SAT_CPU_M(&s->state).sr = 0;
        saturn_poke(s, 0xfffffee2u, 0xf0);                          // IPRA: DIVU level 15
        p32(s, 0xffffff0cu, 0x60);                                  // VCRDIV
        p32(s, 0xffffff00u, 0);                                     // DVSR = 0
        p32(s, 0xffffff08u, enabled ? 2u : 0u);                     // DVCR.OVFIE
        run_store(s, 0x2122 /* mov.l r2,@r1 */, 0xffffff04u, 100u); // DVDNT: division by zero
        for (int k = 0; k < 8 && (DP_SAT_CPU_M(&s->state).pc & ~0xfu) != 0x06004100u; k++) saturn_step(s);
        check((DP_SAT_CPU_M(&s->state).pc & ~0xfu) == 0x06004100u, enabled, "DIVU overflow interrupt follows OVFIE");
    }
}

static void dma_setup(Saturn *s, uint32_t src, uint32_t dst, uint32_t count, uint32_t add, uint32_t mode)
{
    p32(s, SCU + 0x00, src);
    p32(s, SCU + 0x04, dst);
    p32(s, SCU + 0x08, count);
    p32(s, SCU + 0x0c, add);
    p32(s, SCU + 0x14, mode);
}
static void dma_enable(Saturn *s, uint32_t value)
{
    p32(s, SCU + 0x10, value);
    saturn_mmio_write(s, SCU + 0x10, 4, 0, value);
}

// SCU manual 2.1 (figure 2.7) and 3.2: DxRUP / DxWUP keep the address reached for the next start.
static void dma_update(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    p32(s, 0x06007000u, 0x11111111u); p32(s, 0x06007004u, 0x22222222u);
    dma_setup(s, 0x06007000u, 0x06006000u, 4, 0x102, 0x00010107u);   // RUP, WUP, start by write
    dma_enable(s, 0x101);
    check(g32(s, SCU + 0x00), 0x06007004u, "D0R after a transfer with RUP");
    check(g32(s, SCU + 0x04), 0x06006004u, "D0W after a transfer with WUP");
    dma_enable(s, 0x101);
    check(g32(s, 0x06006004u), 0x22222222u, "second start continues both areas");

    dma_setup(s, 0x06007000u, 0x06006000u, 4, 0x102, 7);             // save mode
    dma_enable(s, 0x101);
    check(g32(s, SCU + 0x00), 0x06007000u, "D0R kept without RUP");
    check(g32(s, SCU + 0x04), 0x06006000u, "D0W kept without WUP");

    // Indirect: the table pointer (DxW) moves past the last entry when DxWUP is set (table layout: ST-210 No. 25).
    p32(s, 0x06005000u, 4); p32(s, 0x06005004u, 0x06006100u); p32(s, 0x06005008u, 0x06007000u | 0x80000000u);
    dma_setup(s, 0, 0x06005000u, 0, 0x102, (1u << 24) | 0x100u | 7u);
    dma_enable(s, 0x101);
    check(g32(s, 0x06006100u), 0x11111111u, "indirect transfer");
    check(g32(s, SCU + 0x04), 0x0600500cu, "D0W after an indirect transfer with WUP");
}

// ST-210 No. 21: start factors 011 (timer 0) and 100 (timer 1).
static void dma_timer_factor(Saturn *s)
{
    for (unsigned factor = 3; factor <= 4; factor++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        p32(s, 0x06007000u, 0xcafe0000u + factor);
        p32(s, SCU + 0x90, 5);                                       // T0C
        p32(s, SCU + 0x98, 1);                                       // T1MD: timers on, every line
        dma_setup(s, 0x06007000u, 0x06006000u, 4, 0x102, factor);
        p32(s, SCU + 0x10, 0x100);                                   // D0EN only: the factor starts it
        saturn_devices_tick(s, 10 * saturn_line_cycles(s));
        check(g32(s, 0x06006000u), 0xcafe0000u + factor, factor == 3 ? "DMA on timer 0" : "DMA on timer 1");
    }
}

// ST-210 No. 1 and ST-TECH-47 7: SCU DMA reads the extension RAM cartridge (A-bus) but never writes the A-bus.
static void dma_abus(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->cart_ram_enabled = 1;
    p32(s, 0x02400000u, 0x5a5a1234u);                              // peek/poke take physical addresses
    dma_setup(s, 0x22400000u, 0x06006000u, 4, 0x102, 7);
    dma_enable(s, 0x101);
    check(g32(s, 0x06006000u), 0x5a5a1234u, "DMA from the RAM cartridge");
    check(s->state.dma_unsupported, 0, "cartridge read accepted");
    p32(s, 0x06007000u, 0x01020304u);
    dma_setup(s, 0x06007000u, 0x22400000u, 4, 0x102, 7);
    dma_enable(s, 0x101);
    check(g32(s, 0x02400000u), 0x5a5a1234u, "the cartridge is not written by SCU DMA");
}

// SCU DSP DMA: the 8-bit word counter counts 0 as 256 words.
// SCU manual 3.1: the B bus reaches $5A00000-$5FDFFFF, the VDP2 registers included, for the DSP DMA too.
static void dsp_dma_vdp2(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.scu_dsp.data[0][0] = 0x12345678u;
    s->state.scu_dsp.wao = 0x05f800acu >> 2;
    saturn_scudsp_write(s, 0x05fe0084u, 4, 0xc0009001u);            // DMA MC0,D0,#1 with a 2-byte step
    saturn_scudsp_write(s, 0x05fe0084u, 4, 0xf0000000u);
    saturn_scudsp_write(s, 0x05fe0080u, 4, (1u << 16) | (1u << 15));
    saturn_scudsp_tick(s, 64);
    check(g32(s, 0x05f800acu), 0x12345678u, "DSP DMA writes the VDP2 registers");
}

// SCU manual 2.1, indirect mode: the table ends at its end code, not after a fixed number of entries.
static void dma_long_table(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    for (unsigned i = 0; i < 300; i++) {
        p32(s, 0x06007000u + 4 * i, i);
        p32(s, 0x06010000u + 12 * i, 4);
        p32(s, 0x06010000u + 12 * i + 4, 0x06009000u + 4 * i);
        p32(s, 0x06010000u + 12 * i + 8, (0x06007000u + 4 * i) | (i == 299 ? 0x80000000u : 0));
    }
    p32(s, SCU + 0x04, 0x06010000u);
    p32(s, SCU + 0x0c, 0x102);
    p32(s, SCU + 0x14, 0x01000007u);
    dma_enable(s, 0x101);
    check(g32(s, 0x06009000u + 4 * 299), 299u, "entry 300 of an indirect table is transferred");
}

// ST-169 2.3, NMIREQ (command $18): the SMPC sends an NMI to the master SH-2 (vector 11).
static void nmi_request(Saturn *s)
{
    static const uint16_t handler[] = { 0x0009, 0x0009 };
    saturn_reset(s, 0x06004000u, 0x06008000u);
    for (unsigned k = 0; k < 2000; k++) code(s, 0x06004000u + 2 * k, handler, 1);
    code(s, 0x06005100u, handler, 2);
    p32(s, 0x06000000u + 4u * 11u, 0x06005100u);
    DP_SAT_CPU_M(&s->state).vbr = 0x06000000u;
    saturn_mmio_write(s, SATURN_SMPC + 0x1f, 1, 0, 0x18);
    for (int k = 0; k < 1000 && (DP_SAT_CPU_M(&s->state).pc & ~0xfu) != 0x06005100u; k++) saturn_step(s);
    check(DP_SAT_CPU_M(&s->state).pc & ~0xfu, 0x06005100u, "NMIREQ reaches the NMI vector");
}

// ST-169 2.3 command NO. 8 ($0D): SYSRES resets the entire system after 100 ms or more, restarts the SH-2 at the
// power-on vector (here the BIOS reset vector) and retains only the battery-backed RAM.
static void sysres_run(Saturn *s)
{
    const uint32_t frame = saturn_frame_cycles(s);
    const uint32_t lines = saturn_frame_lines(s);
    for (uint32_t line = 0; line < 6u * lines; line++) {
        saturn_devices_tick(s, saturn_line_cycles(s));
        if (line + 1u < 6u * lines) check(DP_SAT_CPU_M(&s->state).pc, 0x06004000u, "SYSRES waits 100 ms before resetting");
    }
    (void)frame;
}

static void sysres(Saturn *s)
{
    static uint8_t bios[0x800];
    memset(bios, 0, sizeof bios);
    bios[0] = 0x00; bios[1] = 0x00; bios[2] = 0x12; bios[3] = 0x34;
    bios[4] = 0x06; bios[5] = 0x00; bios[6] = 0x10; bios[7] = 0x00;
    s->bios = bios; s->bios_size = sizeof bios;
    saturn_reset(s, 0x06004000u, 0x06008000u);
    DP_SAT_CPU_M(&s->state).pc = 0x06004000u;
    DP_SAT_CPU_M(&s->state).r[15] = 0x06008000u;
    saturn_poke(s, 0x06050000u, 0x5a);
    s->state.backup[0x801] = 0x5a;
    s->state.vdp2_regs[1] = 0x34;
    saturn_mmio_write(s, SATURN_SMPC + 0x1f, 1, 0, 0x0d);
    check(s->state.smpc_done - s->state.cycles, 2695224u, "SYSRES schedules 100 ms (400000 SMPC clocks)");
    sysres_run(s);
    check(DP_SAT_CPU_M(&s->state).pc, 0x1234u, "SYSRES restarts at the power-on vector");
    check(DP_SAT_CPU_M(&s->state).r[15], 0x06001000u, "SYSRES reloads the reset stack pointer");
    check(saturn_peek(s, 0x06050000u), 0u, "SYSRES clears work RAM");
    check(s->state.backup[0x801], 0x5au, "SYSRES keeps the battery-backed RAM");
    check(s->state.vdp2_regs[1], 0u, "SYSRES resets the video registers");
    s->bios = NULL; s->bios_size = 0;
    // HLE path: the console boots again with its services seeded and no work RAM of the old program.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_hle_seed(s, NULL);
    saturn_poke(s, 0x06050000u, 0x5a);
    s->state.backup[0x801] = 0xa5;
    saturn_mmio_write(s, SATURN_SMPC + 0x1f, 1, 0, 0x0d);
    sysres_run(s);
    check(saturn_hle_active(s), 1u, "SYSRES reseeds the HLE BIOS");
    check(saturn_peek(s, 0x06050000u), 0u, "SYSRES HLE clears the old work RAM");
    check(s->state.backup[0x801], 0xa5u, "SYSRES HLE keeps the battery-backed RAM");
}

// SCU User's Manual 2.2, figure 2.12 and ST-210 No. 30: Timer 0 is cleared by V-Blank-OUT and increments on
// H-Blank-IN; T0C 1..263 selects the line (T0C=1 the HBlank before the first effective line, 5 five lines later,
// 0 the V-Blank-OUT timing, >263 never).  ST-097 2.2, figures 2.13-2.14 and ST-210 No. 31: Timer 1 reloads T1S at
// H-Blank when stopped and counts down at about 7 MHz (one count per four master clocks; 0 means 512).
static void scu_timers(Saturn *s)
{
    const unsigned lc = saturn_line_cycles(s);
    for (unsigned t0c = 1; t0c <= 2; t0c++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_devices_tick(s, saturn_frame_cycles(s));
        DP_SAT_IRQ_PENDING_M(&s->state) = 0;
        p32(s, SCU + 0x90, t0c == 1 ? 1u : 5u);
        unsigned line = 0;
        while (line < saturn_frame_lines(s) && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 3))) {
            saturn_devices_tick(s, lc); line++;
        }
        check(line, 8u + 4u * (t0c - 1u), t0c == 1 ? "Timer 0 T0C=1 at the first effective line" : "Timer 0 T0C=5 four lines later");
    }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, saturn_frame_cycles(s));
    DP_SAT_IRQ_PENDING_M(&s->state) = 0;
    p32(s, SCU + 0x90, 0);
    unsigned line = 0;
    while (line < saturn_frame_lines(s) && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 3))) {
        saturn_devices_tick(s, lc); line++;
    }
    check(line, 8u, "Timer 0 T0C=0 at V-Blank-OUT");
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, saturn_frame_cycles(s));
    DP_SAT_IRQ_PENDING_M(&s->state) = 0;
    p32(s, SCU + 0x90, 264);
    for (unsigned i = 0; i < saturn_frame_lines(s); i++) saturn_devices_tick(s, lc);
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 3), 0u, "Timer 0 T0C=264 never fires");

    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, lc);                          // cross H-Blank line 1: load T1S
    p32(s, SCU + 0x94, 100);                             // T1S = 100 (loaded at the next HBlank)
    p32(s, SCU + 0x98, 1);                               // TENB, every line
    saturn_devices_tick(s, lc);                          // next line loads 100
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4), 0u, "Timer 1 did not expire before its count");
    saturn_devices_tick(s, 399);
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4), 0u, "Timer 1 T1S=100 needs 400 clocks at 7 MHz");
    saturn_devices_tick(s, 1);
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4), 1u << 4, "Timer 1 expires after T1S*4 clocks");
    saturn_reset(s, 0x06004000u, 0x06008000u);
    p32(s, SCU + 0x98, 1);                               // T1S=0 -> 512
    saturn_devices_tick(s, lc);                          // load 512 at line 1
    saturn_devices_tick(s, 2047);
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4), 0u, "Timer 1 T1S=0 means 512 counts");
    saturn_devices_tick(s, 1);
    check(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4), 1u << 4, "Timer 1 expires after 512 counts");
    // T1MD bit 8: Timer 1 interrupt only on lines selected by Timer 0 (ST-097 table 3.6).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, saturn_frame_cycles(s));
    DP_SAT_IRQ_PENDING_M(&s->state) = 0;
    p32(s, SCU + 0x90, 5);                               // Timer 0 line 5
    p32(s, SCU + 0x94, 1);
    p32(s, SCU + 0x98, 0x101);                           // TENB + sync with Timer 0
    unsigned sync = 0;
    for (unsigned i = 0; i < saturn_frame_lines(s); i++) {
        saturn_devices_tick(s, lc);
        if (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 4)) { sync++; DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 4); }
    }
    check(sync, 1u, "Timer 1 sync mode fires once on the Timer 0 line");
}

// ST-210 No. 21 and ST-097 table 3.4: DMA start factor 5 starts on the Sound Request edge.  The edge is
// remembered so a request level that stays high does not restart the transfer.
static void dma_sound_request(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    p32(s, 0x06007000u, 0x13572468u);
    dma_setup(s, 0x06007000u, 0x06006000u, 4, 0x102, 5);
    dma_enable(s, 0x100);
    s->state.snd.on = 1;
    s->state.scsp[0x42a] = 0x04; s->state.scsp[0x42c] = 0x04;   // MCIEB/MCIPD bit 10: sound request line active
    saturn_devices_tick(s, 1);
    check(g32(s, 0x06006000u), 0x13572468u, "DMA start factor 5 on the Sound Request edge");
    p32(s, 0x06006000u, 0);
    saturn_devices_tick(s, 1);
    check(g32(s, 0x06006000u), 0u, "a held Sound Request does not restart factor 5 DMA");
    s->state.scsp[0x42c] = 0;
    saturn_devices_tick(s, 1);
    s->state.scsp[0x42c] = 0x04;
    saturn_devices_tick(s, 1);
    check(g32(s, 0x06006000u), 0x13572468u, "a new Sound Request edge triggers factor 5 again");
    s->state.snd.on = 0;
}

// ST-TECH-46 1 and 6: a data cartridge ROM sits on A-bus CS0 ($02000000, cache-through $22000000), its system ID
// starts at +0, and its checksum covers +100 to the end.  Reads past the supplied image are open bus ($FF); the ROM
// ignores writes.  saturn_reset keeps the host-supplied cartridge attached.
static void cart_rom(Saturn *s)
{
    static uint8_t image[0x400];
    memset(image, 0, sizeof image);
    memcpy(image, "SEGASATURN DATA ", 16);
    memcpy(image + 0x100, "KOF95\0", 6);
    for (unsigned i = 0x200; i < sizeof image; i++) image[i] = (uint8_t)(i * 7 + 3);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->cart_rom = image; s->cart_rom_size = sizeof image;
    check(g32(s, 0x02000000u), 0x53454741u, "data cartridge ROM hardware ID at CS0");
    check(g32(s, 0x22000000u), 0x53454741u, "data cartridge ROM through the cache-through alias");
    check(g32(s, 0x22000100u), 0x4b4f4639u, "data cartridge payload");
    check(s->cart_rom[0x3ff] == image[0x3ff], 1u, "synthetic last byte");
    saturn_poke(s, 0x22000100u, 0x00);
    check(g32(s, 0x02000100u), 0x4b4f4639u, "data cartridge ROM ignores CPU writes");
    check((uint32_t)saturn_peek(s, 0x02000400u), 0xffu, "beyond the cartridge image reads open bus");
    saturn_reset(s, 0x06004000u, 0x06008000u);
    check(g32(s, 0x22000100u), 0x4b4f4639u, "the cartridge ROM stays attached across reset");
    s->cart_rom = NULL; s->cart_rom_size = 0;
}

// ST-TECH-47 3 and 5: the 8 Mbit extension RAM cartridge answers ID $5A and holds 512 KiB of DRAM0 at $22400000 and
// 512 KiB of DRAM1 at $22600000; the 32 Mbit one answers $5C and fills $22400000-$227FFFFF.
static void cart_ram_8m(Saturn *s)
{
    s->cart_ram_enabled = SATURN_CART_RAM_8M;
    saturn_reset(s, 0x06004000u, 0x06008000u);
    check((uint32_t)saturn_peek(s, 0x24ffffffu), 0x5au, "8 Mbit cartridge ID");
    static const uint32_t dram[] = { 0x22400000u, 0x2247fffcu, 0x22600000u, 0x2267fffcu };
    for (unsigned i = 0; i < 4; i++) p32(s, dram[i], 0x11223300u + i);
    for (unsigned i = 0; i < 4; i++) check(g32(s, dram[i]), 0x11223300u + i, "8 Mbit DRAM0/DRAM1");
    check(g32(s, 0x02600000u), 0x11223302u, "DRAM1 through the cached alias");
    static const uint32_t none[] = { 0x22480000u, 0x22500000u, 0x22680000u, 0x22700000u };
    for (unsigned i = 0; i < 4; i++) {
        p32(s, none[i], 0x55667788u);
        check(g32(s, none[i]), 0xffffffffu, "nothing outside the two DRAMs");
    }
    for (unsigned i = 0; i < 4; i++) check(g32(s, dram[i]), 0x11223300u + i, "a write outside does not reach them");
    s->cart_ram_enabled = SATURN_CART_RAM_32M;
    check((uint32_t)saturn_peek(s, 0x24ffffffu), 0x5cu, "32 Mbit cartridge ID");
    p32(s, 0x22480000u, 0x55667788u);
    check(g32(s, 0x22480000u), 0x55667788u, "32 Mbit fills the window");
    s->cart_ram_enabled = 0;
}

// ST-210 No. 1 and the SCU manual figure 2.2: SCU DMA reads the A-bus (CS0 data ROM, dummy space) into work RAM
// but never writes the A-bus.
static void dma_abus_sources(Saturn *s)
{
    static uint8_t image[0x400];
    memset(image, 0, sizeof image);
    for (unsigned i = 0; i < sizeof image; i++) image[i] = (uint8_t)(0xa0u + (i & 0x1fu));
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->cart_rom = image; s->cart_rom_size = sizeof image;
    dma_setup(s, 0x22000040u, 0x06006000u, 4, 0x102, 7);
    dma_enable(s, 0x101);
    check(g32(s, 0x06006000u), 0xa0a1a2a3u, "SCU DMA reads the CS0 data cartridge ROM");
    check(s->state.dma_unsupported, 0u, "CS0 ROM source accepted");
    dma_setup(s, 0x05000000u, 0x06006004u, 4, 0x102, 7);
    dma_enable(s, 0x101);
    check(g32(s, 0x06006004u), 0u, "SCU DMA reads the dummy A-bus space");
    check(s->state.dma_unsupported, 0u, "dummy A-bus source accepted");
    p32(s, 0x06007000u, 0x11223344u);
    dma_setup(s, 0x06007000u, 0x22000040u, 4, 0x102, 7);
    dma_enable(s, 0x101);
    check(g32(s, 0x02000040u), 0xa0a1a2a3u, "SCU DMA does not write the CS0 cartridge ROM");
    check(s->state.dma_unsupported, 1u, "A-bus write rejected");
    s->cart_rom = NULL; s->cart_rom_size = 0;
}

// SH7604 manual 12.2.2: WTCSR bits 4 and 3 are reserved and always read as 1.
static void wtcsr_reserved(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    check(saturn_peek(s, 0xfffffe80u), 0x18u, "WTCSR after reset");
    run_store(s, 0x2121 /* mov.w r2,@r1 */, 0xfffffe80u, 0xa521u);
    check(saturn_peek(s, 0xfffffe80u), 0x39u, "WTCSR keeps bits 4 and 3 set");
}

static void dsp_dma_zero(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.scu_dsp.rao = 0x06007000u >> 2;
    saturn_scudsp_write(s, 0x05fe0084u, 4, 0xc0010000u);             // DMA D0,MC0,#0
    saturn_scudsp_write(s, 0x05fe0084u, 4, 0xf0000000u);             // END
    saturn_scudsp_write(s, 0x05fe0080u, 4, (1u << 16) | (1u << 15));
    alarm(10);                                                       // a counter taken as 2^32 never ends
    saturn_scudsp_tick(s, 8);
    alarm(0);
    check(s->state.scu_dsp.rao, (0x06007000u >> 2) + 256, "256 words read");
}

/* ST-077 4.4: SCSP internal DMA ($100412 DMEA, $100414 DMEA/DRGA, $100416 DGATE/DDIR/DEXE/DTLG), end of transfer in
 * bit 4 of SCIPD/MCIPD; SCIPD and MCIPD accept bit 5 alone; SCIRE clears.  The SH-2 writes go through MOV.W. */
static void sh2_store_word(Saturn *s, uint32_t a, uint16_t v)
{
    static const uint16_t op[] = { 0x2101 /* mov.w r0,@r1 */, 0x0009 };
    code(s, 0x06004000u, op, 2);
    DP_SAT_CPU_M(&s->state).pc = 0x06004000u;
    DP_SAT_CPU_M(&s->state).r[0] = v;
    DP_SAT_CPU_M(&s->state).r[1] = a;
    saturn_step(s);
}

static void scsp_dma(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    for (unsigned i = 0; i < 8; i++) s->state.sound[0x10000u + i] = (uint8_t)(0xa0u + i);
    sh2_store_word(s, 0x25b00412u, 0x0000u);                        // DMEA[15:1]
    sh2_store_word(s, 0x25b00414u, 0x1700u);                        // DMEA[19:16] = 1, DRGA = $700
    sh2_store_word(s, 0x25b00416u, 0x1008u);                        // DEXE, 4 words, memory to registers
    check(g16(s, 0x25b00700u), 0xa0a1u, "SCSP DMA copies sound RAM to the registers");
    check(g16(s, 0x25b00706u), 0xa6a7u, "SCSP DMA transfers DTLG words");
    check(g16(s, 0x25b00416u), 0x0008u, "DEXE clears itself");
    check(g16(s, 0x25b00420u) & 0x10u, 0x10u, "end of transfer raises SCIPD bit 4");
    check(g16(s, 0x25b0042cu) & 0x10u, 0x10u, "end of transfer raises MCIPD bit 4");
    sh2_store_word(s, 0x25b00412u, 0x0100u);
    sh2_store_word(s, 0x25b00416u, 0x3008u);                        // DDIR: registers to memory
    check((uint32_t)s->state.sound[0x10100u] << 8 | s->state.sound[0x10101u], 0xa0a1u, "SCSP DMA copies registers to memory");
    sh2_store_word(s, 0x25b00412u, 0x0000u);
    sh2_store_word(s, 0x25b00416u, 0x7008u);                        // DGATE with DDIR: zero the memory
    check((uint32_t)s->state.sound[0x10000u] << 8 | s->state.sound[0x10001u], 0u, "DGATE clears");
}

// ST-077 4.2: the SH-2 reaches the slot registers too; KYONEX keys on every slot whose KYONB is set and reads back 0.
static void scsp_key_on(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    sh2_store_word(s, 0x25b00040u, 0x1800u);                        // slot 2: KYONB and KYONEX
    check(s->state.snd.slot_on >> 2 & 1u, 1u, "KYONEX written by the SH-2 keys the slot on");
    check(g16(s, 0x25b00040u), 0x0800u, "KYONEX does not stay in the register");
}

// ST-058 2.5: TVSTAT bit 1 (ODD) is set without interlace and alternates with the field in the interlace modes.
static void odd_field(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    unsigned seen[2][2] = { { 0, 0 }, { 0, 0 } };
    for (unsigned interlaced = 0; interlaced < 2; interlaced++) {
        s->state.vdp2_regs[1] = interlaced ? 0xc0 : 0;              // TVMD: LSMD double density
        for (unsigned i = 0; i < 4000; i++) {
            saturn_devices_tick(s, 997);
            seen[interlaced][g16(s, 0x25f80004u) >> 1 & 1u] = 1;
        }
    }
    check(seen[0][0], 0u, "ODD stays set without interlace");
    check(seen[1][0] && seen[1][1], 1u, "ODD alternates in interlace");
}

// Sega "Using Dual CPUs on the SEGA SATURN" 2.3: the slave SH-2 takes HBlank-in on IRL2 (vector $41) and VBlank-in
// on IRL6 (vector $43), masked only by its SR.
static void slave_blank(Saturn *s)
{
    const unsigned both = 1u << SATURN_IRQ_SLAVE_VBLANK | 1u << SATURN_IRQ_SLAVE_HBLANK;
    check(saturn_irq_vector(s, SATURN_IRQ_SLAVE_HBLANK), 0x41u, "slave HBlank vector");
    check(saturn_irq_vector(s, SATURN_IRQ_SLAVE_VBLANK), 0x43u, "slave VBlank vector");
    check(saturn_irq_level(s, SATURN_IRQ_SLAVE_HBLANK), 2u, "slave HBlank level");
    check(saturn_irq_level(s, SATURN_IRQ_SLAVE_VBLANK), 6u, "slave VBlank level");
    for (unsigned masked = 0; masked < 2; masked++) {
        saturn_reset(s, 0x06004000u, 0x06008000u);
        s->state.slave_on = 1;
        s->state.slave_wait = 0;
        s->state.sh2[1].cpu.sr = masked ? 0xf0u : 0u;
        unsigned seen = 0;
        for (unsigned i = 0; i < 1000; i++) {
            saturn_devices_tick(s, 997);
            seen |= s->state.sh2[1].irq_pending & both;
        }
        check(seen, masked ? 0u : both, masked ? "nothing asked of a masked slave" : "both blanks reach the slave");
    }
}

static void scsp_interrupt_bits(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.scsp[0x420] = 0x00; s->state.scsp[0x421] = 0x40;       // a pending timer A
    s->state.scsp[0x42c] = 0x00; s->state.scsp[0x42d] = 0x40;
    sh2_store_word(s, 0x25b00420u, 0xffffu);
    check(g16(s, 0x25b00420u), 0x0060u, "SCIPD: a write sets bit 5 alone");
    sh2_store_word(s, 0x25b0042cu, 0x0000u);
    check(g16(s, 0x25b0042cu), 0x0040u, "MCIPD: a write of 0 clears nothing");
    sh2_store_word(s, 0x25b00422u, 0x0040u);
    check(g16(s, 0x25b00420u), 0x0020u, "SCIRE clears the pending bit");
}

/* ST-169 table 1.1: the PAL master clock is 26.6875 MHz at 320 points against 11.2896 MHz for the sound CPU, one
 * sample every 256 of its cycles: 16525 samples in 10 million master cycles (16410 at the NTSC 26.874 MHz). */
static unsigned pal_samples;
static void pal_audio(void *user, int16_t l, int16_t r) { (void)user; (void)l; (void)r; pal_samples++; }
static void pal_clock(Saturn *s)
{
    static uint8_t disc[0x800];
    disc[0x40] = 'E';                                               // a European disc: PAL
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->disc = disc; s->disc_size = sizeof disc;
    s->state.sound[0x1000] = 0x60; s->state.sound[0x1001] = 0xfe;   // bra.s to itself
    s->state.snd.pc = 0x1000; s->state.snd.sr = 0x2700; s->state.snd.on = 1;
    s->audio = pal_audio;
    pal_samples = 0;
    for (int i = 0; i < 10000; i++) saturn_devices_tick(s, 1000);
    s->audio = NULL; s->disc = NULL; s->disc_size = 0;
    check(pal_samples >= 16520u && pal_samples <= 16530u, 1u, "PAL sound CPU clock against the master clock");
}


// State save/reload in the middle of a scanline with SCU Timer 0 and Timer 1 running: continuing after a save
// and replaying from the saved state must take the same interrupts at the same clocks (no live field may
// survive outside SaturnState).  The exchange layout stays frozen: the new fields sit in padding holes.
static void state_observe_noop(void *user, SaturnAccess access, uint32_t addr, uint8_t value)
{
    (void)user; (void)access; (void)addr; (void)value;
}
static unsigned state_copy_irqs(const Saturn *s, uint32_t from, uint8_t out[][16])
{
    const uint32_t total = s->state.irqlog_total[0];
    if (total < from || total - from > 256u) return 257u;
    for (uint32_t k = from; k < total; k++) memcpy(out[k - from], s->state.irqlog[0][k & 255u], 16);
    return total - from;
}
static void state_save(Saturn *s)
{
    static uint8_t loop[0x1000], handler[0x40], irq_a[256][16], irq_b[256][16];
    static SaturnState saved;
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    for (unsigned i = 0; i < sizeof loop; i += 4) { loop[i] = 0xaf; loop[i + 1] = 0xfe; loop[i + 2] = 0; loop[i + 3] = 9; }
    for (unsigned i = 0; i < sizeof handler; i += 4) { handler[i] = 0x00; handler[i + 1] = 0x2b; handler[i + 2] = 0; handler[i + 3] = 9; }
    saturn_load(s, 0x06004000u, loop, sizeof loop);
    saturn_load(s, 0x06005000u, handler, sizeof handler);
    p32(s, 0x06000000u + 4u * saturn_irq_vector(s, 3), 0x06005000u);
    p32(s, 0x06000000u + 4u * saturn_irq_vector(s, 4), 0x06005000u);
    DP_SAT_CPU_M(&s->state).pc = 0x06004000u; DP_SAT_CPU_M(&s->state).r[15] = 0x06008000u;
    DP_SAT_CPU_M(&s->state).vbr = 0x06000000u; DP_SAT_CPU_M(&s->state).sr = 0;
    p32(s, SCU + 0x90, 5);     // T0C = 5
    p32(s, SCU + 0x94, 64);    // T1S = 64
    p32(s, SCU + 0x98, 1);     // T1MD on, every line
    p32(s, SCU + 0xa0, 0xbfe7u);   // unmask Timer 0 (bit 3) and Timer 1 (bit 4)
    saturn_mmio_write(s, SCU + 0xa0, 4, 0, 0xbfe7u);
    s->observe = state_observe_noop;
    const uint32_t lc = saturn_line_cycles(s);
    uint32_t steps = 0;
    for (; steps < 4000000u; steps++) {
        if (!saturn_step(s)) break;
        const uint32_t line = s->state.video_phase / lc, in_line = s->state.video_phase % lc;
        if (s->state.frame >= 1 && line >= 9 && line <= 11 && in_line >= 120 && in_line <= 200) break;
    }
    if (steps >= 4000000u) { check(0, 1, "state save mid-line reached"); return; }
    saturn_flush(s);
    memcpy(&saved, &s->state, sizeof saved);
    const uint32_t from = saved.irqlog_total[0];
    for (uint32_t k = 0; k < 80000u; k++) if (!saturn_step(s)) break;
    const unsigned na = state_copy_irqs(s, from, irq_a);
    check(na > 0 && na <= 256u, 1, "state save interrupts while continuing");
    saturn_scout_take(s, &saved);
    for (uint32_t k = 0; k < 80000u; k++) if (!saturn_step(s)) break;
    const unsigned nb = state_copy_irqs(s, from, irq_b);
    check(na == nb, 1, "state save same interrupt count after replay");
    if (na == nb) for (unsigned i = 0; i < na; i++)
        if (memcmp(irq_a[i], irq_b[i], 16)) { check(0, 1, "state save IRQ clocks and sources after replay"); break; }
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(Saturn *); } cases[] = {
        { "address-error", address_error }, { "input-capture", input_capture }, { "dma-update", dma_update },
        { "dma-timer", dma_timer_factor }, { "dma-abus", dma_abus }, { "dsp-dma-zero", dsp_dma_zero },
        { "scsp-dma", scsp_dma }, { "scsp-interrupt-bits", scsp_interrupt_bits },
        { "pal-clock", pal_clock }, { "scsp-key-on", scsp_key_on }, { "odd-field", odd_field }, { "slave-blank", slave_blank },
        { "exceptions", exceptions }, { "ftcsr-write", ftcsr_write }, { "ocr-read", ocr_read }, { "divu-interrupt", divu_interrupt },
        { "dsp-dma-vdp2", dsp_dma_vdp2 }, { "dma-long-table", dma_long_table }, { "wtcsr-reserved", wtcsr_reserved }, { "nmi-request", nmi_request },
        { "cart-rom", cart_rom }, { "cart-ram-8m", cart_ram_8m }, { "dma-abus-sources", dma_abus_sources }, { "sysres", sysres }, { "state-save", state_save },
        { "scu-timers", scu_timers }, { "dma-sound-request", dma_sound_request },
    };
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++)
        if (argc < 2 || !strcmp(argv[1], cases[i].name)) cases[i].run(s);
    free(s);
    puts(fail ? "saturn fidelity: FAIL" : "saturn fidelity: ok");
    return fail;
}
