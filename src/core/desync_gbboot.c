// deepeel desync gb-boot ROM... [--bios F] [--bios-b F | --hle [VARIANT]] [--dmg-mode] [--gba-cgb]
//                               [--buttons LIST] [--max-frames N] [--out DIR] [--log F]
//
// A real boot ROM against the boot ROM HLE at the hand-off.  Both sides boot the same cartridge on a
// fresh m0boy machine; the first instruction at $0100 is the comparison point.  Registers, clock, VRAM
// (bank 0 and 1), OAM, HRAM, I/O, IE, WRAM and the full serialised state go into one DSY record each
// and dp_dsy_compare names the first domain and byte that differ.
//
// Side A is a boot ROM image (--bios, the Nintendo Rev 1 of the cartridge's model by default); side B
// is the HLE when the build links one (dp_gb_boot_hle), else a second image (--bios-b): the
// differential of two real boot ROMs, or the determinism of one against itself.
//
// The reference run is the oracle protocol of docs/platform/gbc/HLE.fr.md, the one the twelve traces
// of 14/12 were taken with: open, ROM, reset, boot ROM in the low pages (CGB: dp_mach_start_cgb_bios;
// DMG: the 256 bytes in $0000-$00FF, registers at zero, Z set), every write and every read of
// $0000-$0FFF, $8000-$FFFF logged with --log, cut at the first instruction at $0100.
// A boot ROM that locks (logo or checksum failure) never reaches $0100: both sides are then compared
// at the frame budget, so the HLE has to lock on the same state, not merely refuse to hand off.
#include <glob.h>
#include <strings.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dsy_capture.h"
#include "dsy4/domain_map.h"
#include "dputil.h"
#include "sha1.h"
#include "../mach/m0boy.h"
#include "../core/dpmachine.h"

// The boot ROM variants an oracle image can be (SHA-1 of the image).
typedef enum {
    DP_GB_BOOT_DMG0, DP_GB_BOOT_DMG1, DP_GB_BOOT_MGB,
    DP_GB_BOOT_CGB0, DP_GB_BOOT_CGB1, DP_GB_BOOT_AGB,
    DP_GB_BOOT_DMG_NOANIM,   // BizHawk dmg_boot.bin: no scroll, no ding, one frame
    DP_GB_BOOT_CGB_NOANIM,   // BizHawk cgb_boot.bin: no animation
    DP_GB_BOOT_SAMEBOY_DMG, DP_GB_BOOT_SAMEBOY_CGB, DP_GB_BOOT_SAMEBOY_AGB,
    DP_GB_BOOT_COUNT
} DpGbBoot;

static const struct { const char *sha1, *name; } BOOT_IMAGES[] = {
    { "4ed31ec6b0b175bb109c0eb5fd3d193da823339f", "dmg1" },
    { "1293d68bf9643bc4f36954c1e80e38f39864528d", "cgb1" },
    { "95fedf7461ed0a9c11a899f96251d5825ffa2afe", "dmg-noanim" },
    { "0e36c93c90da6edc866d6b6a2f5e6fb65aa2a5a8", "cgb-noanim" },
    { "1d0e892a317d593cc4a35f5be5473cb79cbda5e9", "agb" },
    { "eba1609da5be445cf131e498ca2303d34d5643b1", "sameboy-agb" },
    { "1a53e99f5e29c788b0e1fbbc612649e496bcb03e", "sameboy-cgb" },
    { "da853c8102acfff6b8e5a973ce0cd181f3dbb709", "sameboy-dmg" },
};
static const char *const BOOT_NAMES[DP_GB_BOOT_COUNT] = {
    "dmg0", "dmg1", "mgb", "cgb0", "cgb1", "agb", "dmg-noanim", "cgb-noanim",
    "sameboy-dmg", "sameboy-cgb", "sameboy-agb",
};
static int boot_from_name(const char *s) {
    for (int i = 0; i < DP_GB_BOOT_COUNT; i++) if (!strcmp(s, BOOT_NAMES[i])) return i;
    return -1;
}
static int boot_from_hex(const char *hex) {
    for (size_t i = 0; i < sizeof BOOT_IMAGES / sizeof *BOOT_IMAGES; i++)
        if (!strcmp(hex, BOOT_IMAGES[i].sha1)) return boot_from_name(BOOT_IMAGES[i].name);
    return -1;
}

