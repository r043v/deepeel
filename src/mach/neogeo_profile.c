// neogeo_profile.c: convert one MAME-reference DSY3 frame (the BizHawk/MAME feed's
// BIOS-to-cartridge handoff) into an m0boy boot profile (NGB2). This used to live in
// tools/neogeo_boot_profile.py; it is part of the sync main line, so it belongs here.
#include "neogeo_machine.h"
#include "../core/dsy_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct { char device[64], name[64]; uint32_t offset, size; uint8_t *d; } Item;

static void items_free(Item *it, unsigned n) {
    for (unsigned i = 0; i < n; i++) free(it[i].d);
    free(it);
}

// mame-items.tsv: device(block name) <tab> offset <tab> size <tab> item name
static Item *items_load(const char *path, unsigned *n) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    Item *it = NULL;
    unsigned cap = 0, used = 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char device[64], name[64];
        unsigned offset, size;
        if (sscanf(line, "%63s\t%u\t%u\t%63s", device, &offset, &size, name) != 4) continue;
        if (used == cap) { cap = cap ? cap * 2 : 64; Item *t = realloc(it, cap * sizeof *t); if (!t) break; it = t; }
        snprintf(it[used].device, sizeof it[used].device, "%s", device);
        snprintf(it[used].name, sizeof it[used].name, "%s", name);
        it[used].offset = offset;
        it[used].size = size;
        it[used].d = NULL;
        used++;
    }
    fclose(f);
    *n = used;
    return it;
}

typedef struct { Item *items; unsigned n; const DsyRec *rec; char err[256]; } Prof;

static const Item *item_find(const Prof *p, const char *device, const char *name) {
    char full[80];
    if (name[0] != '0' || name[1] != '/') snprintf(full, sizeof full, "0/%s", name);   // the schema names carry the "0/" instance prefix
    else snprintf(full, sizeof full, "%s", name);
    for (unsigned i = 0; i < p->n; i++)
        if (!strcmp(p->items[i].device, device) && !strcmp(p->items[i].name, full)) return &p->items[i];
    return NULL;
}

// one MAME state item as a little-endian integer (the python value() helper)
static uint32_t item_value(const Prof *p, const char *device, const char *name) {
    const Item *it = item_find(p, device, name);
    if (!it) return 0;
    uint32_t v = 0;
    for (unsigned i = 0; i < it->size && i < 4; i++) v |= (uint32_t)it->d[i] << (8 * i);
    return v;
}

static int le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// slice every schema item out of the record's blocks
static int items_slice(Prof *p) {
    for (unsigned i = 0; i < p->n; i++) {
        Item *it = &p->items[i];
        const DsyBlk *b = dsy_find((DsyRec *)p->rec, it->device);
        if (!b || it->offset + it->size > b->len) { snprintf(p->err, sizeof p->err, "invalid native state for %s/%s", it->device, it->name); return 0; }
        it->d = malloc(it->size ? it->size : 1);
        if (!it->d) { snprintf(p->err, sizeof p->err, "out of memory"); return 0; }
        memcpy(it->d, b->d + it->offset, it->size);
    }
    return 1;
}

