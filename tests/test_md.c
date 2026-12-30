// Mega Drive milestone 1: header, registry, linear run, DMA record, budget cut.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/core/cart_md.h"
#include "../src/mach/mdmach.h"
#include "md_full.h"
#include "../src/platform/md/movie.h"
#include "../src/platform/md/trace.h"
#include "../src/platform/md/md_registry.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef struct { DpMdMach *m; void *first, *last; unsigned count, first_at, last_at; } SnapTest;
static void snapshot_end(void *user, uint32_t pc, uint32_t next, unsigned len) {
    SnapTest *s = user;
    (void)pc; (void)next; (void)len;
    if (++s->count == s->first_at) dp_mdmach_save(s->m, s->first);
    if (s->count == s->last_at) { dp_mdmach_save(s->m, s->last); dp_mdmach_halt(s->m); }
}

static void set_master_time(MdFull *md, unsigned master) {
    md->line = master / 3420;
    md->frame_cycles = master / 7;
    md->clock_off = master % 7;
}

static void check_zram_writes(MdFull *md, int tas) {
    for (unsigned phase = 0; phase < 7; ++phase) {
        set_master_time(md, 0);
        md->zram_phase = phase;
        uint64_t before = md->cycles;
        md_full_write8(md, 0xa00001, 0x55);
        CHECK(md->frame_cycles * 7 + md->zram_phase == phase + (tas ? 8u : 0u));
        md_full_write16(md, 0xa02000, 0x1234);
        CHECK(md->zram[0] == 0x12 && md->zram[1] == (tas ? 0x55 : 0x34));
        CHECK(md->frame_cycles * 7 + md->zram_phase == phase + (tas ? 16u : 0u));
        CHECK(md->cycles - before == md->frame_cycles);
    }
}

static void check_vram_longs(MdFull *md, int lead) {
    /* First two longs fit. Each subsequent long needs four H40 slots. */
    static const unsigned slots[] = {1076, 1844, 2484, 3124, 4240};
    set_master_time(md, 0);
    md_full_write16(md, 0xc00004, 0x8144);
    md_full_write16(md, 0xc00004, 0x8c01);
    md_full_write16(md, 0xc00004, 0x4000);
    md_full_write16(md, 0xc00004, 0);
    md->a[2] = 0xc00000;
    uint64_t before = md->cycles;
    for (unsigned i = 0; i < 7; ++i) {
        md_full_execute(md, 0x2481); /* MOVE.L D1,(A2) */
        unsigned expected = (i + 1) * 84;
        if (md_gpgx_clock(md) && i >= 2) expected = slots[i - 2] + lead * 7u;
        CHECK(md->frame_cycles * 7u + md->clock_off == expected);
        CHECK(md->cycles - before == md->frame_cycles);
    }
}

static void check_display_status(MdFull *md, unsigned blank) {
    set_master_time(md, 100u * 3420u + 700u);
    md_full_write16(md, 0xc00004, 0x8144);
    uint16_t active = md_full_read16(md, 0xc00004);
    CHECK(!(active & 8));
    md_full_write16(md, 0xc00004, 0x8104);
    CHECK(md_full_read16(md, 0xc00004) == (active | blank));
    CHECK((md_full_read8(md, 0xc00005) & 8) == blank);
    md_full_write16(md, 0xc00004, 0x8144);
    CHECK(md_full_read16(md, 0xc00004) == active);
}

/* BizHawk 2.9.1 GPGX: gpgx_advance sets VBlank without flushing the FIFO.
 * Status reads still consume slots, while data writes bypass the queue. */