typedef struct {
    uint8_t *data; size_t size;
    int variant;        // < 0: unidentified image
    const char *label;
} BootImage;

typedef struct {
    int hle;            // side B run through dp_gb_boot_hle
    BootImage image;
    uint8_t buttons;
    unsigned max_frames;
    const char *label;
} Side;

typedef struct {
    uint64_t steps;
    int locked;         // no hand-off: the boot ROM spins as on the console
    const char *how;
    const gbl_cpu_t *cpu;
    uint32_t frame;
} BootRun;

static struct { uint64_t steps; int done; } g;
static FILE *g_log;
static FILE *g_itrace;   // --itrace: side A's instructions, in the format of the HLE's trace
static uint32_t g_max_frames;

static void boot_on_step(DpMach *m, uint16_t pc, uint8_t op, int entry) {
    (void)op; (void)entry;
    g.steps++;
    if (g_itrace && pc != 0x0100) {
        const gbl_cpu_t *t = m->api->gbr;
        fprintf(g_itrace, "%" PRIu32 " %04x %02x %02x %04x %04x %04x %04x\n", t->cyc, pc, t->a,
                (t->zr ? 0 : 0x80) | (t->nf ? 0x40 : 0) | (t->hf ? 0x20 : 0) | (t->cf ? 0x10 : 0), t->bc, t->de, t->hl, t->sp);
    }
    if (pc != 0x0100) return;
    const gbl_cpu_t *c = m->api->gbr;
    g.done = 1;
    if (g_log)
        fprintf(g_log, "HANDOFF pc=%04x a=%02x f=%02x bc=%04x de=%04x hl=%04x sp=%04x cyc=%" PRIu32 " frame=%u steps=%" PRIu64 "\n", pc, c->a,
                (c->zr ? 0 : 0x80) | (c->nf ? 0x40 : 0) | (c->hf ? 0x20 : 0) | (c->cf ? 0x10 : 0), c->bc, c->de, c->hl, c->sp,
                c->cyc, (unsigned)*m->api->frame, g.steps);
    dp_mach_cut(m, DP_CUT_QUIT);
}
static void boot_on_write(DpMach *m, uint16_t a, uint8_t v) {
    if (g_log) fprintf(g_log, "W %" PRIu32 " pc=%04x a=%04x v=%02x\n", m->api->gbr->cyc, m->api->gbr->pc, a, v);
}
static void boot_on_read(DpMach *m, uint16_t a, uint8_t v) {
    if (g_log && (a >= 0x8000 || (a >= 0xFE00 && a < 0xFF80) || a < 0x1000))
        fprintf(g_log, "R %" PRIu32 " pc=%04x a=%04x v=%02x\n", m->api->gbr->cyc, m->api->gbr->pc, a, v);
}
// a boot ROM that locks (bad checksum) never reaches $0100 and never stops: the frame cap is the bound
static void boot_on_vblank(DpMach *m) {
    if ((uint32_t)*m->api->frame > g_max_frames) dp_mach_cut(m, DP_CUT_QUIT);
}