int dp_neogeo_ref_profile(const char *capture, uint32_t frame, const char *items_path,
                          const char *out_path, char *err, size_t cap) {
    Prof p = {0};
    snprintf(p.err, sizeof p.err, "ok");
    p.items = items_load(items_path, &p.n);
    if (!p.items || !p.n) { snprintf(err, cap, "cannot read the item schema %s", items_path); items_free(p.items, p.n); return 0; }
    DsyReader r;
    if (!dsy_open(&r, capture, 0) || r.magic != '3' || !r.aligned) {
        snprintf(err, cap, "%s: expected an aligned DSY3 capture", capture);
        dsy_close(&r); items_free(p.items, p.n); return 0;
    }
    DsyRec rec = {0};
    int have = 0;
    for (;;) {
        const int st = dsy_next(&r, &rec);
        if (st != 1) { snprintf(err, cap, "%s: frame %u is missing", capture, frame); break; }
        if (rec.frame == frame) { have = 1; break; }
        if (rec.frame > frame) { snprintf(err, cap, "%s: frame %u is missing", capture, frame); break; }
        dsy_rec_free(&rec);
    }
    if (!have) { dsy_rec_free(&rec); dsy_close(&r); items_free(p.items, p.n); return 0; }
    p.rec = &rec;
    if (!items_slice(&p)) { snprintf(err, cap, "%s: %s", capture, p.err); goto fail; }

    static const struct { const char *name; uint32_t size; } mems[5] = {
        {"wram", 65536}, {"sram", 65536}, {"zram", 2048}, {"palette", 16384}, {"vram", 69632},
    };
    const DsyBlk *mem[5];
    for (unsigned i = 0; i < 5; i++) {
        mem[i] = dsy_find(&rec, mems[i].name);
        if (!mem[i] || mem[i]->len != mems[i].size) { snprintf(err, cap, "%s: invalid size of %s", capture, mems[i].name); goto fail; }
    }
    const DsyBlk *timing = dsy_find(&rec, "bz_timing");
    const DsyBlk *sr = dsy_find(&rec, "bz_main_sr");
    const DsyBlk *pcblk = dsy_find(&rec, "main_pc");
    if (!timing || timing->len < 32 || !sr || !pcblk) { snprintf(err, cap, "%s: capture misses timing/sr/pc blocks", capture); goto fail; }

    // the consistency checks the python conversion enforced
    const long long sec = (long long)(uint64_t)(uint32_t)le32(timing->d) | (long long)(uint64_t)(uint32_t)le32(timing->d + 4) << 32;
    const long long attosec = (long long)(uint64_t)(uint32_t)le32(timing->d + 8) | (long long)(uint64_t)(uint32_t)le32(timing->d + 12) << 32;
    const uint32_t screen_frame = (uint32_t)le32(timing->d + 16);   // <qqqd: three int64 then the double
    double to_top;
    memcpy(&to_top, timing->d + 24, 8);
    long long phase = -(long long)(to_top * 12000000.0 + 0.5) % 202752;
    if (phase < 0) phase += 202752;
    unsigned __int128 cycle = (unsigned __int128)((unsigned __int128)(unsigned long long)sec * 1000000000000000000ULL +
                                                  (unsigned long long)attosec) * 12000000;
    cycle = (cycle + 500000000000000000ULL) / 1000000000000000000ULL;
    uint32_t pc = (uint32_t)le32(pcblk->d);
    if (cycle != (unsigned __int128)frame * 202752 || screen_frame != frame - 1 || (pc & 1)) {
        snprintf(err, cap, "%s: expected the Neo Geo movie's frame boundary", capture);
        goto fail;
    }
    if (item_value(&p, "bz_board", "m_use_cart_vectors") != 1 ||
        !(pc < 0x100000 || (pc >= 0xc00000 && pc < 0xc20000))) {
        snprintf(err, cap, "%s: capture must be at the MVS-to-cartridge handoff", capture);
        goto fail;
    }
    const unsigned sys = item_value(&p, "bz_systemlatch", "m_q");
    const unsigned irq = item_value(&p, "bz_board", "m_irq3_pending") |
                         item_value(&p, "bz_board", "m_display_position_interrupt_pending") << 1 |
                         item_value(&p, "bz_board", "m_vblank_interrupt_pending") << 2;
    if (item_value(&p, "bz_board", "m_display_position_interrupt_control") & 0x90) {
        snprintf(err, cap, "%s: the boot profile requires the raster timer to be disabled", capture);
        goto fail;
    }
    const unsigned vmode = item_value(&p, "bz_spritegen", "m_auto_animation_speed") << 8 |
                           item_value(&p, "bz_board", "m_display_position_interrupt_control") |
                           item_value(&p, "bz_spritegen", "m_auto_animation_disabled") << 3;
    const unsigned rtc_pins = item_value(&p, "bz_upd4990a", "m_data_in") |
                              item_value(&p, "bz_upd4990a", "m_clk") << 1 |
                              item_value(&p, "bz_upd4990a", "m_stb") << 2;
    const Item *shift = item_find(&p, "bz_upd4990a", "m_shift_reg");
    if (item_value(&p, "bz_upd4990a", "m_c") != 1) {
        snprintf(err, cap, "%s: expected the BIOS to leave the RTC in shift mode", capture);
        goto fail;
    }

    // the payload, byte for byte what the python conversion emitted
    size_t cap_len = 256 + (size_t)p.n * 8;
    for (unsigned i = 0; i < 5; i++) cap_len += mems[i].size;
    uint8_t *pl = malloc(cap_len);
    if (!pl) { snprintf(err, cap, "out of memory"); goto fail; }
    uint8_t *q = pl;
    unsigned bank_base = item_value(&p, "bz_board", "m_bank_base");
    memcpy(q, "NGB2", 4); q += 4;
{ uint32_t f = frame;
      for (unsigned i = 0; i < 4; i++, f >>= 8) *q++ = (uint8_t)(f & 255); }
    for (unsigned i = 0; i < 4; i++, bank_base >>= 8) *q++ = (uint8_t)(bank_base & 255);
    for (unsigned i = 0; i < 4; i++, phase >>= 8) *q++ = (uint8_t)(phase & 255);
    const Item *reg_d = item_find(&p, "bz_maincpu", "REG_D()");
    const Item *usp = item_find(&p, "bz_maincpu", "REG_USP()");
    if (!reg_d || !usp) { free(pl); snprintf(err, cap, "%s: invalid native state for maincpu", capture); goto fail; }
    memcpy(q, reg_d->d, reg_d->size); q += reg_d->size;
    for (unsigned i = 0; i < 4; i++, pc >>= 8) *q++ = (uint8_t)(pc & 255);
    { uint32_t uspv = le32(usp->d);
      for (unsigned i = 0; i < 4; i++, uspv >>= 8) *q++ = (uint8_t)(uspv & 255); }
    if (!sr) { free(pl); snprintf(err, cap, "%s: invalid native state for main_sr", capture); goto fail; }
    memcpy(q, sr->d, sr->len); q += sr->len;
    static const char *const zwords[12] = {"AF", "BC", "DE", "HL", "m_af2.w.l", "m_bc2.w.l", "m_de2.w.l", "m_hl2.w.l", "IX", "IY", "SP", "PC"};
    for (unsigned i = 0; i < 12; i++) {
        const Item *it = item_find(&p, "bz_audiocpu", zwords[i]);
        if (!it || it->size < 2) { free(pl); snprintf(err, cap, "%s: invalid native state for audiocpu/%s", capture, zwords[i]); goto fail; }
        memcpy(q, it->d, 2); q += 2;
    }
    static const char *const zbytes[9] = {"m_i", "m_r", "m_r2", "m_im", "m_iff1", "m_iff2", "m_halt", "m_after_ei", "m_nmi_pending"};
    for (unsigned i = 0; i < 9; i++) *q++ = (uint8_t)(item_value(&p, "bz_audiocpu", zbytes[i]) & 255);
    { uint32_t dc = item_value(&p, "bz_board", "m_display_counter");
      for (unsigned i = 0; i < 4; i++, dc >>= 8) *q++ = (uint8_t)(dc & 255); }
    static const char *const sprwords[3] = {"m_vram_offset", "m_vram_modulo", "m_vram_read_buffer"};
    for (unsigned i = 0; i < 3; i++) { uint32_t v = item_value(&p, "bz_spritegen", sprwords[i]);
        for (unsigned k = 0; k < 2; k++, v >>= 8) *q++ = (uint8_t)(v & 255); }
    { uint32_t v = vmode;
      for (unsigned k = 0; k < 2; k++, v >>= 8) *q++ = (uint8_t)(v & 255); }
    *q++ = (uint8_t)(sys & 255);
    *q++ = (uint8_t)(irq & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_spritegen", "m_auto_animation_counter") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_spritegen", "m_auto_animation_frame_counter") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_soundlatch", "m_latched_value") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_soundlatch2", "m_latched_value") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_soundlatch", "m_latch_written") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_audionmi", "m_state") >> 1 & 1);
    *q++ = (uint8_t)(rtc_pins & 255);
    *q++ = 1;   // the RTC command byte, checked above
    if (!shift || shift->size < 7) { free(pl); snprintf(err, cap, "%s: invalid native state for upd4990a/m_shift_reg", capture); goto fail; }
    *q++ = shift->d[6];
    *q++ = (uint8_t)(item_value(&p, "bz_upd4990a", "m_tp") & 255);
    *q++ = (uint8_t)(item_value(&p, "bz_upd4990a", "m_data_out") & 255);
    memcpy(q, shift->d, 6); q += 6;
    for (unsigned i = 0; i < 5; i++) { memcpy(q, mem[i]->d, mem[i]->len); q += mem[i]->len; }
    { uint32_t crcv = (uint32_t)crc32(0, pl, (uInt)(q - pl));
      for (unsigned i = 0; i < 4; i++, crcv >>= 8) *q++ = (uint8_t)(crcv & 255); }

    FILE *f = fopen(out_path, "wb");
    if (!f) { free(pl); snprintf(err, cap, "cannot create %s", out_path); goto fail; }
    const int ok = fwrite(pl, 1, (size_t)(q - pl), f) == (size_t)(q - pl);
    fclose(f);
    free(pl);
    dsy_rec_free(&rec);
    dsy_close(&r);
    items_free(p.items, p.n);
    if (!ok) { snprintf(err, cap, "cannot write %s", out_path); return 0; }
    fprintf(stderr, "deepeel neogeo: boot profile %s from %s frame %u\n", out_path, capture, frame);
    return 1;
fail:
    dsy_rec_free(&rec);
    dsy_close(&r);
    items_free(p.items, p.n);
    return 0;
}
