// SCSP sound source: EG ADSR/TL/key on/off, FM phase modulation via SOUS,
// noise/zero sources, plus deterministic envelope/stage checks.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "saturn.h"
#include "saturn_scsp_sound.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put16be(uint8_t *p, uint32_t at, uint16_t v)
{
    p[at] = (uint8_t)(v >> 8);
    p[at + 1] = (uint8_t)v;
}

static void clear_machine(Saturn *s)
{
    saturn_reset(s, 0x06004000, 0x06008000);
    memset(s->state.scsp, 0, sizeof s->state.scsp);
    memset(&s->state.scsp_snd, 0, sizeof s->state.scsp_snd);
    memset(&s->state.scsp_dsp, 0, sizeof s->state.scsp_dsp);
    s->state.snd.slot_on = 0;
    memset(s->state.snd.slot_pos, 0, sizeof s->state.snd.slot_pos);
}

static void setup_pcm(Saturn *s, unsigned n, uint32_t sa, unsigned lea, int use_tl, unsigned tl)
{
    uint8_t *sl = s->state.scsp + n * 0x20u;
    memset(sl, 0, 0x20);
    sl[0] = 0x08;                         /* KYONB, PCM source, SBCTL 0 */
    sl[1] = (uint8_t)(0x20u | ((sa >> 16) & 0x0fu)); /* LPCTL normal, 16-bit */
    sl[2] = (uint8_t)(sa >> 8);
    sl[3] = (uint8_t)sa;
    sl[4] = 0; sl[5] = 0;                 /* LSA 0 */
    sl[6] = (uint8_t)(lea >> 8); sl[7] = (uint8_t)lea;
    if (!use_tl) sl[0x0c] = 0x01;          /* SDIR bypass EG/TL */
    sl[0x0d] = (uint8_t)tl;
}

static void fill_const(Saturn *s, uint32_t at, unsigned samples, uint16_t value)
{
    for (unsigned i = 0; i < samples; i++)
        put16be(s->state.sound, at + i * 2u, value);
}

/* Samples until slot 0 is in an envelope state, limit when it never is. */
static unsigned samples_until(Saturn *s, unsigned state, unsigned limit)
{
    unsigned n = 0;
    while (n < limit && s->state.scsp_snd.slot[0].eg_state != state) {
        saturn_scsp_sound_sample(s);
        n++;
    }
    return n;
}

/* The transition times Sega documents ("AEG transition time"), over the whole 96 dB, attack within 3 %, decay within 1 %. */
static void test_eg_times(void)
{
    static const struct { unsigned rate; double attack, decay; } want[] = {
        { 8, 760.0, 11100.0 }, { 14, 95.0, 1400.0 }, { 16, 47.0, 690.0 }, { 20, 12.0, 170.0 }, { 24, 3.0, 43.0 },
    };
    static Saturn s;
    for (unsigned i = 0; i < sizeof want / sizeof *want; i++) {
        clear_machine(&s);
        fill_const(&s, 0x20000, 8, 0x4000);
        setup_pcm(&s, 0, 0x20000, 8, 1, 0);
        uint8_t *sl = s.state.scsp;
        sl[8] = 0; sl[9] = (uint8_t)want[i].rate;                 /* D1R 0, AR */
        sl[10] = 0x3c; sl[11] = (uint8_t)want[i].rate;            /* KRS 15, DL 0, RR */
        saturn_scsp_sound_key_on(&s, 0);
        const double up = samples_until(&s, SCSP_EG_DECAY1, 1000000) / 44.1;
        CHECK(up > want[i].attack * 0.97 && up < want[i].attack * 1.03);
        saturn_scsp_sound_sample(&s);
        saturn_scsp_sound_key_off(&s, 0);
        const double down = samples_until(&s, SCSP_EG_STOP, 1000000) / 44.1;
        CHECK(down > want[i].decay * 0.99 && down < want[i].decay * 1.01);
    }
}