// The HLE's instruction trace against the real boot ROM's, line by line: the first instruction where the path (clock and
// pc) leaves it, and apart from it the first where the registers differ with how long that lasts, so a difference in a
// value that is carried but not acted on does not hide the rest.  Registers are compared when the HLE writes them.
// 0 = same, 1 = reported.
static int boot_itrace_compare(const char *a_path, const char *b_path) {
    FILE *a = fopen(a_path, "r"), *b = fopen(b_path, "r");
    if (!a || !b) { if (a) fclose(a); if (b) fclose(b); printf("itrace: no trace to compare\n"); return 0; }
    char la[96], lb[96];
    uint64_t n = 0, reg_first = 0, reg_last = 0, reg_count = 0;
    int rc = 0;
    for (;;) {
        char *ra = fgets(la, sizeof la, a), *rb = fgets(lb, sizeof lb, b);
        if (!ra && !rb) break;
        unsigned ca = 0, pa = 0, cb = 0, pb = 0;
        if (!ra || !rb || sscanf(la, "%u %x", &ca, &pa) != 2 || sscanf(lb, "%u %x", &cb, &pb) != 2 || ca != cb || pa != pb) {
            printf("itrace: the path differs at instruction %" PRIu64 " (cycle pc a f bc de hl sp)\n  A    %s  B    %s",
                   n, ra ? la : "(end)\n", rb ? lb : "(end)\n");
            rc = 1;
            break;
        }
        const size_t len = strcspn(lb, "\n");
        if (strncmp(la, lb, len) || (la[len] != '\n' && la[len] != ' ' && la[len])) {
            if (!reg_count++) {
                reg_first = n;
                printf("itrace: registers differ from instruction %" PRIu64 " (cycle pc a f bc de hl sp)\n  A    %s  B    %s", n, la, lb);
            }
            reg_last = n;
            rc = 1;
        }
        n++;
    }
    if (reg_count)
        printf("itrace: registers differ on %" PRIu64 " instructions, %" PRIu64 " to %" PRIu64 "\n", reg_count, reg_first, reg_last);
    if (!rc) printf("itrace: %" PRIu64 " instructions identical\n", n);
    else printf("itrace: %" PRIu64 " instructions on the same path\n", n);
    fclose(a); fclose(b);
    return rc;
}

// opens a free instance of the cartridge's variant and brings it to power-on with the buttons held
static DpMach *boot_open(const uint8_t *rom, size_t rom_size, uint8_t buttons) {
    int vi = dp_mach_pick_variant(rom);
    if (vi < 0) return NULL;
    DpMach *m = NULL;
    for (int ii = 0; ii < DP_GBL_MACHINES && !m; ii++) m = dp_mach_open_exclusive(vi, ii);
    if (!m) return NULL;
    dp_mach_set_rom(m, rom, (uint32_t)rom_size);
    m->api->set_buttons(buttons);
    dp_mach_power_on(m);
    return m;
}

static int boot_run(DpMach *m, const uint8_t *rom, const Side *s, BootRun *r) {
    const DpGblApi *api = m->api;
    memset(&g, 0, sizeof g);
    memset(r, 0, sizeof *r);
    g_max_frames = s->max_frames;
    const uint8_t *image = s->image.data;
    int cgb = s->image.size > 0x100;
    // a colour console boots in colour mode whatever the cartridge (power-on set it from $143), and this runtime has
    // no KEY0 compatibility mode: the cartridge's mode comes back at the hand-off, as the HLE does
    const uint8_t cart_mode = *api->cgb;
    if (!s->hle && cgb) *api->cgb = 1;
    if (s->hle) {
        // a lock spins to the frame budget inside the HLE: the machine is compared where the real one spins
        int rc = dp_gb_boot_hle(m, s->image.variant, s->max_frames);
        if (rc < 0) {
            const char *why = m->api->boot_hle_reason ? m->api->boot_hle_reason(s->image.variant) : NULL;
            fprintf(stderr, "desync gb-boot: the HLE does not run this boot ROM variant%s%s\n", why ? ": " : "",
                    why ? why : "");
            return -1;
        }
        g.done = 1;
        if (rc > 0) { r->locked = 1; r->how = "logo or checksum failure"; }
    } else if (cgb) {
        dp_mach_start_cgb_bios(m, image, 0);
    } else {
        // DMG: the boot ROM is the low page until the CPU leaves it
        memcpy(api->rom, image, 0x100);
        m->cgb_bios = image; m->cgb_bios_mapped = 0;
        gbl_cpu_t *cpu = api->gbr;
        cpu->pc = cpu->sp = cpu->bc = cpu->de = cpu->hl = 0; cpu->a = cpu->nf = cpu->hf = cpu->cf = 0; cpu->zr = 1;
    }
    dp_mach_attach(m, NULL, boot_on_step, getenv("DEEPEEL_GBBOOT_NOWATCH") ? NULL : boot_on_read, getenv("DEEPEEL_GBBOOT_NOWATCH") ? NULL : boot_on_write, boot_on_vblank);
    uint64_t last = 0; unsigned idle = 0;
    while (!g.done) {
        int cut = dp_mach_run(m);
        // a DMG boot ROM sits in $0000-$00FF only: restore the cartridge there once the CPU has left
        if (!cgb && !m->cgb_bios_mapped) memcpy(api->rom, rom, 0x100);
        if (g.done) break;
        if (cut == DP_CUT_HALT) { r->locked = 1; r->how = "halted"; break; }
        if (cut == DP_CUT_QUIT || (uint32_t)*api->frame > s->max_frames) {
            r->locked = 1; r->how = "no hand-off within the frame budget"; break;
        }
        // any other cut resumes; a machine that cuts without ever executing is a lock too
        idle = g.steps == last ? idle + 1 : 0; last = g.steps;
        if (idle > 1000) { r->locked = 1; r->how = "stopped by the machine"; break; }
    }
    if (!cgb && !m->cgb_bios_mapped) memcpy(api->rom, rom, 0x100);
    if (!s->hle) *api->cgb = cart_mode;
    r->steps = g.steps;
    r->cpu = api->gbr;
    r->frame = (uint32_t)*api->frame;
    return 0;
}

