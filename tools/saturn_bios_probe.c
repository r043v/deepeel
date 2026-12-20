// Boots a Saturn disc through a real BIOS and prints PC and CD block activity every N steps (diagnostic).
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_image.h"
#include "saturn_vdp.h"
#include <stdio.h>
#include <stdlib.h>

static uint32_t peek(const Saturn *s, uint32_t a) { uint32_t v = 0; for (unsigned i = 0; i < 4; i++) v = v << 8 | saturn_peek(s, a + i); return v; }

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s BIOS ISO STEPS [OUT.ppm]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    uint8_t *bios = malloc(0x80000); size_t n = fread(bios, 1, 0x80000, f); fclose(f);
    SaturnImage img; char err[256];
    if (!saturn_image_open(&img, argv[2], 0, 0, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    Saturn *s = calloc(1, sizeof *s);
    s->bios = bios; s->bios_size = n;
    saturn_boot(s, &img);
    const unsigned long total = strtoul(argv[3], 0, 0);
    const char *hold = getenv("PROBE_PAD");   // PROBE_PAD=mask@from-to (steps): hold a pad mask
    unsigned pm = 0; unsigned long pf = 0, pt = 0;
    if (hold) sscanf(hold, "%x@%lu-%lu", &pm, &pf, &pt);
    uint32_t brk[8]; unsigned nbrk = 0, hits[8] = { 0 };   // PROBE_BREAK=addr,addr,... : print registers the first 3 times a pc is reached
    if (getenv("PROBE_BREAK")) for (const char *c = getenv("PROBE_BREAK"); *c && nbrk < 8;) { brk[nbrk++] = (uint32_t)strtoul(c, (char **)&c, 16); if (*c == ',') c++; }
    // PROBE_HIST=from : histogram of the pcs executed from that step on (printed at the end, most frequent first)
    const uint32_t hist_mask = getenv("PROBE_HISTMASK") ? (uint32_t)strtoul(getenv("PROBE_HISTMASK"), 0, 0) : 0;   // PROBE_HISTMASK=0xff : group the histogram by address block
    const unsigned long hist_from = getenv("PROBE_HIST") ? strtoul(getenv("PROBE_HIST"), 0, 0) : (unsigned long)-1;
    static uint32_t hist_pc[1 << 16]; static unsigned long hist_n[1 << 16]; unsigned nhist = 0;
    const unsigned long bfrom = getenv("PROBE_BFROM") ? strtoul(getenv("PROBE_BFROM"), 0, 0) : 0;   // PROBE_BFROM=step : ignore breakpoints before that step
    unsigned long trace_from = (unsigned long)-1, trace_n = 0;
    if (getenv("PROBE_TRACE")) { char *e; trace_from = strtoul(getenv("PROBE_TRACE"), &e, 0); if (*e == ',') trace_n = strtoul(e + 1, 0, 0); }
    for (unsigned long i = 0; i < total; i++) {
        if (i >= hist_from) {
            uint32_t pc = DP_SAT_CPU_M(&s->state).pc & ~hist_mask; unsigned k = (pc * 2654435761u) >> 16;
            while (hist_n[k] && hist_pc[k] != pc) k = (k + 1) & 0xffff;
            if (!hist_n[k]) nhist++;
            hist_pc[k] = pc; hist_n[k]++;
        }
        if (i >= trace_from && i < trace_from + trace_n) printf("TR %08x\n", DP_SAT_CPU_M(&s->state).pc);   // PROBE_TRACE=step,count
        for (unsigned b = 0; b < nbrk; b++)
            if (i >= bfrom && DP_SAT_CPU_M(&s->state).pc == brk[b] && hits[b]++ < 3) {
                printf("BREAK %08x step %lu r0-r14:", brk[b], i);
                for (int r = 0; r < 15; r++) printf(" %08x", DP_SAT_CPU_M(&s->state).r[r]);
                printf(" r15=%08x pr=%08x\n", DP_SAT_CPU_M(&s->state).r[15], DP_SAT_CPU_M(&s->state).pr);
            }
        if (hold) s->state.pad[0] = (i >= pf && i < pt) ? (uint16_t)pm : 0;
        if (!saturn_step(s)) { printf("stopped at step %lu pc=%08x\n", i, DP_SAT_CPU_M(&s->state).pc); break; }
        if (i % (total / 20 ? total / 20 : 1) == 0)
            printf("step %lu pc=%08x cd commands=%u unhandled=%u last=%02x\n", i, DP_SAT_CPU_M(&s->state).pc,
                   s->state.cdb.commands, s->state.cdb.unhandled, s->state.cdb.last_unhandled);
    }
    if (nhist) for (int top = 0; top < 40; top++) {
        unsigned bk = 0; for (unsigned k = 0; k < 1 << 16; k++) if (hist_n[k] > hist_n[bk]) bk = k;
        if (!hist_n[bk]) break;
        printf("HIST %08x %lu\n", hist_pc[bk], hist_n[bk]); hist_n[bk] = 0;
    }
    printf("pc=%08x code:", DP_SAT_CPU_M(&s->state).pc);
    for (unsigned i = 0; i < 24; i += 2) printf(" %02x%02x", saturn_peek(s, DP_SAT_CPU_M(&s->state).pc - 8 + i), saturn_peek(s, DP_SAT_CPU_M(&s->state).pc - 8 + i + 1));
    printf("\nr0-r7:"); for (int i = 0; i < 8; i++) printf(" %08x", DP_SAT_CPU_M(&s->state).r[i]); printf("\nWDT wtcsr=%02x wtcnt=%02x ipra=%04x vcrwdt=%02x", saturn_peek(s,0xfffffe80), saturn_peek(s,0xfffffe81), saturn_peek(s,0xfffffee2)<<8|saturn_peek(s,0xfffffee3), saturn_peek(s,0xfffffee4)); printf("\nFRT tier=%02x ftcsr=%02x frc=%04x ocr=%04x tcr=%02x tocr=%02x hidden ocra=%04x ocrb=%04x vcrc=%04x vcrd=%02x iprb=%04x", saturn_peek(s,0xfffffe10), saturn_peek(s,0xfffffe11), saturn_peek(s,0xfffffe12)<<8|saturn_peek(s,0xfffffe13), saturn_peek(s,0xfffffe14)<<8|saturn_peek(s,0xfffffe15), saturn_peek(s,0xfffffe16), saturn_peek(s,0xfffffe17), (saturn_peek(s,0xfffffe38)<<8|saturn_peek(s,0xfffffe39))^0xffff, (saturn_peek(s,0xfffffe3a)<<8|saturn_peek(s,0xfffffe3b))^0xffff, saturn_peek(s,0xfffffe66)<<8|saturn_peek(s,0xfffffe67), saturn_peek(s,0xfffffe68), saturn_peek(s,0xfffffe60)<<8|saturn_peek(s,0xfffffe61)); printf("\nr15=%08x pr=%08x", DP_SAT_CPU_M(&s->state).r[15], DP_SAT_CPU_M(&s->state).pr);
    if (getenv("PROBE_DUMP")) { FILE *f = fopen(getenv("PROBE_DUMP"), "wb"); if (f) { fwrite(s->state.wram + SATURN_WRAM_SIZE, 1, SATURN_WRAM_SIZE, f); fclose(f); } }   // high work RAM
    printf("\nirq_pending=%08x ims=%08x vbr=%08x\nsr=%08x\ncd hirq=%08x status=%02x fad=%u buf=%u\nscsp nonzero:", DP_SAT_IRQ_PENDING_M(&s->state), peek(s, 0x25fe00a0), (unsigned)DP_SAT_CPU_M(&s->state).vbr, DP_SAT_CPU_M(&s->state).sr, s->state.cdb.hirq, s->state.cdb.status, s->state.cdb.fad, s->state.cdb.buf_count);
    for (unsigned i = 0; i < 0x1000; i += 2) if (s->state.scsp[i] || s->state.scsp[i + 1]) printf(" %03x=%02x%02x", i, s->state.scsp[i], s->state.scsp[i + 1]);
    printf("\nsound[700..710]:"); for (unsigned i = 0; i < 16; i++) printf(" %02x", s->state.sound[0x700 + i]);
    printf("\n");
    if (argc > 4) {   // optional picture of the final state (PPM)
        static uint32_t px[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H]; unsigned w, h;
        saturn_render(s, px, &w, &h);
        FILE *o = fopen(argv[4], "wb");
        if (o) { fprintf(o, "P6\n%u %u\n255\n", w, h); for (unsigned i = 0; i < w * h; i++) { fputc(px[i] >> 16, o); fputc(px[i] >> 8, o); fputc(px[i], o); } fclose(o); }
    }
    return 0;
}