/* LPSLNK: the attack lasts until the loop start, however fast it is. */
static void test_loop_start_link(void)
{
    static Saturn s;
    clear_machine(&s);
    fill_const(&s, 0x20000, 64, 0x4000);
    setup_pcm(&s, 0, 0x20000, 64, 1, 0);
    uint8_t *sl = s.state.scsp;
    sl[5] = 20;                            /* LSA */
    sl[8] = 0x07; sl[9] = 0xdf;            /* D1R 31, AR 31 */
    sl[10] = 0x7d; sl[11] = 0x1f;          /* LPSLNK, KRS 15, DL 8, RR 31 */
    saturn_scsp_sound_key_on(&s, 0);
    CHECK(samples_until(&s, SCSP_EG_DECAY1, 1000) == 21);
    CHECK(s.state.scsp_snd.slot[0].eg_atten == 0);
}

/* A sound that reached its end is not played again by the KYONEX of another slot, but is by its own KYONB. */
static void test_ended_key(void)
{
    static Saturn s;
    clear_machine(&s);
    fill_const(&s, 0x20000, 8, 0x4000);
    setup_pcm(&s, 0, 0x20000, 8, 0, 0);
    s.state.scsp[1] &= (uint8_t)~0x60u;    /* LPCTL 0: played once */
    saturn_scsp_sound_key_on(&s, 0);
    CHECK(samples_until(&s, SCSP_EG_STOP, 100) == 8);
    CHECK(!(s.state.scsp[0] & 0x08u) && !(s.state.snd.slot_on & 1u));
    s.state.scsp[0] |= 0x08u;
    saturn_scsp_sound_key_on(&s, 0);
    CHECK(s.state.snd.slot_on & 1u);
}

static void test_adsr_tl(void)
{
    static Saturn s;
    clear_machine(&s);
    fill_const(&s, 0x20000, 8, 0x4000);
    setup_pcm(&s, 0, 0x20000, 8, 1, 0);
    uint8_t *sl = s.state.scsp;
    /* D2R=0, D1R=31, EGHOLD=0, AR=31 */
    sl[8] = 0x07; sl[9] = 0xdf;
    /* LS=0, KRS=15 (scaling off), DL=8, RR=31 */
    sl[10] = 0x3d; sl[11] = 0x1f;

    saturn_scsp_sound_key_on(&s, 0);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp_snd.slot[0].eg_state == SCSP_EG_ATTACK &&
          s.state.scsp_snd.slot[0].eg_atten == 0x3ff);

    /* AR 31 without scaling is rate 62: an immediate attack */
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_DECAY1 &&
          s.state.scsp_snd.slot[0].eg_atten == 0 && s.state.scsp_snd.slot[0].sample == 0x4000);

    /* rate 62 falls 96 dB in 3.6 ms, 159 samples: DL 8, a quarter of it, comes after 40 */
    CHECK(samples_until(&s, SCSP_EG_DECAY2, 1000) == 40);
    CHECK(s.state.scsp_snd.slot[0].eg_atten == 256 && s.state.scsp_snd.slot[0].sample == 0x0400);
    for (unsigned i = 0; i < 100; i++)
        saturn_scsp_sound_sample(&s);     /* D2R=0 sustains the DL level */
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_DECAY2 &&
          s.state.scsp_snd.slot[0].eg_atten == 256 && s.state.scsp_snd.slot[0].sample == 0x0400);

    saturn_scsp_sound_key_off(&s, 0);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_RELEASE &&
          (s.state.snd.slot_on & 1u));
    CHECK(samples_until(&s, SCSP_EG_STOP, 1000) == 120);
    CHECK(!(s.state.snd.slot_on & 1u) &&
          !s.state.scsp_snd.slot[0].active && s.state.scsp_snd.slot[0].sample == 0);

    /* TL bit 4 is the documented 1/2 amplitude ratio; quick attack, D1R=0
       reaches DL=0, D2R=0 holds at full EG level. */
    memset(&s.state.scsp_snd, 0, sizeof s.state.scsp_snd);
    s.state.snd.slot_on = 0;
    setup_pcm(&s, 0, 0x20000, 8, 1, 0x10);
    sl[8] = 0x00; sl[9] = 0x1f;            /* D1R=0, EGHOLD=0, AR=31 */
    sl[10] = 0x3c; sl[11] = 0x1f;          /* KRS=15, DL=0, RR=31 */
    saturn_scsp_sound_key_on(&s, 0);
    for (unsigned i = 0; i < 12; i++)
        saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_DECAY2 &&
          s.state.scsp_snd.slot[0].sample == 0x2000);

    /* EGHOLD=1: full level at once, for as long as the attack lasts (rate 48: 3.0 ms). */
    memset(&s.state.scsp_snd, 0, sizeof s.state.scsp_snd);
    s.state.snd.slot_on = 0;
    setup_pcm(&s, 0, 0x20000, 8, 1, 0);
    sl[8] = 0x07; sl[9] = 0x38;            /* EGHOLD=1, AR=24 */
    sl[10] = 0x3d; sl[11] = 0x1f;
    saturn_scsp_sound_key_on(&s, 0);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_ATTACK && s.state.scsp_snd.slot[0].sample == 0x4000);
    const unsigned held = 1 + samples_until(&s, SCSP_EG_DECAY1, 1000);
    CHECK(held >= 128 && held <= 135);
}