// the serialised state as named fields: where state_io puts each chunk, then the runtime's names (gbl_state_describe)
// for the addresses inside those chunks.  Bytes no field covers (structure padding) are "pad".
typedef struct { const uint8_t *p; uint32_t len, off; } Chunk;
typedef struct { char name[32]; uint32_t off, len; } Field;
typedef struct {
    Chunk chunk[96]; unsigned nchunk; uint32_t size;
    Field field[192]; unsigned nfield;
} Layout;
static void layout_chunk(void *data, uint32_t bytes, void *ctx) {
    Layout *l = ctx;
    if (l->nchunk < 96) l->chunk[l->nchunk++] = (Chunk){ data, bytes, l->size };
    l->size += bytes;
}
static void layout_field(const char *name, const void *p, uint32_t bytes, void *ctx) {
    Layout *l = ctx;
    const uint8_t *q = p;
    for (unsigned i = 0; i < l->nchunk && l->nfield < 192; i++) {
        const Chunk *c = &l->chunk[i];
        if (q < c->p || q >= c->p + c->len) continue;
        Field *f = &l->field[l->nfield++];
        snprintf(f->name, sizeof f->name, "%s", name);
        f->off = c->off + (uint32_t)(q - c->p); f->len = bytes;
        return;
    }
}
static int field_order(const void *a, const void *b) {
    const Field *x = a, *y = b;
    return x->off < y->off ? -1 : x->off > y->off;
}
static const Field *layout_find(const Layout *l, const char *name) {
    for (unsigned i = 0; i < l->nfield; i++) if (!strcmp(l->field[i].name, name)) return &l->field[i];
    return NULL;
}
static void layout_domain(DpDm *z, const Layout *l, const uint8_t *state) {
    uint32_t at = 0;
    for (unsigned i = 0; i < l->nfield; i++) {
        const Field *f = &l->field[i];
        if (f->off < at) continue;
        if (f->off > at) dp_dm_bytes(z, "pad", state + at, f->off - at);
        dp_dm_bytes(z, f->name, state + f->off, f->len);
        at = f->off + f->len;
    }
    if (l->size > at) dp_dm_bytes(z, "pad", state + at, l->size - at);
}