static void check_bizhawk_vblank(DpMdMach *machine, MdFull *md) {
    const unsigned edge = 225u * 3420u;
    const unsigned slots[][4] = {{230, 510, 810, 970}, {352, 820, 948, 1076}};
    for (unsigned wide = 0; wide < 2; ++wide) {
        dp_mdmach_save(machine, md);
        CHECK(md_gpgx_clock(md));
        md->mul_fixed &= ~MD_PAL;
        set_master_time(md, edge - 1);
        md_full_write16(md, 0xc00004, 0x8144);
        md_full_write16(md, 0xc00004, 0x8c00 | wide);
        md_full_write16(md, 0xc00004, 0xc000); /* CRAM write */
        md_full_write16(md, 0xc00004, 0);
        for (unsigned i = 0; i < 4; ++i) md_full_write16(md, 0xc00000, 0);
        CHECK((md_full_read16(md, 0xc00004) & 0x308) == 0x100);
        /* Disable display with a full queue and reopen the CRAM port. */
        md_full_write16(md, 0xc00004, 0x8104);
        md_full_write16(md, 0xc00004, 0xc000);
        md_full_write16(md, 0xc00004, 0);
        md_full_write16(md, 0xc00000, 0x0eee);
        CHECK(md->cram[0] == 0x0eee);
        CHECK(md->frame_cycles * 7u + md->clock_off == edge - 1);
        CHECK((md_full_read16(md, 0xc00004) & 0x308) == 0x108);
        md_full_write16(md, 0xc00004, 0x8144);
        CHECK((md_full_read16(md, 0xc00004) & 0x308) == 0x100);
        md_full_write16(md, 0xc00004, 0xc000);
        md_full_write16(md, 0xc00004, 0);
        set_master_time(md, edge);
        CHECK((md_full_read16(md, 0xc00004) & 0x308) == 0x108);
        md_full_write16(md, 0xc00000, 0);
        CHECK(md->frame_cycles * 7u + md->clock_off == edge);
        for (unsigned i = 0; i < 4; ++i) {
            set_master_time(md, edge + slots[wide][i] - 1);
            CHECK((md_full_read16(md, 0xc00004) & 0x308) == (i ? 8 : 0x108));
            set_master_time(md, edge + slots[wide][i]);
            CHECK((md_full_read16(md, 0xc00004) & 0x308) == (i == 3 ? 0x208 : 8));
        }
    }
}