static void fm_case(unsigned mdl, unsigned mdx, unsigned mdy, int16_t expect0, int16_t expect1)
{
    static Saturn s;
    clear_machine(&s);
    for (unsigned i = 0; i < 32u; i++)
        put16be(s.state.sound, 0x20100 + i * 2u, (uint16_t)((i + 1u) * 0x100u));
    fill_const(&s, 0x20200, 16, 0x4000);
    setup_pcm(&s, 1, 0x20200, 16, 0, 0);   /* modulator */
    setup_pcm(&s, 2, 0x20100, 32, 0, 0);   /* carrier */
    uint8_t *fm = s.state.scsp + 2u * 0x20u;
    const uint32_t w14 = (mdl << 12) | (mdx << 6) | mdy;
    fm[0x0e] = (uint8_t)(w14 >> 8);
    fm[0x0f] = (uint8_t)w14;
    saturn_scsp_sound_key_on(&s, 1);
    saturn_scsp_sound_key_on(&s, 2);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[2].sample == expect0);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[2].sample == expect1);
}

static void test_fm(void)
{
    /* For slot2, modulator slot1 has relative code 0x1f (latest) and
       0x3f (past).  MDL 4 = no modulation; MDL 5 = 32-word full-scale
       shift.  With one latest and one past input ZD=(0x4000+0)/2=0x2000
       gives an 8-sample shift; carrier read index 1+8=9 -> $0a00. */
    fm_case(4, 0x1f, 0x1f, 0x0100, 0x0200);
    fm_case(5, 0x1f, 0x3f, 0x0100, 0x0a00);
}

static void test_noise_zero(void)
{
    static Saturn s;
    clear_machine(&s);
    uint8_t *sl = s.state.scsp + 3u * 0x20u;
    sl[0] = 0x08;                          /* KYONB, SSCTL 0 */
    sl[1] = 0xa0;                          /* SSCTL 1 (noise) + loop mode 1 */
    sl[0x0c] = 0x01;                       /* SDIR bypass */
    saturn_scsp_sound_key_on(&s, 3);
    saturn_scsp_sound_sample(&s);
    const int16_t a = s.state.scsp_snd.slot[3].sample;
    saturn_scsp_sound_sample(&s);
    const int16_t b = s.state.scsp_snd.slot[3].sample;
    CHECK(a != 0 && b != 0 && a != b);

    /* SSCTL 2 = internal zero, SSCTL 3 reserved -> silence. */
    memset(&s.state.scsp_snd, 0, sizeof s.state.scsp_snd);
    s.state.snd.slot_on = 0;
    sl[0] = 0x09; sl[1] = 0x20;            /* SSCTL = 2 */
    saturn_scsp_sound_key_on(&s, 3);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[3].sample == 0);
    memset(&s.state.scsp_snd, 0, sizeof s.state.scsp_snd);
    s.state.snd.slot_on = 0;
    sl[0] = 0x09; sl[1] = 0xa0;            /* SSCTL = 3 */
    saturn_scsp_sound_key_on(&s, 3);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[3].sample == 0);
}