// one record: the named small state first (the report reads "regs.bc"), the memory images, then the
// complete serialised state, which catches whatever the named domains leave out
static int boot_record(DpMach *m, const char *path) {
    const DpGblApi *a = m->api;
    const gbl_cpu_t *c = a->gbr;
    DpDomainMap *map = dp_dm_new();
    if (!map) return 0;
    uint8_t *state = malloc(dp_mach_state_bytes(m));
    if (!state) { dp_dm_free(map); return 0; }
    dp_mach_save(m, state);
    static Layout l;
    memset(&l, 0, sizeof l);
    a->state_io(layout_chunk, &l, 0);
    a->state_describe(layout_field, &l);
    qsort(l.field, l.nfield, sizeof *l.field, field_order);
    // the memories whole, at the size this instance streams them (a colour machine has two VRAM and eight WRAM banks)
    const Field *vr = layout_find(&l, "vram"), *wr = layout_find(&l, "wram");
    if (!vr || !wr) { free(state); dp_dm_free(map); return 0; }
    DpDm *z = dp_dm_domain(map, "regs");
    dp_dm_field(z, "pc", &c->pc, sizeof c->pc, 2); dp_dm_field(z, "sp", &c->sp, sizeof c->sp, 2);
    dp_dm_field(z, "a", &c->a, 1, 1); dp_dm_field(z, "ime", &c->ime, 1, 1);
    dp_dm_field(z, "bc", &c->bc, sizeof c->bc, 2); dp_dm_field(z, "de", &c->de, sizeof c->de, 2); dp_dm_field(z, "hl", &c->hl, sizeof c->hl, 2);
    dp_dm_field(z, "z", &c->zr, 1, 1); dp_dm_field(z, "n", &c->nf, 1, 1); dp_dm_field(z, "h", &c->hf, 1, 1); dp_dm_field(z, "c", &c->cf, 1, 1);
    dp_dm_field(z, "rom_bank", &c->rom_bank, sizeof c->rom_bank, 2);
    z = dp_dm_domain(map, "clock");
    dp_dm_field(z, "cyc", &c->cyc, sizeof c->cyc, 4); dp_dm_field(z, "frame", a->frame, sizeof *a->frame, 4); dp_dm_field(z, "next_evt", &c->next_evt, sizeof c->next_evt, 4);
    dp_dm_bytes(dp_dm_domain(map, "io"), "io", a->io, 0x80);
    dp_dm_bytes(dp_dm_domain(map, "ie"), "ie", a->ie, 1);
    dp_dm_bytes(dp_dm_domain(map, "vram0"), "vram", a->vram, vr->len < 0x2000 ? vr->len : 0x2000);
    if (vr->len > 0x2000) dp_dm_bytes(dp_dm_domain(map, "vram1"), "vram", a->vram + 0x2000, vr->len - 0x2000);
    dp_dm_bytes(dp_dm_domain(map, "oam"), "oam", a->oam, 0xA0);
    dp_dm_bytes(dp_dm_domain(map, "hram"), "hram", a->hram, 0x80);
    dp_dm_bytes(dp_dm_domain(map, "wram"), "wram", a->wram, wr->len);
    layout_domain(dp_dm_domain(map, "state"), &l, state);
    DpDsyWriter w;
    int ok = dp_dsy_open(&w, path);
    if (ok) {
        *dp_dm_aligned(map) = w.aligned;
        DpDomain d[16];
        unsigned n = dp_dm_domains(map, d, 16, NULL);
        const char *names[16]; const uint8_t *data[16]; uint32_t lens[16];
        for (unsigned i = 0; i < n; i++) { names[i] = d[i].name; data[i] = d[i].data; lens[i] = d[i].len; }
        // DEEPEEL_GBBOOT_DUMP=DIR: every domain as a raw file under DIR/<record stem>.<domain> (development:
        // to look at a difference by hand)
        const char *dump = getenv("DEEPEEL_GBBOOT_DUMP");
        if (dump) {
            char stem[600]; snprintf(stem, sizeof stem, "%s", path);
            char *dot = strrchr(stem, '.'); if (dot) *dot = 0;
            const char *base = strrchr(stem, '/'); base = base ? base + 1 : stem;
            for (unsigned i = 0; i < n; i++) {
                char p[1200]; snprintf(p, sizeof p, "%s/%s.%s", dump, base, names[i]);
                FILE *f = fopen(p, "wb");
                if (f) { fwrite(data[i], 1, lens[i], f); fclose(f); }
            }
        }
        ok = !dp_dm_failed(map) && dp_dsy_frame(&w, (uint32_t)*a->frame, n, names, data, lens);
        dp_dm_done(map);
        dp_dsy_close(&w);
        if (ok) {   // the field names beside the record, read by the comparison report
            char mp[1100]; snprintf(mp, sizeof mp, "%s.map", path);
            FILE *nf = fopen(mp, "w");
            if (nf) { dp_dm_describe(map, nf); fclose(nf); }
        }
    }
    dp_dm_free(map);
    free(state);
    return ok;
}