int main(int argc, char **argv) {
    char path[512], err[128];
    for (int named = 0; named < 2; named++) {
        DpMdMovie movie = {0};
        snprintf(path, sizeof path, "%s/fix_md_buttons%d.bk2", argc > 1 ? argv[1] : ".", named);
        CHECK(dp_md_movie_load(path, &movie, err, sizeof err));
        CHECK(movie.frames == 3 && movie.pads[0] == 16 && movie.pads[1] == 32 && movie.pads[2] == 64);
        dp_md_movie_free(&movie);
    }
    snprintf(path, sizeof path, "%s/fix_md_dma.md", argc > 1 ? argv[1] : ".");
    DpMdCart c;
    CHECK(dp_md_cart_load(&c, path, err, sizeof err) == 0);
    CHECK(c.vec[1] == 0x200);

    int r = dp_md_reg_find(0xC00004);
    CHECK(r >= 0 && !strcmp(dp_md_regs[r].name, "VDP_CTRL"));
    CHECK(dp_md_reg_find(0x200000) >= 0 && !strcmp(dp_md_regs[dp_md_reg_find(0x200000)].name, "SRAM"));

    DpMdTrace t;
    CHECK(dp_md_trace_run(&c, 1000, &t) == 0);
    CHECK(t.cut == 1);                 // the final bra.s * only ends by budget
    CHECK(t.steps == 1000);
    CHECK(t.exec_bytes == 52);         // 5 x move.w #,abs.l (8) + move.l (10) + bra.s (2)
    CHECK(t.exec_outside == 0);
    CHECK(t.ncopy == 1);
    if (t.ncopy == 1) {
        CHECK(t.copies[0].src == 0x400);
        CHECK(t.copies[0].len == 0x10);
    }
    CHECK(r >= 0 && t.reg_w[r] == 7);   // 5 word writes + the long write as 2 bus words
    dp_md_trace_free(&t);
    dp_md_cart_free(&c);
    snprintf(path, sizeof path, "%s/fix_md_loop.md", argc > 1 ? argv[1] : ".");
    CHECK(dp_md_cart_load(&c, path, err, sizeof err) == 0);
    DpMdMach *m = dp_mdmach_open(c.rom, c.size);
    size_t sz = dp_mdmach_state_size();
    void *first = malloc(sz), *expected = malloc(sz), *actual = malloc(sz);
    CHECK(m && first && expected && actual);
    if (m && first && expected && actual) {
        /* A recorder profile must not leak into the next ordinary reset. */
        setenv("DP_MD_GPGX_BUS", "1", 1);
        dp_mdmach_reset(m);
        dp_mdmach_save(m, first);
        dp_mdmach_reset_tas(m, "BizHawk 2.9.1");
        dp_mdmach_save(m, actual);
        CHECK(memcmp(first, actual, sz) != 0);
        check_display_status(actual, 8);
        check_bizhawk_vblank(m, actual);
        dp_mdmach_save(m, actual);
        check_zram_writes(actual, 1);
        dp_mdmach_save(m, actual);
        unsetenv("DP_MD_GPGX_FIFO_LEAD");
        check_vram_longs(actual, 0);
        dp_mdmach_save(m, actual);
        setenv("DP_MD_GPGX_FIFO_LEAD", "1", 1);
        check_vram_longs(actual, 12);
        dp_mdmach_reset_tas(m, "BizHawk 2.8");
        dp_mdmach_save(m, actual);
        CHECK(!memcmp(first, actual, sz));
        check_display_status(actual, 0);
        check_zram_writes(actual, 0);
        dp_mdmach_save(m, actual);
        check_vram_longs(actual, 0);
        unsetenv("DP_MD_GPGX_FIFO_LEAD");
        unsetenv("DP_MD_GPGX_BUS");
        dp_mdmach_reset(m);
        dp_mdmach_save(m, actual);
        CHECK(!memcmp(first, actual, sz));
        SnapTest s = {m, first, expected, 0, 100, 20000};
        DpMdHooks h = {0}; h.user = &s; h.on_end = snapshot_end;
        dp_mdmach_set_hooks(m, &h); dp_mdmach_reset(m);
        int cut, fault;
        dp_mdmach_run(m, 30000, &cut, &fault);
        CHECK(s.count == 20000 && !fault);
        dp_mdmach_load(m, first);
        s.count = 0; s.first_at = 0; s.last_at = 19900; s.last = actual;
        dp_mdmach_run(m, 30000, &cut, &fault);
        CHECK(s.count == 19900 && !fault);
        CHECK(memcmp(expected, actual, sz) == 0);
        dp_mdmach_state_force_cc(first, 6, 0); /* BNE false => Z set */
        dp_mdmach_load(m, first);
        CHECK(dp_mdmach_sr(m) & 4);
        dp_mdmach_state_force_cc(first, 6, 1); /* BNE true => Z clear */
        dp_mdmach_load(m, first);
        CHECK(!(dp_mdmach_sr(m) & 4));
        dp_mdmach_state_force_dbcc(first, 1, 0, 1, 0xABCD0000u, 0x2704);
        dp_mdmach_load(m, first);
        CHECK(dp_mdmach_dn(m, 0) == 0xABCD0000u); /* DBF taken, decremented to zero */
        dp_mdmach_state_force_dbcc(first, 1, 0, 0, 0xABCD0004u, 0x2704);
        dp_mdmach_load(m, first);
        CHECK(dp_mdmach_dn(m, 0) == 0xABCDFFFFu); /* DBF exhausted */
        dp_mdmach_state_force_dbcc(first, 6, 0, 0, 0xABCD0004u, 0x2704);
        dp_mdmach_load(m, first);
        CHECK(dp_mdmach_dn(m, 0) == 0xABCD0004u && !(dp_mdmach_sr(m) & 4));
    }
    free(first); free(expected); free(actual); dp_mdmach_close(m); dp_md_cart_free(&c);
    puts(fails ? "md: FAILED" : "md: ok");
    return fails != 0;
}
