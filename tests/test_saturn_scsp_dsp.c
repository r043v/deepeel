// SCSP hardware mixer and DSP execution: MIXS inputs, EFREG/EFSDL/EFPAN
// routing, ring buffer accesses, linear/float memory conversion.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "saturn.h"
#include "saturn_devices.h"
#include "saturn_scsp_dsp.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put16be(uint8_t *p, uint32_t at, uint16_t v)
{
    p[at] = (uint8_t)(v >> 8);
    p[at + 1] = (uint8_t)v;
}

static void set_instr(Saturn *s, unsigned step, uint16_t w0, uint16_t w1,
                      uint16_t w2, uint16_t w3)
{
    uint32_t at = 0x800u + step * 8u;
    put16be(s->state.scsp, at + 0, w0);
    put16be(s->state.scsp, at + 2, w1);
    put16be(s->state.scsp, at + 4, w2);
    put16be(s->state.scsp, at + 6, w3);
}

static int16_t last_l, last_r;
static unsigned audio_samples;
static void capture_audio(void *user, int16_t left, int16_t right)
{
    (void)user;
    last_l = left;
    last_r = right;
    audio_samples++;
}

static void test_mixer_dsp(void)
{
    static Saturn s;
    saturn_reset(&s, 0x06004000, 0x06008000);
    memset(s.state.scsp, 0, sizeof s.state.scsp);
    memset(s.state.sound, 0, sizeof s.state.sound);
    memset(&s.state.scsp_dsp, 0, sizeof s.state.scsp_dsp);
    /* 68000: bra.s to itself at $1000, so the sound CPU can run sample ticks. */
    s.state.sound[0x1000] = 0x60;
    s.state.sound[0x1001] = 0xfe;
    s.state.snd.pc = 0x1000;
    s.state.snd.sr = 0x2700;
    s.state.snd.on = 1;
    s.audio = capture_audio;
    s.user = NULL;
    last_l = last_r = 0;
    audio_samples = 0;

    /* Slot 8: PCM sample value $4000 looping; direct output off; effect input
       MIXS15 at IMXL 7 (-0 dB); EFREG8 routing center at EFSDL 7. */
    uint8_t *sl = s.state.scsp + 8u * 0x20u;
    sl[0] = 0x08;
    sl[1] = 0x23;                       /* loop mode + start $30000 high nibble */
    sl[6] = 0x00; sl[7] = 32;           /* loop end 32 samples */
    sl[0x15] = 0x7f;                    /* ISEL 15 (bits 6-3), IMXL 7 (bits 2-0), ST-077 figure 4.2 */
    sl[0x0c] = 0x01;                    /* SDIR: direct sound, bypass EG/TL */
    sl[0x16] = 0x00;                    /* DISDL 0 */
    sl[0x17] = 0xe0;                    /* EFREG8: EFSDL 7, EFPAN 0 center */
    for (unsigned i = 0; i < 64u; i += 2u)
        put16be(s.state.sound, 0x30000u + i, 0x4000u);
    s.state.snd.slot_on = 1u << 8;

    put16be(s.state.scsp, 0x700, 0x0fff);   /* COEF0 ~ 1.0 (4095/4096) */
    s.state.scsp[0x401] = 0x0f;             /* MVOL 15 */
    /* step 0: @ MIXS15 * COEF0 (ZERO accumulator base) */
    set_instr(&s, 0, 0x0000, 0xabc0, 0x0002, 0x0000);
    /* step 1: store previous shifter output to EFREG8, preserving ACC */
    set_instr(&s, 1, 0x0000, 0x8000, 0x1801, 0x0000);

    saturn_devices_tick(&s, 4000);
    CHECK(audio_samples >= 2);
    CHECK(last_l == 16380 && last_r == 16380);   /* 0x4000 * 4095 / 4096 */

    /* EFREG8 route to the right channel, then half send level. */
    sl[0x17] = 0xef;                    /* EFSDL 7, EFPAN 15 */
    saturn_devices_tick(&s, 1000);
    CHECK(last_l == 0 && last_r == 16380);
    sl[0x17] = 0xcf;                    /* EFSDL 6, EFPAN 15 */
    saturn_devices_tick(&s, 1000);
    CHECK(last_l == 0 && last_r == 8190);

    /* IMXL 6 halves the slot input entering MIXS15; route back to center. */
    sl[0x17] = 0xe0;
    sl[0x15] = 0x7e;                    /* ISEL 15, IMXL 6 */
    saturn_devices_tick(&s, 1000);
    CHECK(last_l == 8190 && last_r == 8190);
}