static void print_run(const char *side, const Side *s, const BootRun *r) {
    const gbl_cpu_t *c = r->cpu;
    if (r->locked) {
        printf("%s %-14s locked: %s (%" PRIu64 " instructions, frame %u)\n", side, s->label, r->how, r->steps, r->frame);
        return;
    }
    printf("%s %-14s hand-off: A=%02X F=%02X BC=%04X DE=%04X HL=%04X SP=%04X IME=%d cyc=%" PRIu32 " frame=%" PRIu32 " (%" PRIu64 " instructions)\n",
           side, s->label, c->a, (c->zr ? 0 : 0x80) | (c->nf ? 0x40 : 0) | (c->hf ? 0x20 : 0) | (c->cf ? 0x10 : 0),
           c->bc, c->de, c->hl, c->sp, c->ime, c->cyc, r->frame, r->steps);
}

static int boot_load(BootImage *img, const char *path) {
    size_t n = 0;
    uint8_t *d = du_read_file(path, &n);
    if (!d || (n != 0x100 && n != 0x900)) {
        fprintf(stderr, "gb-boot: %s is not a boot ROM image (256 or 2304 bytes)\n", path);
        free(d);
        return 0;
    }
    img->data = d; img->size = n;
    uint8_t h[20]; char hex[41];
    dp_sha1(d, n, h);
    for (unsigned i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    img->variant = boot_from_hex(hex);
    img->label = img->variant >= 0 ? BOOT_NAMES[img->variant] : "unknown image";
    return 1;
}

// the Nintendo Rev 1 boot ROM of the cartridge's model, among the firmware directory's images
static char *boot_default(int cgb_cart) {
#ifdef DP_FIRMWARE_DIR
    char pat[600];
    snprintf(pat, sizeof pat, "%s/%s/[[]BIOS[]]*Boot ROM*(Rev 1).%s", DP_FIRMWARE_DIR, cgb_cart ? "cgb" : "gb", cgb_cart ? "gbc" : "gb");
    glob_t gl;
    if (!glob(pat, 0, NULL, &gl) && gl.gl_pathc) { char *p = strdup(gl.gl_pathv[0]); globfree(&gl); return p; }
    globfree(&gl);
#else
    (void)cgb_cart;
#endif
    return NULL;
}

static uint8_t boot_buttons(const char *list) {
    static const struct { const char *name; uint8_t bit; } B[] = {
        { "a", 0x01 }, { "b", 0x02 }, { "select", 0x04 }, { "start", 0x08 },
        { "right", 0x10 }, { "left", 0x20 }, { "up", 0x40 }, { "down", 0x80 },
    };
    uint8_t mask = 0;
    char buf[128];
    snprintf(buf, sizeof buf, "%s", list);
    for (char *t = strtok(buf, ",+ "); t; t = strtok(NULL, ",+ ")) {
        int hit = 0;
        for (size_t i = 0; i < sizeof B / sizeof *B; i++) if (!strcasecmp(t, B[i].name)) { mask |= B[i].bit; hit = 1; }
        if (!hit) { fprintf(stderr, "gb-boot: unknown button %s (right,left,up,down,a,b,select,start)\n", t); return 0; }
    }
    return mask;
}

int dp_desync_gbboot(int argc, char **argv) {
    static const char *const USAGE =
        "usage: deepeel desync gb-boot ROM... [--bios F] [--bios-b F | --hle [VARIANT]] [--dmg-mode] [--gba-cgb] [--buttons LIST]\n"
        "              [--max-frames N] [--out DIR] [--log F] [--itrace]\n";
    const char *bios = NULL, *bios_b = NULL, *out = NULL, *log = NULL;
    int dmg_mode = 0, gba_cgb = 0, hle = 0, hle_variant = -1, itrace = 0;
    unsigned max_frames = 4000;
    uint8_t buttons = 0;
    const char *roms[64]; int nroms = 0;
    for (int i = 3; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(a, "--bios-b") && i + 1 < argc) bios_b = argv[++i];
        else if (!strcmp(a, "--hle")) {
            hle = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                hle_variant = boot_from_name(argv[++i]);
                if (hle_variant < 0) { fprintf(stderr, "gb-boot: unknown variant %s (dmg0, dmg1, mgb, cgb0, cgb1, agb, dmg-noanim, cgb-noanim, sameboy-dmg, sameboy-cgb, sameboy-agb)\n", argv[i]); return 2; }
            }
        }
        else if (!strcmp(a, "--dmg-mode")) dmg_mode = 1;
        else if (!strcmp(a, "--itrace")) itrace = 1;
        else if (!strcmp(a, "--gba-cgb")) gba_cgb = 1;
        else if (!strcmp(a, "--buttons") && i + 1 < argc) {
            int bad = 0;
            for (const char *t = argv[i + 1]; *t; t++) if (!strchr("righleftupdownabse,ct+", *t)) bad = 1;
            if (bad) { fprintf(stderr, "gb-boot: unknown button in %s (right,left,up,down,a,b,select,start)\n", argv[i + 1]); return 2; }
            buttons = boot_buttons(argv[++i]);
        }
        else if (!strcmp(a, "--max-frames") && i + 1 < argc) max_frames = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(a, "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(a, "--log") && i + 1 < argc) log = argv[++i];
        else if (a[0] == '-') { fprintf(stderr, "gb-boot: unknown option %s\n%s", a, USAGE); return 2; }
        else if (nroms < 64) roms[nroms++] = a;
    }
    if (!nroms) { fputs(USAGE, stderr); return 2; }
    // without a second image the side B is the HLE of the cartridge's model's boot ROM
    if (!bios_b && !hle) hle = 1;

    // the two sides run one after the other on the same cartridge copy, which --dmg-mode edits once
    int failed = 0, diverged = 0;
    for (int k = 0; k < nroms && !failed; k++) {
        size_t rom_size = 0;
        uint8_t *rom = du_read_file(roms[k], &rom_size);
        if (!rom) { fprintf(stderr, "gb-boot: cannot read %s\n", roms[k]); failed = 1; break; }
        if (dmg_mode) rom[0x143] = 0x00;
        int cgb_cart = rom_size > 0x143 && (rom[0x143] & 0x80);
        const char *ref = bios;
        char *found = NULL;
        if (!ref) { found = boot_default(cgb_cart); ref = found; }
        if (!ref) { fprintf(stderr, "gb-boot: no --bios and no boot ROM image found in the firmware directory\n"); free(rom); failed = 1; break; }
        Side A = { 0, { NULL, 0, -1, NULL }, buttons, max_frames }, B = { 0, { NULL, 0, -1, NULL }, buttons, max_frames };
        if (!boot_load(&A.image, ref)) { free(found); free(rom); failed = 1; break; }
        if (gba_cgb) {
            // Gambatte 2.3, GBA compatibility mode: 13 bytes at $00F3 neutralise the animation call (tas.c)
            static const uint8_t delta[13] = { 0xff, 0, 0xcd, 3, 0x35, 0xaa, 0x31, 0x90, 0x94, 0, 0, 0, 0 };
            if (A.image.size != 0x900) fprintf(stderr, "gb-boot: --gba-cgb patches a CGB boot ROM; %s ignored here\n", A.image.label);
            else { for (unsigned i = 0; i < sizeof delta; ++i) A.image.data[0xf3 + i] += delta[i]; A.image.variant = -1; A.image.label = "cgb-gba"; }
        }
        A.label = A.image.label;
        if (hle) {
            B.hle = 1;
            B.image.variant = hle_variant >= 0 ? hle_variant : cgb_cart ? DP_GB_BOOT_CGB1 : DP_GB_BOOT_DMG1;
            static char lbl[32]; snprintf(lbl, sizeof lbl, "hle-%s", BOOT_NAMES[B.image.variant]);
            B.label = lbl;
        } else {
            if (!boot_load(&B.image, bios_b)) { free(A.image.data); free(found); free(rom); failed = 1; break; }
            B.label = B.image.label;
        }

        char dir[900];
        if (out) snprintf(dir, sizeof dir, "%s", out);
        else {
            const char *base = strrchr(roms[k], '/'); base = base ? base + 1 : roms[k];
            char stem[512]; snprintf(stem, sizeof stem, "%s", base);
            char *dot = strrchr(stem, '.'); if (dot) *dot = 0;
            snprintf(dir, sizeof dir, "output/gb-boot/%s%s", stem, dmg_mode ? "-dmg" : "");
        }
        du_mkdir_p(dir);
        char pa[1100], pb[1100];
        snprintf(pa, sizeof pa, "%s/boot.dsy", dir);
        snprintf(pb, sizeof pb, "%s/%s.dsy", dir, hle ? "hle" : "boot-b");
        printf("%s%s\n", roms[k], dmg_mode ? " (DMG mode)" : "");
        char ia[1100], ib[1100];
        snprintf(ia, sizeof ia, "%s/boot.itrace", dir);
        snprintf(ib, sizeof ib, "%s/%s.itrace", dir, hle ? "hle" : "boot-b");
        if (itrace && !hle) { fprintf(stderr, "gb-boot: --itrace compares a boot ROM with the HLE\n"); itrace = 0; }
        DpMach *m = boot_open(rom, rom_size, buttons);
        if (!m) { fprintf(stderr, "gb-boot: no machine for mapper %02x\n", rom[0x147]); failed = 1; }
        BootRun ra, rb;
        int ok = 0;
        if (m) {
            if (log) g_log = fopen(log, "w");
            if (itrace) g_itrace = fopen(ia, "w");
            if (!boot_run(m, rom, &A, &ra)) { print_run("A", &A, &ra); ok = boot_record(m, pa); }
            else { fprintf(stderr, "gb-boot: the HLE cannot run this variant\n"); failed = 1; }
            if (g_log) { fclose(g_log); g_log = NULL; }
            if (g_itrace) { fclose(g_itrace); g_itrace = NULL; }
            dp_mach_close(m);
        }
        if (ok) {
            m = boot_open(rom, rom_size, buttons);
            if (log) g_log = fopen(log, "a");
            if (itrace) { remove(ib); setenv("GBL_BOOT_HLE_TRACE", ib, 1); }
            if (!m || boot_run(m, rom, &B, &rb)) { fprintf(stderr, "gb-boot: side B failed\n"); failed = 1; }
            else {
                print_run("B", &B, &rb);
                if (!boot_record(m, pb)) failed = 1;
                else {
                    DpDsyOptions o; memset(&o, 0, sizeof o);
                    o.show = 24; o.ranges = 1;
                    uint32_t compared = 0;
                    int rc = dp_dsy_compare(pa, pb, &o, stdout, &compared);
                    if (rc < 0) failed = 1; else if (rc) diverged = 1;
                    if (itrace && boot_itrace_compare(ia, ib)) diverged = 1;
                }
            }
            if (g_log) { fclose(g_log); g_log = NULL; }
            if (m) dp_mach_close(m);
        }
        if (!failed) printf("records: %s, %s\n", pa, pb);
        free(A.image.data); free(B.image.data); free(found); free(rom);
    }
    return failed ? 2 : diverged ? 1 : 0;
}
