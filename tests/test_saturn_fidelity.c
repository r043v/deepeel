// Saturn fidelity cases written from the Sega documents: SH7604 hardware manual (address error saved PC, input
// capture register), SCU User's Manual and SCU Final Specs ST-210 (DMA update bits, timer start factors, A-bus DMA
// reads, DSP DMA word count).  Run with a case name; without one, every case runs.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_scudsp.h"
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
        for (int i = 0; i < 3 && (DP_SAT_CPU_M(&s->state).pc & ~0xfu) != 0x06004100u; i++) saturn_step(s);
        check(g32(s, 0x06008000u - 8), delay ? 0x06004010u : 0x06004002u,
              delay ? "address error in a delay slot saves the branch target" : "address error saves the next instruction");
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

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(Saturn *); } cases[] = {
        { "address-error", address_error }, { "input-capture", input_capture }, { "dma-update", dma_update },
        { "dma-timer", dma_timer_factor }, { "dma-abus", dma_abus }, { "dsp-dma-zero", dsp_dma_zero },
        { "scsp-dma", scsp_dma }, { "scsp-interrupt-bits", scsp_interrupt_bits },
        { "pal-clock", pal_clock }, { "scsp-key-on", scsp_key_on }, { "odd-field", odd_field }, { "slave-blank", slave_blank },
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