static void test_dsp_memory(void)
{
    static Saturn s;
    saturn_reset(&s, 0x06004000, 0x06008000);
    memset(s.state.scsp, 0, sizeof s.state.scsp);
    memset(s.state.sound, 0, sizeof s.state.sound);
    memset(&s.state.scsp_dsp, 0, sizeof s.state.scsp_dsp);

    /* Ring buffer: RBP=1 (base word $1000), RBL=0 (8K-word ring mask $1fff).
       MADRS0=$2005 wraps to word 5 + base $1000 = byte $200a. */
    s.state.scsp[0x402] = 0x00;
    s.state.scsp[0x403] = 0x01;         /* RBL=0, RBP=1 */
    put16be(s.state.scsp, 0x780, 0x2005);  /* MADRS0 */
    put16be(s.state.scsp, 0x782, 0x0200);  /* MADRS1 */
    put16be(s.state.scsp, 0x700, 0x0fff);  /* COEF0 */
    put16be(s.state.sound, 0x200a, 0x1234);

    /* step0: MRD from MADRS0 in the ring; NOFL=1 (linear 16-bit word).
       step1: NOP/pipeline gap.
       step2: IWT MEMS0 from the completed read.
       step3: @ MEMS0 * COEF0.
       step4: EWT EFREG8 + MWT MADRS1 (TABLE=1 absolute, NOFL=1), using
              the previous shifter output. */
    set_instr(&s, 0, 0x0000, 0x0000, 0x2000, 0x8000);
    set_instr(&s, 1, 0x0000, 0x0000, 0x0002, 0x0000);
    set_instr(&s, 2, 0x0000, 0x0020, 0x0002, 0x0000);
    set_instr(&s, 3, 0x0000, 0xa000, 0x0002, 0x0000);
    set_instr(&s, 4, 0x0000, 0x8000, 0xd801, 0x8004);

    saturn_scsp_dsp_step(&s);
    const int expected = (int)((((int64_t)(0x1234 << 8) * 0x0fff) >> 12) >> 8);
    CHECK(expected == 0x1232);
    CHECK(s.state.scsp_dsp.efreg[8] == expected);
    CHECK(s.state.sound[0x2400] == 0x12 && s.state.sound[0x2401] == 0x32);
    CHECK(s.state.scsp[0xec0 + 8 * 2] == 0x12 && s.state.scsp[0xec0 + 8 * 2 + 1] == 0x32);

    /* Float format: 24-bit $200000 packs to 16-bit $0800; unpack returns
       $200000.  Use absolute MADRS0=$100 (RBP=0). */
    memset(&s.state.scsp_dsp, 0, sizeof s.state.scsp_dsp);
    memset(s.state.scsp, 0, 0x1000);
    s.state.scsp[0x402] = 0; s.state.scsp[0x403] = 0;
    put16be(s.state.scsp, 0x780, 0x0100);
    put16be(s.state.scsp, 0x782, 0x0101);
    set_instr(&s, 0, 0x0000, 0x0000, 0xc000, 0x0000); /* TABLE|MWT, MASA0, NOFL=0 */
    set_instr(&s, 1, 0x0000, 0x0000, 0x0002, 0x0000);
    s.state.scsp_dsp.sft_reg = 0x200000;
    saturn_scsp_dsp_step(&s);
    CHECK(s.state.sound[0x0200] == 0x08 && s.state.sound[0x0201] == 0x00);

    memset(&s.state.scsp_dsp, 0, sizeof s.state.scsp_dsp);
    memset(s.state.scsp + 0x800, 0, 0x800);
    memset(s.state.scsp + 0x700, 0, 0x80);
    memset(s.state.scsp + 0x780, 0, 0x40);
    put16be(s.state.scsp, 0x780, 0x0100);          /* MADRS0 -> word $100 */
    /* MRD with NOFL=0 from word $100 (bytes $0200/$0201 = $0800). */
    set_instr(&s, 0, 0x0000, 0x0000, 0x2000, 0x0000);
    set_instr(&s, 1, 0x0000, 0x0000, 0x0002, 0x0000);
    set_instr(&s, 2, 0x0000, 0x0020, 0x0002, 0x0000); /* IWT MEMS0 */
    saturn_scsp_dsp_step(&s);
    CHECK(s.state.scsp_dsp.mems[0] == 0x200000);
}

int main(void)
{
    test_mixer_dsp();
    test_dsp_memory();
    if (!fails) puts("saturn_scsp_dsp: ok");
    return fails ? 1 : 0;
}