static void test_fractional_eg_interpolation(void)
{
    static Saturn s;
    clear_machine(&s);
    fill_const(&s, 0x20000, 4, 0);
    uint8_t *sl = s.state.scsp;
    /* AR=1, KRS=15: rate 2, 8100 ms; one sample removes 1023 * ln(1023) / 357210 = 0.0198 unit. */
    fill_const(&s, 0x20000, 8, 0x4000);
    setup_pcm(&s, 0, 0x20000, 8, 1, 0);
    sl[8] = 0x00; sl[9] = 0x01;            /* D1R=0, AR=1 */
    sl[10] = 0x3c; sl[11] = 0x1f;          /* KRS=15, DL=0, RR=31 */
    saturn_scsp_sound_key_on(&s, 0);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_ATTACK &&
          s.state.scsp_snd.slot[0].eg_atten == 1022 &&
          s.state.scsp_snd.slot[0].eg_frac == 64236);

    /* Linear interpolation: FNS=512 gives a 1.5-sample phase step.
       Values 0, $1000, $2000, $3000 -> sample 2 lands halfway between
       $1000 and $2000 ($1800). */
    clear_machine(&s);
    put16be(s.state.sound, 0x20000, 0x0000);
    put16be(s.state.sound, 0x20002, 0x1000);
    put16be(s.state.sound, 0x20004, 0x2000);
    put16be(s.state.sound, 0x20006, 0x3000);
    setup_pcm(&s, 0, 0x20000, 4, 0, 0);
    sl = s.state.scsp;
    sl[0x10] = 0x02; sl[0x11] = 0x00;     /* FNS 512 (bits 9..8 = 2) */
    saturn_scsp_sound_key_on(&s, 0);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].sample == 0x0000);
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].sample == 0x1800);
}

static void test_lfo(void)
{
    static Saturn s;
    clear_machine(&s);
    fill_const(&s, 0x20000, 8, 0x4000);
    setup_pcm(&s, 0, 0x20000, 8, 1, 0);
    uint8_t *sl = s.state.scsp;
    sl[8] = 0x00; sl[9] = 0x1f;            /* D1R=0, AR=31 */
    sl[10] = 0x3c; sl[11] = 0x1f;          /* KRS=15, DL=0, RR=31 */
    saturn_scsp_sound_key_on(&s, 0);
    for (unsigned i = 0; i < 12; i++)
        saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].eg_state == SCSP_EG_DECAY2 &&
          s.state.scsp_snd.slot[0].sample == 0x4000);

    /* ALFO square second half + ALFOS 7 (24 dB): +255 attenuation steps;
       0x4000 with 255/1023 attenuation maps to 0x0410. */
    sl[0x12] = 0x00; sl[0x13] = 0x0f;      /* LFORE=0, LFOF=0, ALFOWS=1, ALFOS=7 */
    s.state.scsp_snd.slot[0].lfo_phase = 0x80000000u;
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].lfo_am == 255 &&
          s.state.scsp_snd.slot[0].sample == 0x0410);

    /* LFORE=1 holds the phase at zero and selects the 0 dB half. */
    sl[0x12] = 0x80; sl[0x13] = 0x0f;
    s.state.scsp_snd.slot[0].lfo_phase = 0x12345678u;
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].lfo_phase == 0 &&
          s.state.scsp_snd.slot[0].lfo_am == 0 &&
          s.state.scsp_snd.slot[0].sample == 0x4000);

    /* PLFO square, PLFOS 7 (+/-494 cents): square +127 multiplies the
       1024 phase step by 1 + 127*21650/2^23 = 1359; the -128 half gives 685. */
    clear_machine(&s);
    setup_pcm(&s, 0, 0x20000, 32, 0, 0);
    sl = s.state.scsp;
    sl[0x12] = 0x01; sl[0x13] = 0xe0;      /* PLFOWS=1, PLFOS=7, ALFOS=0 */
    saturn_scsp_sound_key_on(&s, 0);
    s.state.scsp_snd.slot[0].lfo_phase = 0;
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].lfo_pm == 127 &&
          s.state.snd.slot_pos[0] == 1359);
    s.state.scsp_snd.slot[0].lfo_phase = 0x80000000u;
    s.state.snd.slot_pos[0] = 0;
    saturn_scsp_sound_sample(&s);
    CHECK(s.state.scsp_snd.slot[0].lfo_pm == -128 &&
          s.state.snd.slot_pos[0] == 685);
}

int main(void)
{
    test_adsr_tl();
    test_eg_times();
    test_loop_start_link();
    test_ended_key();
    test_fm();
    test_noise_zero();
    test_fractional_eg_interpolation();
    test_lfo();
    if (!fails) puts("saturn_scsp_sound: ok");
    return fails ? 1 : 0;
}
