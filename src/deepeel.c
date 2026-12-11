#ifdef __GLIBC__
#include <malloc.h>
#endif
// deepeel.c: command line front-end.
//
//   deepeel explore rom.gb [options] [--json f] [--text f] [--cov f] [--gui]
//   deepeel explore rom.gb --play [...]   play sessions (m0boy-style coverage)
//   deepeel map rom.gb [--json f] [--text f]        static map only
//   deepeel regs gb                                 dump the GB register registry
//   deepeel dis rom.gb bank:addr [n]                disassemble n instructions
#include <signal.h>
#include <malloc.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "../include/deepeel.h"
#include "core/platforms.h"
#include "core/compat.h"
#include "explore/md_ref_feed.h"
#include "core/md5.h"
#include "core/sha1.h"
#include "core/cart.h"
#include "core/cart_md.h"
#include "core/gbs.h"
#include "core/music_index.h"
#include "core/music_index_seeds.h"
#include <zlib.h>   // crc32: the .verified sidecar records the dump CRC the index is keyed by
#include "core/zip.h"   // dp_read_rom_file: the GBS rip may also be read from a zip member
int dp_gbs_fetch(const char *game, const char *dir, char *out_gbs, size_t cap, char *err, size_t errsz);   // core/gbsfetch.c (network, not in the core lib)
#include "explore/frontier.h"
#include "explore/md_trace.h"
#include "core/machine.h"
#include "core/sta.h"
#include "mach/m0boy.h"
#include "core/snapshot_png.h"
#include "explore/results.h"
#include "explore/coverage_defaults.h"
#include "report/report.h"
#include "gui/fbwatch.h"
#include "explore/stop.h"
#include "gui/kmapwin.h"
#include "cpu/sm83/sm83.h"
#include "platform/sega/sega.h"
#include "platform/msx/msx.h"
#include "platform/sega/explore.h"
#include "platform/md/md_registry.h"
#include "mach/mdmach.h"
#include "cpu/m68k/m68k.h"
#include "cpu/tlcs900/tlcs900.h"
#include "cpu/v30mz/v30mz.h"
#include "platform/ngp/ngp_platform.h"
#include "platform/ws/ws_platform.h"
#include "platform/saturn/saturn_platform.h"
#include "platform/nes/explore.h"
#include "platform/pce/explore.h"
#include "platform/pce/pce.h"
#include "core/dpmovie.h"
#include "platform/nes/tas.h"
#include "platform/pce/tas.h"
#include "explore/tas.h"

#include "explore/core.h"
#include "explore/auto.h"
#include "explore/tasshot.h"
// the kernel reaches the summary composer through weak symbols: one strong reference makes the archive member link
const void *const dp_tasshot_keep[] = { (const void *)dp_tasshot_capture, (const void *)dp_tasshot_finish };
#include "explore/seedset.h"
#include "core/bizhawk.h"
#include "core/tasdb.h"
#include "core/desync.h"
#include "core/domain_map.h"
#include "mach/neogeo_machine.h"
#include "core/sha256.h"
#include "core/dsy_reader.h"
#include "core/dputil.h"
static const char *argv_cov(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--cov")) return argv[i + 1];
    return NULL;
}

static const char *argv_opt(int argc, char **argv, const char *name) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}
// kernel (--core) outputs shared by every platform: --cov, --map (PNG or text), --summary, --text
static void core_outputs(int argc, char **argv, const char *id, const char *rom, const DpMachine *m, const DpCoreResult *r) {
    if (dp_core_write_romdata(argv_opt(argc, argv, "--romdata"), r) < 0) fprintf(stderr, "deepeel: cannot write --romdata\n");
    if (dp_core_write_evidence(argv_opt(argc, argv, "--evidence"), id, r) < 0) fprintf(stderr, "deepeel: cannot write --evidence\n");
    dp_core_write_cov(argv_cov(argc, argv), id, m, r);
    if (argv_opt(argc, argv, "--rtcode") && r->ra.n) { FILE *rf = fopen(argv_opt(argc, argv, "--rtcode"), "w"); if (rf) { dp_ramarch_write(&r->ra, rf, id); fclose(rf); } }
    if (dp_core_write_map(argv_opt(argc, argv, "--map"), id, rom, r) < 0) fprintf(stderr, "deepeel: cannot write --map\n");
    if (dp_core_write_summary(argv_opt(argc, argv, "--summary"), id, r) < 0) fprintf(stderr, "deepeel: cannot write --summary\n");
    const char *t = argv_opt(argc, argv, "--text");
    if (t) { FILE *f = fopen(t, "w"); if (f) { dp_core_report(f, id, r); fclose(f); } }
}

static uint8_t *nes_read_file(const char *path, size_t *size);
// --jobs auto: one explorer per core left free (all but two), bounded by available RAM at ~1.5 GiB
// per explorer. Decided once at launch (not re-tuned while running); stderr says what was chosen.
static int auto_jobs(void) {
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    long n = cpus > 2 ? cpus - 2 : 1;
    FILE *f = fopen("/proc/meminfo", "r");
    char ln[128];
    while (f && fgets(ln, sizeof ln, f)) {
        unsigned long kb;
        if (sscanf(ln, "MemAvailable: %lu kB", &kb) == 1) {
            long byram = (long)(kb / (1536ul * 1024ul));
            if (byram < n) n = byram;
            break;
        }
    }
    if (f) fclose(f);
    if (n < 1) n = 1;
    fprintf(stderr, "deepeel: --jobs auto -> %ld explorers (%ld cores online)\n", n, cpus);
    return (int)n;
}

int dp_lr_command(int argc, char **argv);
int dp_bh_command(int argc, char **argv);
// --mapwin [SCALE]: handled once in main() (kernel live map); the per-platform parsers only skip it and its optional scale
static int skip_mapwin(int argc, char **argv, int *i) {
    if (strcmp(argv[*i], "--mapwin")) return 0;
    if (*i + 1 < argc && argv[*i + 1][0] >= '1' && argv[*i + 1][0] <= '8' && !argv[*i + 1][1]) (*i)++;
    return 1;
}
static int cmd_nes(int argc, char **argv);
static int cmd_pce(int argc, char **argv);
static int cmd_maprender(int argc, char **argv);

#include <dirent.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include "cli_common.h"
#include "core/dpmachine.h"
#include "core/emuprofile.h"

static void usage(void) {
    fprintf(stderr,
            "deepeel — ROM memory-map explorer (generic kernel: GB, NES, PCE, MD, NGP, WS, GP32, SG/SMS/GG/MSX)\n\n"
            "  deepeel ROM --live-coverage [--out DIR] [--snap-window FRAMES] [--snap-radius BYTES]\n"
            "  deepeel ROM --snap-target OFFSET|FIRST-LAST [--out DIR]\n"
            "  deepeel explore rom.gb [options]\n"
            "  deepeel z80 explore <sg|sms|gg|msx> ROM [--mapper NAME] [options]\n"
            "  deepeel nes explore ROM [options]\n"
            "  deepeel pce explore ROM [options]\n"
            "  deepeel md explore ROM [options]\n"
            "  deepeel neogeo explore mslug.zip [--bios neogeo.zip] [options]   (no --bios: HLE BIOS)\n"
            "  deepeel ngp explore ROM [options]          Neo Geo Pocket / Pocket Color\n"
            "  deepeel ws explore ROM [options]            WonderSwan / WonderSwan Color\n"
            "  deepeel saturn play IMAGE [--bios FILE | --bios-handoff FILE [--boot-cache DIR] | --bios-hle PROFILE] [--nvram FILE] [--cart-ram-4m] [--mute]\n"
            "  deepeel saturn explore IMAGE [--load ADDR] [--entry ADDR] [--sh2-coverage FILE] [options]\n"
            "  deepeel gp32 explore APP [--bios F] [--card F] [--code F] [--cpi N] [options]   GP32 (.fxe .gxb .zpk)\n"
            "  deepeel lr explore CORE ROM [options]       libretro core as machine\n"
            "  deepeel z80|md|ngp|ws dis ROM addr [instruction-count]\n"
            "  deepeel dis rom.gb bank:addr [n]\n"
            "  deepeel regs <gb|nes|pce|md|ngp|ws|sg|sms|gg|msx|gp32|saturn|neogeo>   dump the register registry\n"
            "  deepeel map rom.gb                           static map only (pointer tables, padding)\n"
            "  deepeel maprender rom.gb in.map out.map.png [--meta f]\n"
            "  deepeel mapx x.map.png out [--chunk NAME]    extract one chunk of a map PNG\n"
            "  deepeel covmap ROM in.cov out.png [--title T] render a .cov (reference coverage) as a map PNG\n\n"
            "common options (every platform):\n"
            "    --max-total N        global step wall\n"
            "    --jobs N|auto        parallel workers sharing one frontier\n"
            "    --unbounded          lift every cap (forks, queue, spool, paths, steps, memory): only exhaustion or SIGINT stops\n"
            "    --state-dir D        persist the frontier/spool/coverage; --resume continues it\n"
            "    --frontier-lz4       compress saved frontier records\n"
            "    --cov-transfer ROM COV   replay another revision's coverage as seeds where the instruction windows match byte for byte\n"
            "    --cov-hits COV      seed the heat from a coverage file's hit counts (the max wins)\n"
            "    --entry bank:addr    extra seed (repeatable);  --seed-banks  seed every bank\n"
            "    --tas f / --tas-dir D   replay movies (VBA .vmv/.vbm, BizHawk .bk2, GMV, FM2, text log); --tas-any-rom accepts another revision\n"
            "    --no-sessions --no-solve --no-closure --no-infer --no-exact-state ...   switch one technique off (see docs/COUVERTURE.fr.md)\n"
            "    --mapwin [SCALE]     live ROM map window;  --watch [FPS]  game screen window (SDL2)\n"
            "    --gbs FILE / --gbs-fetch [NAME] / --music-index [FILE]   seed entry points from music rips\n"
            "    --text f / --json f / --summary f / --cov f / --romdata f / --map f / --html f   outputs\n"
            "                         (--map: PNG with heat and embedded chunks; .map or .txt writes the plain text)\n"
            "retired options of the former GB engine (--play, --queue, --gui, --human ...) are ignored with a notice\n");
}

static int parse_entry(const char *s, uint16_t *bank, uint16_t *addr) {
    char *end;
    long b = strtol(s, &end, 0);
    if (end == s || *end != ':' || b < 0 || b > 65535) return 0;
    const char *start = end + 1;
    long a = strtol(start, &end, 16); // addresses are hexadecimal
    if (end == start || *end || a < 0 || a > 0xFFFF) return 0;
    *bank = (uint16_t)b;
    *addr = (uint16_t)a;
    return 1;
}

// --- --tas-dir: movie discovery ------------------------------------------------
static int mov_ext(const char *name) {
    static const char *exts[] = { ".vmv", ".vbm", ".bk2", ".gbm", ".fm2", ".log", ".gmv" };
    size_t n = strlen(name);
    for (int i = 0; i < 7; i++) {
        size_t e = strlen(exts[i]);
        if (n > e && !strcasecmp(name + n - e, exts[i])) return 1;
    }
    return 0;
}

// longest common substring between the lowercase alnum forms of both names
static int title_score(const char *file, const char *title) {
    char a[256], b[64];
    size_t na = 0, nb = 0;
    for (const char *p = file; *p && na < sizeof a - 1; p++)
        if (isalnum((unsigned char)*p)) a[na++] = (char)tolower((unsigned char)*p);
    a[na] = 0;
    for (const char *p = title; *p && nb < sizeof b - 1; p++)
        if (isalnum((unsigned char)*p)) b[nb++] = (char)tolower((unsigned char)*p);
    b[nb] = 0;
    int best = 0;
    for (size_t i = 0; i < nb; i++)
        for (size_t j = 0; j < na; j++) {
            int l = 0;
            while (i + l < nb && j + l < na && b[i + l] == a[j + l]) l++;
            if (l > best) best = l;
        }
    return best;
}

static void tas_collect_dir(const char *dir, const char *title, const char **tas, int *n, int max) {
    DIR *d = opendir(dir);
    if (!d) {
        fprintf(stderr, "deepeel: --tas-dir %s: %s\n", dir, strerror(errno));
        return;
    }
    char (*names)[256] = calloc(2048, 256);
    if (!names) {
        closedir(d);
        return;
    }
    int nn = 0;
    struct dirent *e;
    while ((e = readdir(d)) && nn < 2048) {
        if (e->d_name[0] == '.') continue;
        if (!mov_ext(e->d_name)) continue;
        snprintf(names[nn], 256, "%s", e->d_name);
        nn++;
    }
    closedir(d);
    for (int i = 1; i < nn; i++) { // insertion sort, best title match first
        char cur[256];
        snprintf(cur, sizeof cur, "%s", names[i]);
        int cs = title_score(cur, title);
        int j = i - 1;
        while (j >= 0 && title_score(names[j], title) < cs) {
            snprintf(names[j + 1], 256, "%s", names[j]);
            j--;
        }
        snprintf(names[j + 1], 256, "%s", cur);
    }
    for (int i = 0; i < nn && *n < max; i++) {
        char *full = malloc(strlen(dir) + strlen(names[i]) + 2);
        if (!full) break;
        sprintf(full, "%s/%s", dir, names[i]);
        tas[(*n)++] = full;
        fprintf(stderr, "deepeel: --tas-dir: movie %s\n", full);
    }
    free(names);
}


static int write_file(const char *path, const DpBuf *b) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "deepeel: cannot write %s\n", path);
        return 0;
    }
    fwrite(b->p, 1, b->len, f);
    fclose(f);
    return 1;
}


static int cmd_md(int argc, char **argv);
static int g_drain_only; // frontier drain: no root seeding, only the saved frontier runs
// the runtime-code archive: one line per distinct instruction run from RAM, input of the recompiler

// the executed WRAM/HRAM code as byte variants, input of m0boy's `gbrecomp --ram-code`

// append extra {pc, bank} seeds to the kernel's arrays (the caller's extras are copied);
// 0 ok, -1 on allocation failure (the existing seeds are kept)
static int core_seed_append(uint32_t **pcs, uint16_t **bks, DpSeedRegs **regs, size_t *n,
                            const uint32_t *apcs, const uint16_t *abks, const DpSeedRegs *aregs, size_t an) {
    if (!an) return 0;
    uint32_t *p = realloc(*pcs, (*n + an) * sizeof *p);
    uint16_t *b = realloc(*bks, (*n + an) * sizeof *b);
    if (!p || !b) { free(p); return -1; }
    memcpy(p + *n, apcs, an * sizeof *p);
    memcpy(b + *n, abks, an * sizeof *b);
    *pcs = p; *bks = b;
    if (aregs) {
        DpSeedRegs *r;
        if (!*regs) {   // the seeds already in the array carry no registers
            r = malloc((*n + an) * sizeof *r);
            if (!r) return -1;
            for (size_t i = 0; i < *n; i++) { r[i].a = 0xFF; r[i].sp = 0xFFFF; }
        } else {
            r = realloc(*regs, (*n + an) * sizeof *r);
            if (!r) return -1;
        }
        memcpy(r + *n, aregs, an * sizeof *r);
        *regs = r;
    }
    *n += an;
    return 0;
}

/* append one confirmed entry-point seed (GBS verify or music index); grows the arrays;
 * a/sp are the register seeds (0xFF/0xFFFF: leave A/SP at their start value) */
static int seed_push(uint32_t **pcs, uint16_t **bks, DpSeedRegs **regs, int *n,
                     uint32_t pc, uint16_t bank, uint8_t a, uint16_t sp) {
    uint32_t *np = realloc(*pcs, (*n + 1) * sizeof **pcs);
    if (!np) return -1;
    *pcs = np;
    uint16_t *nb = realloc(*bks, (*n + 1) * sizeof **bks);
    if (!nb) return -1;
    *bks = nb;
    DpSeedRegs *nr = realloc(*regs, (*n + 1) * sizeof **regs);
    if (!nr) return -1;
    *regs = nr;
    (*pcs)[*n] = pc; (*bks)[*n] = bank;
    (*regs)[*n].a = a; (*regs)[*n].sp = sp;
    (*n)++;
    return 0;
}

/* dp_rom_index -> "bank N $ADDR" for the report; bank 0 maps $0000-$3FFF directly */
static void rom_str(char *out, size_t cap, uint32_t rom) {
    if (rom < 0x4000) snprintf(out, cap, "bank 0 $%04x", rom);
    else snprintf(out, cap, "bank %u $%04x", rom >> 14, 0x4000 + (rom & 0x3FFF));
}

// Options of the retired GB engine: accepted and ignored (with one stderr line) so existing scripts keep running;
// the generic kernel has its own budgets (--max-total, --unbounded, --state-dir ...).
static int retired_option(const char *a, int *i, int argc) {
    static const char *const valued[] = { "--queue", "--queue-max", "--queue-mem", "--max-paths", "--loop-cap", "--nocredit-cut",
        "--covered-keep", "--closure-rounds", "--spool-cap-mb", "--frontier-cap-gb", "--seed-cap", "--mem-cap", "--time-limit",
        "--search-limit", "--fork-site-cap", "--tier", "--yield-min", "--yield-window", "--stagnation", "--epoch", "--frames",
        "--seed", "--checkpoints", "--stall", "--tas-ckpt", "--tas-ckpt-secs", "--tas-ckpt-max", "--tas-rng-share", "--tas-rng-per",
        "--tas-rng-frames", "--uniform-hold", "--fork-paths", "--from-png", "--export-playable", "--export-slot", "--inputs",
        "--input", NULL };
    static const char *const flags[] = { "--play", "--seed-banks", "--no-context-evict", "--no-irq-fork", "--no-key-fork",
        "--no-p1-fork", "--no-siblings", "--no-provenance", "--no-covered-prune", "--until-static", "--tas-solo", "--session-cells",
        "--gui", "--human", "--spool-to-frontier", "--ram-code-forced", "--no-tas-rng", "--tas-ckpt-live", NULL };
    for (int k = 0; valued[k]; k++)
        if (!strcmp(a, valued[k]) && *i + 1 < argc) { fprintf(stderr, "deepeel: %s: retired option, ignored\n", a); ++*i; return 1; }
    for (int k = 0; flags[k]; k++)
        if (!strcmp(a, flags[k])) { fprintf(stderr, "deepeel: %s: retired option, ignored\n", a); return 1; }
    return 0;
}

static int cmd_explore(int argc, char **argv) {
    const char *text = NULL, *path = NULL;
    const char *summary = NULL;
    const char *gbs_path = NULL, *gbs_name = NULL, *gbs_dir = NULL;
    int gbs_fetch = 0;
    const char *midx_path = NULL;
    int midx_given = 0;
    const char *tas_dirs[64];
    int tas_dirs_n = 0;
    const char *gb_wdump = NULL;
    int watch = 0;
    DpConfig cfg;
    dp_config_defaults(&cfg);
    struct { const char *tas[8]; int tas_n; int tas_any_rom; } scfg = { {0}, 0, 0 };   // --tas movies (the kernel reads --state-dir/--resume itself)
    uint16_t eb[32];
    DpCoreConfig gkcfg; dp_core_config_default(&gkcfg); gkcfg.visits_per_pc = 2000000;   // frame waits are long loops   // --core: the generic kernel instead of the GB explorer
    uint16_t ea[32];
    int entries = 0;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--core")) { /* accepted, no effect: the kernel is the only engine */ }
        else if (dp_core_parse_option(&gkcfg, argc, argv, i)) { i += dp_core_parse_option(&gkcfg, argc, argv, i) - 1; }   // kernel options first: --attract-frames etc. mean the kernel's here
        else if (!strcmp(a, "--json") && i + 1 < argc) ++i;   // written by core_outputs
        else if (!strcmp(a, "--text") && i + 1 < argc) text = argv[++i];
        else if (!strcmp(a, "--rtcode") && i + 1 < argc) ++i;   // written by core_outputs (the kernel's runtime code archive)
        else if (!strcmp(a, "--ram-code") && i + 1 < argc) ++i;   // accepted for compatibility, no longer produced (use --rtcode)
        else if (!strcmp(a, "--summary") && i + 1 < argc) summary = argv[++i];
        else if (!strcmp(a, "--cov") && i + 1 < argc) ++i;   // written by core_outputs
        else if (!strcmp(a, "--map") && i + 1 < argc) ++i;   // written by core_outputs
        else if (!strcmp(a, "--html") && i + 1 < argc) ++i;   // written by core_outputs
        else if (skip_mapwin(argc, argv, &i)) {}
        else if (!strcmp(a, "--watch-dump") && i + 1 < argc) { gb_wdump = argv[++i]; setenv("DP_WATCH_SMOOTH", "0", 0); if (!watch) watch = 30; }
        else if (!strcmp(a, "--watch")) {
            watch = 30;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') watch = atoi(argv[++i]);
            if (watch < 1) watch = 1;
            if (watch > 60) watch = 60;
        }
        else if (!strcmp(a, "--max-steps") && i + 1 < argc) cfg.max_steps_path = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--max-total") && i + 1 < argc) cfg.max_steps_total = strtoull(argv[++i], NULL, 0);
        else if (!strcmp(a, "--queue-max") && i + 1 < argc) gkcfg.queue_max = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--jobs") && i + 1 < argc) { ++i; cfg.jobs = !strcmp(argv[i], "auto") ? auto_jobs() : atoi(argv[i]); }
        else if (!strcmp(a, "--no-pointer-scan")) cfg.no_pointer_scan = 1;
        else if (!strcmp(a, "--gbs") && i + 1 < argc) gbs_path = argv[++i];
        else if (!strcmp(a, "--gbs-fetch")) {   // optional NAME; when omitted it is derived from the ROM file name
            gbs_fetch = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') gbs_name = argv[++i];
        }
        else if (!strcmp(a, "--gbs-dir") && i + 1 < argc) gbs_dir = argv[++i];
        else if (!strcmp(a, "--music-index")) {   // optional FILE; defaults to output/music_index/music_index.bin
            midx_given = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') midx_path = argv[++i];
        }
        else if (!strcmp(a, "--entry") && i + 1 < argc && entries < 32) {
            if (!parse_entry(argv[++i], &eb[entries], &ea[entries])) {
                fprintf(stderr, "deepeel: bad --entry '%s' (bank:addr)\n", argv[i]);
                return 2;
            }
            entries++;
        }
        // play sessions
        else if (!strcmp(a, "--tas") && i + 1 < argc && scfg.tas_n < (int)(sizeof scfg.tas / sizeof *scfg.tas)) scfg.tas[scfg.tas_n++] = argv[++i];
        else if (!strcmp(a, "--tas-dir") && i + 1 < argc && tas_dirs_n < 64) tas_dirs[tas_dirs_n++] = argv[++i];
        else if (!strcmp(a, "--tas-any-rom")) scfg.tas_any_rom = 1;
        else if (retired_option(a, &i, argc)) {}
        else if (!path) path = a;
        else { fprintf(stderr, "deepeel: unknown option %s\n", a); return 2; }
    }
    if (!path) {
        usage();
        return 2;
    }
    char err[256];
    {   // Mega Drive ROMs: alias of `deepeel md explore` (forking exploration)
        DpMdCart mc;
        if (dp_md_cart_load(&mc, path, err, sizeof err) == 0) {
            dp_md_cart_free(&mc);
            char tot[32];
            char *av[12] = {"deepeel", "md", "explore", (char *)path};
            int n = 4;
            if (scfg.tas_n > 1) {
                fprintf(stderr, "deepeel: Mega Drive currently accepts one GMV movie\n");
                return 2;
            }
            if (scfg.tas_n == 1) { av[n++] = "--tas"; av[n++] = (char *)scfg.tas[0]; }
            if (cfg.max_steps_total) {
                snprintf(tot, sizeof tot, "%llu", (unsigned long long)cfg.max_steps_total);
                av[n++] = "--max-total";
                av[n++] = tot;
            }
            if (text) {
                av[n++] = "--text";
                av[n++] = (char *)text;
            }
            return cmd_md(n, av);
        }
    }
    {   // HuCard images (.pce): alias of `deepeel pce explore`
        size_t pl = strlen(path);
        if (pl > 4 && !strcasecmp(path + pl - 4, ".pce")) {
            char *av[12] = {"deepeel", "pce", "explore", (char *)path};
            int n = 4;
            if (cfg.max_steps_total) {
                static char tot[32];
                snprintf(tot, sizeof tot, "%llu", (unsigned long long)cfg.max_steps_total);
                av[n++] = "--max-total";
                av[n++] = tot;
            }
            if (text) { av[n++] = "--text"; av[n++] = (char *)text; }
            return cmd_pce(n, av);
        }
    }
    {   // iNES images: alias of `deepeel nes explore` (6502 forking exploration)
        size_t nsize = 0;
        uint8_t *ndata = nes_read_file(path, &nsize);
        if (ndata) {
            int ines = nsize >= 16 && !memcmp(ndata, "NES\x1a", 4);
            free(ndata);
            if (ines) {
                char *av[12] = {"deepeel", "nes", "explore", (char *)path};
                int n = 4;
                if (cfg.max_steps_total) {
                    static char tot[32];
                    snprintf(tot, sizeof tot, "%llu", (unsigned long long)cfg.max_steps_total);
                    av[n++] = "--max-total";
                    av[n++] = tot;
                }
                if (text) { av[n++] = "--text"; av[n++] = (char *)text; }
                return cmd_nes(n, av);
            }
        }
    }
    DpCart *cart = dp_cart_load(path, err, sizeof err);
    if (!cart) {
        fprintf(stderr, "deepeel: %s\n", err);
        return 1;
    }
    // GBS rip: --gbs-fetch downloads the game's rip from gbs.joshw.info, --gbs reads a
    // local file; the data block is verified against this ROM (per-bank best match —
    // rips are patched and trimmed) and its init/play become confirmed seeds, the
    // counterpart of the speculative pointer scan.  Never silent: the full match report.
    DpGbs gbs; DpGbsMatch gmatch; memset(&gmatch, 0, sizeof gmatch);
    uint32_t *gbs_pcs = NULL; uint16_t *gbs_bks = NULL; DpSeedRegs *gbs_regs = NULL; int gbs_seeds = 0;
    if (gbs_path || gbs_fetch) {
        char gpath[1024], gerr[256];
        if (gbs_path) snprintf(gpath, sizeof gpath, "%s", gbs_path);
        else {
            const char *name = gbs_name; char auto_name[256];
            if (!name) {   // ROM file name minus its (...) tags and extension, like tasfetch
                const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
                size_t k = 0; int depth = 0;
                for (; *b && k + 1 < sizeof auto_name; b++) {
                    if (*b == '(') depth++;
                    else if (*b == ')') { if (depth) depth--; }
                    else if (!depth) auto_name[k++] = *b;
                }
                auto_name[k] = 0;
                char *dot = strrchr(auto_name, '.'); if (dot && dot != auto_name) *dot = 0;
                name = auto_name;
            }
            if (dp_gbs_fetch(name, gbs_dir ? gbs_dir : "output/gbs", gpath, sizeof gpath, gerr, sizeof gerr)) {
                fprintf(stderr, "deepeel: --gbs-fetch: %s\n", gerr);
                dp_cart_free(cart);
                return 1;
            }
        }
        size_t gn; uint8_t *gbuf = dp_read_rom_file(gpath, &gn, gerr, sizeof gerr);
        if (!gbuf || dp_gbs_parse(gbuf, gn, &gbs, gerr, sizeof gerr)) {
            fprintf(stderr, "deepeel: --gbs %s: %s\n", gpath, gerr);
            free(gbuf);
            dp_cart_free(cart);
            return 1;
        }
        double thr = 0.9;
        if (getenv("DEEPEEL_GBS_MATCH")) {
            double v = atof(getenv("DEEPEEL_GBS_MATCH"));
            if (v > 0 && v <= 1) thr = v;
        }
        unsigned nmatch = dp_gbs_verify(&gbs, cart->rom, cart->rom_size, thr, &gmatch);
        printf("gbs: \"%s\" songs %u first %u load $%04x init $%04x play $%04x (data %zu bytes, match %u/%u banks, threshold %.0f%%)\n",
               gbs.title, gbs.songs, gbs.first, gbs.load, gbs.init, gbs.play, gbs.data_size, nmatch, gmatch.rip_banks, thr * 100);
        if (gmatch.frag_scanned)   // no bank matched: the rip relocated by fragment vote
            printf("gbs: no byte-identical bank; fragments %u/%u found in ROM, dominant delta $%zx (%u votes)\n",
                   gmatch.frag_matched, gmatch.frag_total, gmatch.frag_dom_delta, gmatch.frag_dom_votes);
        for (unsigned r = 0; r < gmatch.rip_banks; r++) {
            if (!gmatch.bank[r].bytes) continue;
            if (gmatch.bank[r].matched)
                printf("gbs: rip bank %u -> rom bank %u (%u/%zu bytes, %u%%)\n", r, gmatch.bank[r].rom_bank,
                       gmatch.bank[r].best, gmatch.bank[r].bytes, (unsigned)(gmatch.bank[r].best * 100 / gmatch.bank[r].bytes));
            else if (!gmatch.frag_scanned)
                printf("gbs: rip bank %u -> ? (best bank %u, %u%%; second %u%%)\n", r, gmatch.bank[r].rom_bank,
                       (unsigned)(gmatch.bank[r].best * 100 / gmatch.bank[r].bytes),
                       (unsigned)(gmatch.bank[r].second * 100 / gmatch.bank[r].bytes));
        }
        int push_fail = 0;
        if (gmatch.init_bank >= 0) {
            printf("gbs: init -> rom bank %u $%04x\n", gmatch.init_bank, gmatch.init_addr);
            /* the init call carries the first song in A (GBS calling convention);
             * the boot state's stack ($FFFE) is kept — the header's stack byte
             * convention is not settled (see the S_ADDR arbitration note) */
            push_fail |= seed_push(&gbs_pcs, &gbs_bks, &gbs_regs, &gbs_seeds, gmatch.init_addr, (uint16_t)gmatch.init_bank, (uint8_t)gbs.first, 0xFFFF);
        } else printf("gbs: init $%04x not mapped to this ROM (player stub or unmatched bank)\n", gbs.init);
        if (gmatch.play_bank >= 0) {
            printf("gbs: play -> rom bank %u $%04x\n", gmatch.play_bank, gmatch.play_addr);
            push_fail |= seed_push(&gbs_pcs, &gbs_bks, &gbs_regs, &gbs_seeds, gmatch.play_addr, (uint16_t)gmatch.play_bank, 0xFF, 0xFFFF);
        } else printf("gbs: play $%04x not mapped to this ROM (player stub or unmatched bank)\n", gbs.play);
        /* the verified (rip, dump) pair is knowledge: the sidecar line records
         * the ROM mapping the byte-verify just proved (dump CRC32, rip bank ->
         * ROM bank, init/play in ROM space) so the music-index build ingests
         * it and --music-index alone re-seeds this game later — the same facts
         * the BAB rows carry, discovered by the tool instead of a database.
         * Never written when nothing mapped: a failed verify is not knowledge. */
        if (gbs_seeds) {
            char vpath[1100];
            snprintf(vpath, sizeof vpath, "%s.verified", gpath);
            uint32_t dump_crc = (uint32_t)crc32(0, cart->rom, (uInt)cart->rom_size);
            char needle[32];
            snprintf(needle, sizeof needle, "crc=%08x ", dump_crc);
            int seen = 0;
            FILE *rf = fopen(vpath, "r");
            if (rf) {
                char line[800];
                while (fgets(line, sizeof line, rf)) if (strstr(line, needle)) seen = 1;
                fclose(rf);
            }
            if (seen) printf("gbs: verified pair crc=%08x already recorded in %s\n", dump_crc, vpath);
            else {
                FILE *vf = fopen(vpath, "a");
                if (!vf) fprintf(stderr, "deepeel: cannot write %s\n", vpath);
                else {
                    char banks[4 * DP_GBS_MAX_BANKS] = "";
                    size_t bo = 0;
                    for (unsigned b = 0; b < gmatch.rip_banks && bo + 16 < sizeof banks; b++)
                        bo += (size_t)snprintf(banks + bo, sizeof banks - bo, "%s%d", b ? "," : "",
                                               gmatch.bank[b].matched ? (int)gmatch.bank[b].rom_bank : -1);
                    const char *rb = strrchr(path, '/'); rb = rb ? rb + 1 : path;
                    // `rom=` last: the dump file name can carry spaces
                    fprintf(vf, "dump crc=%08x load=%u data_size=%zu banks=%s", dump_crc, gbs.load, gbs.data_size, banks);
                    if (gmatch.init_bank >= 0)
                        fprintf(vf, " init_rom=%u", (unsigned)gmatch.init_bank * 0x4000u + (gmatch.init_addr & 0x3FFF));
                    if (gmatch.play_bank >= 0)
                        fprintf(vf, " play_rom=%u", (unsigned)gmatch.play_bank * 0x4000u + (gmatch.play_addr & 0x3FFF));
                    if (gmatch.frag_scanned && gmatch.frag_dom_votes)
                        fprintf(vf, " frag_delta=%zu frag_votes=%u", gmatch.frag_dom_delta, gmatch.frag_dom_votes);
                    fprintf(vf, " rom=%s\n", rb);
                    fclose(vf);
                    printf("gbs: verified pair recorded in %s (the music-index build ingests it)\n", vpath);
                }
            }
        }
        free(gbuf);
        if (push_fail) {   // same cleanup as the other early exits of the option block
            fprintf(stderr, "deepeel: cannot allocate GBS seeds\n");
            free(gbs_pcs); free(gbs_bks); free(gbs_regs);
            dp_cart_free(cart);
            return 1;
        }
        if (!nmatch && !gbs_seeds) {   // an explicit --gbs that maps nothing is a hard failure, never a silent one
            fprintf(stderr, "deepeel: --gbs: no seed could be mapped to this ROM (threshold %.0f%%)\n", thr * 100);
            dp_cart_free(cart);
            return 1;
        }
    }
    // Music-rip index (DPMDX002, tools/music_index.py export --bin): the shared CLI
    // glue (src/core/music_index_seeds.c) loads the index, runs the three lookup
    // tiers over this dump (CRC32 exact, normalized header title, game identity)
    // and reports the match.  Every seed found joins the GBS seeds with the rip's
    // calling convention (init carries song 0 in A on the rip's stack); the log
    // names the tier that carried each one (identity transfer across a region is
    // weaker evidence than an exact dump CRC — never mixed up silently).
    if (midx_given || access("output/music_index/music_index.bin", F_OK) == 0) {
        static const char *const plats_gb[] = {"GB"};
        char norm[32];
        dp_midx_norm_title(cart->rom + 0x134, norm, sizeof norm);
        DpMusicIndex mix;
        DpMusicSeed *mseeds = NULL; size_t mn = 0; DpMusicSeedStats mst;
        const char *const rip_dirs[] = { "output/gbs", "output/joshw" };
        const char *rb = strrchr(path, '/'); rb = rb ? rb + 1 : path;
        DpMusicSeedCtx mctx = { rip_dirs, 2, cart->rom, cart->rom_size, rb };
        int mrc = dp_music_seeds_cli(midx_given ? (midx_path ? midx_path : "") : NULL,
                                     plats_gb, 1, cart->rom, cart->rom_size, cart->rom_size,
                                     norm, &mseeds, &mn, &mst, &mix, &mctx);
        if ((mrc == DP_MUSIC_SEEDS_LOAD_ERR && midx_given) || mrc == DP_MUSIC_SEEDS_ALLOC) {
            free(gbs_pcs); free(gbs_bks); free(gbs_regs); dp_cart_free(cart);
            return 1;
        }
        if (mrc >= 0) {
            int alloc_fail = 0;
            for (size_t i = 0; i < mn && !alloc_fail; i++) {   // dedup against the GBS seeds already queued
                int dup = 0;
                for (int j = 0; j < gbs_seeds; j++) if (gbs_bks[j] == mseeds[i].bank && gbs_pcs[j] == mseeds[i].pc) dup = 1;
                if (!dup && seed_push(&gbs_pcs, &gbs_bks, &gbs_regs, &gbs_seeds,
                                      mseeds[i].pc, mseeds[i].bank, mseeds[i].a, mseeds[i].sp)) alloc_fail = 1;
            }
            for (size_t i = 0; i < mn; i++) {   // per-entry provenance: the tier that carried it and the rip
                if (mseeds[i].entry == 0xFFFFFFFFu) continue;            // runtime-verified: no index row behind it
                if (i && mseeds[i].entry == mseeds[i - 1].entry) continue;
                DpMusicRec r; dp_midx_rec(&mix, mseeds[i].entry, &r);
                char sinit[20] = "-", splay[20] = "-";
                if (r.init_rom != 0xFFFFFFFFu) rom_str(sinit, sizeof sinit, r.init_rom);
                if (r.play_rom != 0xFFFFFFFFu) rom_str(splay, sizeof splay, r.play_rom);
                uint8_t t = mseeds[i].tier;
                printf("music-index: [%s] %s/%s: init %s, play %s\n",
                       dp_music_seeds_tier_name(t), r.source, r.format, sinit, splay);
            }
            if (alloc_fail) {
                fprintf(stderr, "deepeel: cannot allocate music-index seeds\n");
                free(gbs_pcs); free(gbs_bks); free(gbs_regs);
                free(mseeds);
                dp_midx_free(&mix);
                dp_cart_free(cart);
                return 1;
            }
        }
        free(mseeds);
        if (mrc >= 0) dp_midx_free(&mix);
    }
    const DpPlatform *plat = dp_platform_gb();
    // the discovered movies join the explicit --tas ones (the worker list caps at 8)
    for (int i = 0; i < tas_dirs_n; i++)
        tas_collect_dir(tas_dirs[i], cart->title, scfg.tas, &scfg.tas_n, (int)(sizeof scfg.tas / sizeof *scfg.tas));
    DpResults res;
    dp_results_init(&res, cart, plat);
    // cascading seed budgets (z80 branch): the re-seeding phases share one
    // total (2x the per-phase cap); each phase spends from the solde left by
    // the previous ones, refusals for a spent solde are counted
    dp_static_scan(&res);
    dp_disc_add(&res, "static-scan", 0); // method shares: the static baseline
    int vi = dp_mach_pick_variant(cart->rom);
    if (vi < 0) {
        fprintf(stderr, "deepeel: no machine variant compiled for MBC %s\n", dp_mbc_name(cart->mbc));
        dp_results_free(&res);
        dp_cart_free(cart);
        return 1;
    }
    {
        const char *note = dp_mach_mapper_note(cart->rom);
        if (note) fprintf(stderr, "deepeel: warning: %s\n", note);
    }
    DpMach *mach = dp_mach_open(vi, 0);
    dp_mach_set_rom(mach, cart->rom, cart->rom_size);
    {
        gkcfg.max_total = cfg.max_steps_total;
        gkcfg.max_path_steps = getenv("DEEPEEL_GB_PATH_STEPS") ? strtoull(getenv("DEEPEEL_GB_PATH_STEPS"), NULL, 0) : 1000;   // short paths, many entries: Zelda 39 M steps 4x the natural bytes of 100000-step paths
        gkcfg.jobs = cfg.jobs > 1 ? (unsigned)cfg.jobs : 1;
        for (int i = 2; i + 1 < argc; i++) if (!strcmp(argv[i], "--jobs") && !strcmp(argv[i + 1], "auto")) { gkcfg.jobs = (unsigned)auto_jobs(); gkcfg.adaptive = 1; }
        gkcfg.hooks = dp_machine_gb_hooks();
        gkcfg.rom_image = cart->rom; gkcfg.rom_image_size = cart->rom_size;
        dp_mach_reset(mach);   // power-on state
        DpMachine *km = dp_machine_gb(mach);
        int rc = 1;
        if (km) {
            dp_machine_gb_source(km, cart->rom, cart->rom_size);
            DpTas gt; memset(&gt, 0, sizeof gt);
            uint8_t *gmasks = NULL;
            if (scfg.tas_n >= 1) {   // GB pad (a1 b2 select4 start8 right16 left32 up64 down128) -> kernel mask; recorder sync profiles are not applied here
                char terr[160] = "";
                if (dp_tas_load(scfg.tas[0], &gt, terr, sizeof terr) && gt.frames) {
                    char why[256];
                    int match = dp_tas_rom_match(&gt, cart->rom, cart->rom_size, why, sizeof why);
                    if (match == 0 && !scfg.tas_any_rom) {   // another revision desyncs by construction
                        fprintf(stderr, "deepeel: TAS %s refused: recorded on another ROM (%s); --tas-any-rom forces it\n", gt.source, why);
                        dp_tas_free(&gt); memset(&gt, 0, sizeof gt);
                    } else if (match == 1) fprintf(stderr, "deepeel: TAS %s: ROM identity verified (%s)\n", gt.source, why);
                }
                const char *bios = getenv("DEEPEEL_TAS_CGB_BIOS");
                if (!(bios && *bios) && DP_GBL_COLOR_BUILD && (cart->rom[0x143] & 0x80) && dp_tas_needs_cgb_bios(&gt)) {
                    static char found[4096];
                    if (dp_tas_find_cgb_bios(&gt, path, found, sizeof found))
                        fprintf(stderr, "deepeel: CGB BIOS identity verified (%s)\n", found);
                    else {   // without its boot ROM the movie desyncs by construction
                        fprintf(stderr, "deepeel: --tas: the movie needs a CGB boot ROM that was not found (2304 bytes, put it next to the ROM or in ~/.config/deepeel)\n");
                        dp_tas_free(&gt); km->close(km);
                        dp_results_free(&res); dp_cart_free(cart);
                        return 1;
                    }
                } else if (bios && *bios) {
                    if (!(cart->rom[0x143] & 0x80) ||
                        !DP_GBL_COLOR_BUILD) {
                        snprintf(terr, sizeof terr, "CGB BIOS requires a CGB cartridge and a DP_GBL_CGB build");
                    } else if (dp_tas_load_cgb_bios(&gt, bios, terr, sizeof terr)) {
                        fprintf(stderr, "deepeel: CGB BIOS identity verified (%s)\n", bios);
                    }
                    if (!gt.cgb_bios_loaded) {
                        fprintf(stderr, "deepeel: --tas: %s\n", terr);
                        dp_tas_free(&gt); km->close(km);
                        dp_results_free(&res); dp_cart_free(cart);
                        return 1;
                    }
                }
                if (gt.frames && (gmasks = malloc(gt.frames))) {
                    for (uint32_t f = 0; f < gt.frames; f++)
                        gmasks[f] = dp_movie_gb_pad(gt.masks[f]);
                    if (getenv("DEEPEEL_TAS_MASKS")) {   // the movie as tools/lr_dsy masks (U D L R B A Select Start), for the reference side
                        FILE *mf = fopen(getenv("DEEPEEL_TAS_MASKS"), "wb");
                        if (mf) {
                            for (uint32_t f = 0; f < gt.frames; f++)
                                fputc(dp_tas_reference_pad(gt.masks[f]), mf);
                            fclose(mf);
                        }
                    }
                    gkcfg.tas_masks = gmasks; gkcfg.tas_frames = gt.frames;
                    gkcfg.tas_timeline_frames = gt.timeline_frames;
                    gkcfg.dsy_rom = path; gkcfg.dsy_movie = scfg.tas[0];
                    // the recorder's sync profile, for a replay only: --random-movie takes the pad masks and leaves the machine alone
                    // (the profile restarts the boot ROM and rewrites RAM, which kills a run started from a saved state)
                    if (!gkcfg.random_movie) dp_machine_gb_set_tas(km, &gt);
                    if (gkcfg.tas_summary) {   // summary picture identity: movie, ROM, source emulator (TASVideos API), profile applied
                        static char prof[200], emu[96]; const char *mb = strrchr(scfg.tas[0], '/'), *rb = strrchr(path, '/');
                        if (!gkcfg.tas_name) gkcfg.tas_name = mb ? mb + 1 : scfg.tas[0];
                        if (!gkcfg.tas_rom) gkcfg.tas_rom = rb ? rb + 1 : path;
                        if (!gkcfg.tas_profile) { dp_tas_profile(&gt, prof, sizeof prof); gkcfg.tas_profile = prof; }
                        if (!gkcfg.tas_emu) { dp_tasshot_emu(path, gt.timeline_frames, scfg.tas[0], emu, sizeof emu); gkcfg.tas_emu = emu; }
                    }
                } else fprintf(stderr, "deepeel: --tas: %s\n", terr);
            }
            uint32_t *gseed_pc = NULL; uint16_t *gseed_bk = NULL; DpSeedRegs *gseed_regs = NULL;
            uint64_t gseed_refused = 0;
            size_t gseed_cap = cfg.no_pointer_scan || gkcfg.replay_only ? 0 :
                (getenv("DEEPEEL_GB_POINTER_SEEDS") ? (size_t)atol(getenv("DEEPEEL_GB_POINTER_SEEDS")) : 40000);
            if (gkcfg.unbounded && gseed_cap) gseed_cap = cart->rom_size;
            if (gseed_cap) {   // pointer-table entry discovery (core_gbseeds.c), to match the GB explorer's speculative seeds
                gkcfg.n_seeds = dp_core_gb_pointer_seeds(cart->rom, cart->rom_size, gseed_cap, &gseed_pc, &gseed_bk, &gseed_refused);
                if (gkcfg.n_seeds == SIZE_MAX) {
                    free(gmasks); dp_tas_free(&gt); km->close(km);
                    dp_results_free(&res); dp_cart_free(cart);
                    fprintf(stderr, "deepeel: cannot allocate pointer seed scan\n");
                    return 1;
                }
                gkcfg.seeds = gseed_pc; gkcfg.seed_banks = gseed_bk;
            }
            if (entries) {
                size_t total = gkcfg.n_seeds + (size_t)entries;
                uint32_t *pcs = malloc(total * sizeof *pcs);
                uint16_t *banks = malloc(total * sizeof *banks);
                DpSeedRegs *regs = malloc(total * sizeof *regs);
                if (!pcs || !banks || !regs) {
                    free(pcs); free(banks); free(regs); free(gseed_pc); free(gseed_bk);
                    free(gmasks); dp_tas_free(&gt); km->close(km);
                    dp_results_free(&res); dp_cart_free(cart);
                    fprintf(stderr, "deepeel: cannot allocate explicit entry seeds\n");
                    return 1;
                }
                if (gkcfg.n_seeds) {
                    memcpy(pcs, gseed_pc, gkcfg.n_seeds * sizeof *pcs);
                    memcpy(banks, gseed_bk, gkcfg.n_seeds * sizeof *banks);
                }
                for (size_t i = 0; i < total; i++) { regs[i].a = 0xFF; regs[i].sp = 0xFFFF; }   // explicit entries carry no registers
                for (int i = 0; i < entries; i++) {
                    pcs[gkcfg.n_seeds + (size_t)i] = ea[i];
                    banks[gkcfg.n_seeds + (size_t)i] = ea[i] >= 0x4000 ?
                        (eb[i] || cart->mbc == DP_MBC5 ? eb[i] : 1) : 0;
                }
                free(gseed_pc); free(gseed_bk);
                gseed_pc = pcs; gseed_bk = banks; gseed_regs = regs;
                gkcfg.n_seeds = total; gkcfg.seeds = pcs; gkcfg.seed_banks = banks; gkcfg.seed_regs = regs;
            }
            if (gbs_seeds) {   // confirmed GBS entry points join the speculative seeds
                if (core_seed_append(&gseed_pc, &gseed_bk, &gseed_regs, &gkcfg.n_seeds, gbs_pcs, gbs_bks, gbs_regs, (size_t)gbs_seeds)) {
                    free(gbs_pcs); free(gbs_bks); free(gbs_regs);
                    free(gseed_pc); free(gseed_bk); free(gseed_regs);
                    free(gmasks); dp_tas_free(&gt); km->close(km);
                    dp_results_free(&res); dp_cart_free(cart);
                    fprintf(stderr, "deepeel: cannot allocate GBS seeds\n");
                    return 1;
                }
                gkcfg.seeds = gseed_pc; gkcfg.seed_banks = gseed_bk; gkcfg.seed_regs = gseed_regs;
            }
            free(gbs_pcs); free(gbs_bks); free(gbs_regs);   // copied into the kernel's seed arrays above
            gbs_pcs = NULL; gbs_bks = NULL; gbs_regs = NULL; gbs_seeds = 0;
            DpCoreResult kr;
            if (watch) {
                gkcfg.watch_every = (unsigned)(60 / watch);
                if (gkcfg.tas_frames) {
                    const char *base = strrchr(gt.source, '/');
                    dp_fbwatch_caption(base ? base + 1 : gt.source);
                }
                dp_fbwatch_start("deepeel gb watch");
            }
            rc = dp_core_explore_cli(km, cart->rom_size, &gkcfg, &kr, summary ? summary : text) ? 0 : 1;
            if (watch) dp_fbwatch_stop();
            if (gb_wdump && dp_fb_dump_ppm(gb_wdump)) fprintf(stderr, "deepeel: no frame to dump\n");
            kr.seed_refused_cap = gseed_refused;
            free(gseed_pc); free(gseed_bk); free(gseed_regs);
            if (!rc) { dp_core_report(stdout, "gb", &kr); core_outputs(argc, argv, "gb", path, km, &kr); }
            dp_core_result_free(&kr);
            free(gmasks); dp_tas_free(&gt);
            km->close(km);
        } else fprintf(stderr, "deepeel: --core: cannot wrap the machine\n");
        dp_results_free(&res);
        dp_cart_free(cart);
        return rc;
    }
}


// re-render the squares image from a saved .map text — no exploration: the
// map is trusted as written (explore --map or mapx produced it).  --meta
// embeds a file verbatim as deepeel_meta, otherwise a compact identity is
// synthesized (version, rom, source)
// covmap ROM in.cov out.png [--title T]: render a .cov (e.g. a reference from a disassembly) with the kernel's own map writer
static int cmd_covmap(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: deepeel covmap ROM in.cov out.png [--title T]\n"); return 2; }
    const char *title = argv_opt(argc, argv, "--title");
    FILE *rf = fopen(argv[2], "rb");
    if (!rf) { fprintf(stderr, "deepeel: cannot read %s\n", argv[2]); return 1; }
    fseek(rf, 0, SEEK_END); long rs = ftell(rf); fclose(rf);
    DpCoreResult r; memset(&r, 0, sizeof r);
    r.rom_size = (size_t)rs;
    r.flags = calloc((size_t)rs, 1); r.hits = calloc((size_t)rs, sizeof *r.hits);
    if (!r.flags || !r.hits) return 1;
    FILE *cf = fopen(argv[3], "r");
    if (!cf) { fprintf(stderr, "deepeel: cannot read %s\n", argv[3]); return 1; }
    char line[256]; unsigned long lines = 0;
    while (fgets(line, sizeof line, cf)) {
        unsigned bank, off, fl, hits = 1;
        if (line[0] == '#' || sscanf(line, "%x %x %x %u", &bank, &off, &fl, &hits) < 3) continue;
        size_t i = ((size_t)bank << 14) + (off & 0x3FFFu);
        if (i >= (size_t)rs) continue;
        if (fl & 1) r.flags[i] |= DP_CORE_NATURAL;
        else if (fl & 4) r.flags[i] |= DP_CORE_STATIC;
        if (fl & 8) r.flags[i] |= DP_CORE_DATA;
        r.hits[i] = hits; lines++;
    }
    fclose(cf);
    if (title) snprintf(r.rom_title, sizeof r.rom_title, "%s", title);
    int rc = dp_core_write_map(argv[4], "reference", argv[2], &r) < 0;
    fprintf(stderr, "covmap: %lu cov lines -> %s\n", lines, argv[4]);
    free(r.flags); free(r.hits);
    return rc;
}

static int cmd_maprender(int argc, char **argv) {
    const char *meta_src = NULL, *rom = NULL, *inmap = NULL, *out = NULL;
    const char *sysname = "gb", *title_arg = NULL;
    int z80_map = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--meta") && i + 1 < argc) meta_src = argv[++i];
        else if (!strcmp(argv[i], "--sys") && i + 1 < argc) sysname = argv[++i];
        else if (!strcmp(argv[i], "--title") && i + 1 < argc) title_arg = argv[++i];
        else if (!strcmp(argv[i], "--z80")) z80_map = 1; // physical-offset map (z80 platforms)
        else if (!rom) rom = argv[i];
        else if (!inmap) inmap = argv[i];
        else if (!out) out = argv[i];
        else return usage(), 2;
    }
    if (!rom || !inmap || !out) {
        fprintf(stderr, "usage: deepeel maprender rom in.map out.map.png [--meta f] [--sys gb] "
                        "[--title t] [--z80]\n");
        return 2;
    }
    FILE *f = fopen(inmap, "rb");
    if (!f) { perror(inmap); return 1; }
    fseek(f, 0, SEEK_END);
    long ln = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)ln + 1);
    if (!text || fread(text, 1, (size_t)ln, f) != (size_t)ln) { fclose(f); free(text); perror(inmap); return 1; }
    text[ln] = 0;
    fclose(f);
    size_t cv_len = 0;
    uint8_t *cv_in = (ln > 8 && !memcmp(text, "\x89PNG", 4)) ? (uint8_t *)dp_png_text(inmap, "dpCv", &cv_len) : NULL;
    int saved_png = cv_in != NULL;
    if (ln > 8 && !memcmp(text, "\x89PNG", 4) && !cv_in) {
        fprintf(stderr, "deepeel: %s: PNG without a dpCv class vector\n", inmap);
        free(text);
        return 1;
    }
    // any platform's digit map ("gb map v1", "md map v1", "nes map v1", ...):
    // one class digit per ROM byte, rewritten as whole-ROM runs "0 start end
    // class" for the z80 splitter below to window
    if (!cv_in) {
        size_t hl = 0;
        while (hl < (size_t)ln && text[hl] != '\n') hl++;
        if (hl < 9 || hl > 12 || strncmp(text + hl - 7, " map v1", 7) || hl + 1 >= (size_t)ln) goto not_a_digit_map;
        char *d = text + hl + 1;
        char *dend = memchr(d, '\n', (size_t)(text + ln - d));
        if (!dend) dend = text + ln;
        DpBuf runs;
        dp_buf_init(&runs);
        for (char *q = d; q < dend;) {
            char *r2 = q;
            while (r2 < dend && *r2 == *q) r2++;
            int k = *q - '0';
            if (k < 0 || k >= DP_MAP_COUNT) k = DP_MAP_UNKNOWN;   // a future class digit never garbles the runs
            dp_buf_fmt(&runs, "0 %x %x %s\n", (unsigned)(q - d), (unsigned)(r2 - d) - 1, dp_map_class_name(k));
            q = r2;
        }
        free(text);
        text = (char *)runs.p;
        ln = (long)runs.len;
        z80_map = 1;
    }
    not_a_digit_map:;
    if (z80_map && !cv_in) {
        // z80 maps list physical 16 KiB banks and whole-ROM offsets; rewrite
        // each run into the windowed "bank start end class" form the renderer
        // expects (bank 0 from 0, the others from 0x4000), splitting at the
        // 16 KiB boundaries
        DpBuf cv;
        dp_buf_init(&cv);
        char *p = text, *end = text + ln;
        while (p < end) {
            char *nl = memchr(p, '\n', (size_t)(end - p));
            if (!nl) nl = end;
            unsigned b, a, e;
            char cls[32];
            if (sscanf(p, "%x %x %x %31s", &b, &a, &e, cls) == 4) {
                uint32_t lo = (uint32_t)b * 0x4000 + a, hi = (uint32_t)b * 0x4000 + e;
                for (uint32_t s = lo; s <= hi;) {
                    uint32_t bk = s / 0x4000, cut = (s | 0x3FFF) < hi ? (bk + 1) * 0x4000 - 1 : hi;
                    dp_buf_fmt(&cv, "%u %04x %04x %s\n", bk, s % 0x4000 + (bk ? 0x4000u : 0u),
                               cut % 0x4000 + (bk ? 0x4000u : 0u), cls);
                    s = cut + 1;
                }
            } else if (*p != '#') {
                dp_buf_fmt(&cv, "%.*s\n", (int)(nl - p), p);
            }
            p = nl < end ? nl + 1 : end;
        }
        free(text);
        text = (char *)cv.p;
        ln = (long)cv.len;
    }
    unsigned rom_size = 0;
    int rom_banks = 0;
    DpCart *cart = NULL;
    char title[49];
    int tl = 0;
    if (!strcmp(sysname, "gb")) {
        char err[256];
        cart = dp_cart_load(rom, err, sizeof err);
        if (!cart) { fprintf(stderr, "deepeel: %s\n", err); free(text); return 1; }
        rom_size = (unsigned)cart->rom_size;
        rom_banks = cart->rom_banks;
    } else if (!strcmp(sysname, "nes")) {
        size_t file_size = 0; char err[256];
        uint8_t *data = nes_read_file(rom, &file_size);
        DpNesMach *machine = data ? dp_nesmach_open(data, file_size, -1, err, sizeof err) : NULL;
        if (!machine) { fprintf(stderr, "deepeel: cannot read NES PRG from %s\n", rom); free(data); free(text); free(cv_in); return 1; }
        rom_size = (unsigned)dp_nesmach_prg_size(machine);
        dp_nesmach_close(machine); free(data);
        rom_banks = (int)((rom_size + 0x3FFF) / 0x4000);
    } else { // raw cartridges: size from the file, banks of 16 KiB
        FILE *rf = fopen(rom, "rb");
        if (!rf) { perror(rom); free(text); return 1; }
        fseek(rf, 0, SEEK_END);
        rom_size = (unsigned)ftell(rf);
        fclose(rf);
        if (!strcmp(sysname, "pce") && rom_size > 512 && rom_size % 0x2000 == 512)
            rom_size -= 512;
        rom_banks = (int)((rom_size + 0x3FFF) / 0x4000);
    }
    if (cv_in) { // a map PNG as input: its dpCv vector, expanded for the renderer
        DpBuf t2;
        dp_buf_init(&t2);
        if (!dp_map_cv_to_text(cv_in, cv_len, rom_banks, &t2)) {
            fprintf(stderr, "deepeel: %s: dpCv does not match the ROM (%d banks)\n", inmap, rom_banks);
            dp_buf_free(&t2);
            free(cv_in);
            free(text);
            dp_cart_free(cart);
            return 1;
        }
        free(cv_in);
        free(text);
        text = (char *)t2.p;
        ln = (long)t2.len;
    }
    if (title_arg) {
        snprintf(title, sizeof title, "%.48s", title_arg);
        tl = (int)strlen(title);
    } else
    for (const char *ti = cart ? cart->title : ""; *ti && tl < 16; ti++)
        if (*ti == '?') break;
        else if ((unsigned char)*ti >= 0x20 && (unsigned char)*ti < 0x7f) title[tl++] = *ti;
    if (!tl) {
        const char *base = strrchr(inmap, '/');
        base = base ? base + 1 : inmap;
        for (; *base && tl < 16; base++)
            if ((unsigned char)*base >= 0x20 && (unsigned char)*base < 0x7f) title[tl++] = *base;
    }
    title[tl] = 0;
    char meta_syn[512], *meta = NULL;
    if (meta_src) { // embed the given file verbatim (a summary.json, ...)
        FILE *mf = fopen(meta_src, "rb");
        if (!mf) { perror(meta_src); free(text); dp_cart_free(cart); return 1; }
        fseek(mf, 0, SEEK_END);
        long mn = ftell(mf);
        fseek(mf, 0, SEEK_SET);
        meta = malloc((size_t)mn + 1);
        if (!meta || fread(meta, 1, (size_t)mn, mf) != (size_t)mn) mn = 0;
        if (meta) meta[mn] = 0;
        fclose(mf);
        if (!meta) { free(text); dp_cart_free(cart); return 1; }
    } else {
        snprintf(meta_syn, sizeof meta_syn,
                 "{\"deepeel\":\"%s\",\"mode\":\"maprender\",\"source\":\"%s\","
                 "\"rom\":{\"title\":\"%s\",\"banks\":%d,\"size\":%u}}",
                 DEEPEEL_VERSION, inmap, title, rom_banks, rom_size);
        meta = meta_syn;
    }
    int ok = dp_map_png_from_saved(text, (size_t)ln, rom_banks,
                                     title, meta, out, sysname,
                                     strrchr(rom, '/') ? strrchr(rom, '/') + 1 : rom,
                                     rom_size, saved_png ? inmap : NULL);
    if (!ok) { fprintf(stderr, "deepeel: %s: render failed\n", inmap); }
    if (meta != meta_syn) free(meta);
    free(text);
    dp_cart_free(cart);
    return ok ? 0 : 1;
}

// extracts one embedded chunk of a map PNG: deepeel_map (default), deepeel_meta,
// deepeel_heat (played usage per zone), deepeel_cov (played .cov),
// deepeel_rom (played ROM reads per 256-byte page)
static int cmd_mapx(int argc, char **argv) {
    const char *chunk = "deepeel_map";
    if (argc >= 6 && !strcmp(argv[4], "--chunk")) chunk = argv[5];
    if (argc < 4) {
        fprintf(stderr, "usage: deepeel mapx in.map.png out [--chunk deepeel_map|deepeel_meta|"
                        "deepeel_heat|deepeel_cov|deepeel_rom|dpCv|dpCh|dpFr|dpTb|dpIx|dpMt|dpFi]\n");
        return 2;
    }
    size_t n = 0;
    char *t = dp_png_text(argv[2], chunk, &n);
    if (!t) { fprintf(stderr, "no embedded %s in %s\n", chunk, argv[2]); return 1; }
    FILE *f = fopen(argv[3], "wb");
    if (!f) { free(t); perror(argv[3]); return 1; }
    fwrite(t, 1, n, f);
    fclose(f);
    free(t);
    return 0;
}

static int cmd_map(int argc, char **argv) {
    const char *json = NULL, *text = NULL, *path = NULL;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--json") && i + 1 < argc) json = argv[++i];
        else if (!strcmp(argv[i], "--text") && i + 1 < argc) text = argv[++i];
        else if (!path) path = argv[i];
        else return usage(), 2;
    }
    if (!path) return usage(), 2;
    char err[256];
    DpCart *cart = dp_cart_load(path, err, sizeof err);
    if (!cart) {
        fprintf(stderr, "deepeel: %s\n", err);
        return 1;
    }
    DpResults res;
    dp_results_init(&res, cart, dp_platform_gb());
    dp_static_scan(&res);
    printf("deepeel map — %s (%s, %d banks)\n", cart->title, dp_mbc_name(cart->mbc), cart->rom_banks);
    for (int b = 0; b < res.banks; b++) {
        int ptr = 0, pad = 0;
        for (int i = 0; i < 0x4000; i++) {
            uint8_t f = res.static_flags[(size_t)b * 0x4000 + i];
            ptr += (f & DP_SF_POINTER) != 0;
            pad += (f & DP_SF_PAD) != 0;
        }
        printf("  bank %3d: %5d pointer-table bytes, %5d padding\n", b, ptr, pad);
    }
    DpConfig cfg;
    dp_config_defaults(&cfg);
    if (json) {
        DpBuf out;
        dp_buf_init(&out);
        dp_report_json(&res, &cfg, &out);
        write_file(json, &out);
        dp_buf_free(&out);
    }
    if (text) {
        DpBuf out;
        dp_buf_init(&out);
        dp_report_text(&res, &cfg, &out);
        write_file(text, &out);
        dp_buf_free(&out);
    }
    dp_results_free(&res);
    dp_cart_free(cart);
    return 0;
}

// NES branch: a self-contained 6502 explorer; options mirror the z80 names.
static uint8_t *nes_read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 16) { fclose(f); return NULL; }
    uint8_t *data = malloc((size_t)n);
    if (!data) { fclose(f); return NULL; }
    if (fread(data, 1, (size_t)n, f) != (size_t)n) {
        free(data);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *size = (size_t)n;
    return data;
}

static int cmd_nes(int argc, char **argv) {
    if (argc < 4 || strcmp(argv[2], "explore")) {
        fprintf(stderr, "deepeel nes explore ROM [--tas FILE]... [--play FRAMES] [--sessions N] [--seed N] [--mapper auto|nrom|uxrom] "
                        "[--max-total N] [--max-steps N] [--max-paths N] [--queue N] [--queue-max N] [--summary FILE] [--heat FILE] "
                        "[--loop-cap N] [--fork-cap N] [--no-irq-fork] [--entry bank:addr]... [--seed-banks] [--music-index [FILE]] [--text FILE] [--map FILE] [--evidence FILE] [--cov FILE] [--romdata FILE] [--rtcode FILE]\n");
        return 2;
    }
    const char *path = NULL, *mapper_name = "auto", *nes_heat = NULL, *midx_file = NULL;
    DpNesOptions opt = dp_nes_options();   // defer_tiers 0: cuts stay final; --defer-tiers N opts in (sega's CLI defaults to 3, NES measured neutral on DuckTales)
    opt.demo_frames = DP_DEFAULT_ATTRACT_FRAMES;
    DpCliCommon cc = { .jobs = 1 };
    int core_flag = 1;   // the kernel is the only NES engine
    int use_core = core_flag; DpCoreConfig kcfg; dp_core_config_default(&kcfg);
    kcfg.no_sessions = 0;   // A26: held-pad sessions spend their own budget (held_steps), so they no longer starve the natural path   // measured on SMB at 2 M steps: sessions halve the natural path's budget (4708 -> 2063 bytes); --pad-sessions N enables them
    kcfg.visits_per_pc = 50000;   // a frame wait is thousands of iterations (SMB: natural 15 -> 4708 bytes, old engine 4716)
    for (int i = 3; i < argc; i++) {
        const char *a = argv[i];
        if (0) {}
        else if (!strcmp(a, "--core")) {}   // accepted: the kernel is the only engine
        else if (core_flag && dp_core_parse_option(&kcfg, argc, argv, i)) { i += dp_core_parse_option(&kcfg, argc, argv, i) - 1; }   // only with --core: the old engine owns --attract-frames etc.
        DP_CLI_COMMON(opt, cc)
        DP_CLI_PLAYED(opt)
        else if (!strcmp(a, "--heat") && i + 1 < argc) nes_heat = argv[++i];   // --summary/--cov/--romdata come from DP_CLI_COMMON
        else if (!strcmp(a, "--tas") && i + 1 < argc) {
            if (opt.tas_count < 8) snprintf(opt.tas_paths[opt.tas_count++], 512, "%s", argv[++i]);
            else { fprintf(stderr, "deepeel: at most 8 TAS movies\n"); return 2; }
        }
        else if (!strcmp(a, "--mapper") && i + 1 < argc) mapper_name = argv[++i];
        else if (!strcmp(a, "--queue") && i + 1 < argc) opt.queue_cap = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--queue-max") && i + 1 < argc) opt.queue_max = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--spool") && i + 1 < argc) opt.lot_path = argv[++i];
        else if (!strcmp(a, "--seed-banks")) opt.seed_banks = 1;
        else if (!strcmp(a, "--music-index")) { if (i + 1 < argc && argv[i + 1][0] != '-') midx_file = argv[++i]; else midx_file = ""; }
        else if (!strcmp(a, "--seed-vectors")) opt.seed_vectors = 1;
        else if (!strcmp(a, "--no-p1-fork")) opt.no_pad_probe = 1;
        else if (!strcmp(a, "--no-event-probes")) opt.event_probes = 0;
        else if (!strcmp(a, "--entry") && i + 1 < argc && opt.entry_count < 32) {
            uint16_t eb, ea;
            if (!parse_entry(argv[++i], &eb, &ea) || eb > 255) { fprintf(stderr, "deepeel: bad --entry '%s' (bank:addr)\n", argv[i]); return 2; }
            opt.entry_bank[opt.entry_count] = eb; opt.entry_addr[opt.entry_count++] = ea;
        }
        else if (skip_mapwin(argc, argv, &i)) {}
        else if (!path) path = a;
        else { fprintf(stderr, "deepeel: unknown option %s\n", a); return 2; }
    }
    const char *rtcode_path = cc.rtcode; int nes_jobs = cc.jobs, nes_watch = cc.watch; const char *nes_dump = cc.dump;
    const char *text = cc.text, *map = cc.map, *evidence = cc.evidence;
    dp_cli_arm_stop(cc.time_limit);
    int mapper = -1; /* auto: the iNES header's mapper */
    if (!strcmp(mapper_name, "nrom")) mapper = 0;
    else if (!strcmp(mapper_name, "uxrom")) mapper = 2;
    else if (strcmp(mapper_name, "auto")) {
        fprintf(stderr, "deepeel: unknown mapper %s (the m0boy NES runtime boards NROM and UxROM)\n", mapper_name);
        return 2;
    }
    size_t size;
    uint8_t *data = nes_read_file(path, &size);
    if (!data) { fprintf(stderr, "deepeel: cannot read %s\n", path); return 1; }
    DpMusicSeed *mseeds = NULL; size_t mn = 0; DpMusicKernelSeeds mks = {0};
    {   // music-rip index: the shared glue reports the match for this dump and
        // runtime-verifies the local rips; the entry points seed both engines
        // (kernel: seeds + banks + regs; legacy: confirmed entries with the
        // rip's calling convention) — never silent
        static const char *const plats[] = {"NES"};
        const char *const rip_dirs[] = { "output/gbs", "output/joshw" };
        const char *rb = strrchr(path, '/'); rb = rb ? rb + 1 : path;
        const uint8_t *img = data; size_t img_size = size;   // the verification reads the image
        if (size > 16 && !memcmp(data, "NES\x1a", 4)) {       // iNES: strip header (+ trainer)
            img_size = data[4] * 0x4000u;
            img = data + 16 + ((data[6] & 0x04) ? 512 : 0);
        }
        DpMusicSeedCtx mctx = { rip_dirs, 2, img, img_size, rb };
        DpMusicSeedStats mst;
        int mrc = dp_music_seeds_cli(midx_file, plats, 1, data, size, img_size, NULL, &mseeds, &mn, &mst, NULL, &mctx);
        if ((mrc == DP_MUSIC_SEEDS_LOAD_ERR && midx_file) || mrc == DP_MUSIC_SEEDS_ALLOC) { free(data); return 1; }
        if (mn)
            fprintf(stderr, "deepeel: nes: %zu music-rip entry point(s) matched — the explorer seeds them (init carries the song in A on the rip's stack)\n", mn);
    }
    opt.music_seeds = mseeds;
    opt.music_seed_count = (unsigned)mn;
    if (use_core) {
        char err[128] = "";
        DpMachine *km = dp_machine_nes(data, size, mapper, err, sizeof err);
        if (!km) { fprintf(stderr, "deepeel: --core: %s\n", err); free(data); return 1; }
        if (mn) {   // each seed's pc is the window this dump already shows (both
            // 8 KiB halves), else re-banked to the $8000 window through bank_view
            if (dp_music_seeds_kernel(&mks, mseeds, mn, 0x8000, km)) { km->close(km); free(mseeds); free(data); return 1; }
            if (mks.n) { kcfg.seeds = mks.pcs; kcfg.n_seeds = mks.n; kcfg.seed_banks = mks.banks; kcfg.seed_regs = mks.regs; }
            if (mks.skipped) fprintf(stderr, "deepeel: nes: %zu music-rip seed(s) outside every PRG window of this dump (another banking)\n", mks.skipped);
        }
        kcfg.jobs = (unsigned)nes_jobs;
        uint32_t epc[32]; uint16_t ebk[32];
        for (unsigned e = 0; e < opt.entry_count; e++) { epc[e] = opt.entry_addr[e]; ebk[e] = opt.entry_bank[e]; }
        DpSeedSet kseeds;
        if (seedset_build(&kcfg, &mks, epc, ebk, opt.entry_count, (opt.seed_banks && km->bank_view) ? 64 : 0, 0x8000, &kseeds)) { km->close(km); free(mseeds); free(data); return 1; }
        if (opt.max_total) kcfg.max_total = opt.max_total;
        if (opt.max_steps) kcfg.max_path_steps = opt.max_steps;
        if (opt.fork_cap) kcfg.fork_site_cap = opt.fork_cap;
        if (opt.queue_max) { kcfg.queue_max = opt.queue_max; kcfg.queue_auto = 0; }
        kcfg.hooks = dp_machine_nes_hooks();
        kcfg.snap_cov = argv_cov(argc, argv);
        DpMovie kmov; memset(&kmov, 0, sizeof kmov);
        if (opt.tas_count > 0) {   // first movie replays in the kernel (m->frame counts the frames)
            char terr[160] = "";
            if (dp_movie_load("nes", opt.tas_paths[0], &kmov, terr, sizeof terr)) { kcfg.tas_masks32 = kmov.masks; kcfg.tas_frames = kmov.frames; kcfg.dsy_rom = path; kcfg.dsy_movie = opt.tas_paths[0]; }
            else fprintf(stderr, "deepeel: --tas: %s\n", terr);
        }
        DpCoreResult kr;
        size_t prg = dp_machine_nes_prg_size(km);
        kcfg.rom_image = dp_machine_nes_prg(km); kcfg.rom_image_size = prg;   // B8/C3: the PRG image for the speculative gaps
        kcfg.watch_every = opt.watch_every;   // --watch: the kernel publishes the replayed movie's screen (DpMachine.render)
        if (nes_watch) dp_fbwatch_start("deepeel nes watch");
        int kok = dp_core_explore_cli(km, prg, &kcfg, &kr, argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text"));
        if (nes_watch) dp_fbwatch_stop();
        if (nes_dump && dp_fb_dump_ppm(nes_dump)) fprintf(stderr, "deepeel: no frame to dump\n");
        if (kok) { dp_core_report(stdout, "nes", &kr); core_outputs(argc, argv, "nes", path, km, &kr); }
        dp_core_result_free(&kr);
        dp_movie_free(&kmov);
        km->close(km); seedset_free(&kseeds);
        dp_music_seeds_kernel_free(&mks); free(mseeds);
        free(data);
        return kok ? 0 : 1;
    }
    (void)nes_heat; (void)nes_jobs; (void)text; (void)map; (void)evidence; (void)rtcode_path;
    free(data);
    fprintf(stderr, "deepeel: nes: the kernel is the only engine (the historical explorer is retired)\n");
    return 2;
}

// PC Engine branch: the HuC6280 forking explorer over m0boy's machine.
static int cmd_pce(int argc, char **argv) {
    if (argc < 4 || strcmp(argv[2], "explore")) {
        fprintf(stderr, "deepeel pce explore ROM [--tas FILE]... [--play-frames N] [--play-sessions N] [--sessions N] "
                        "[--max-total N] [--max-steps N] [--queue-max N] [--fork-cap N] [--fork-site-cap N] [--pad-full] "
                        "[--multitap] [--jobs 2] [--entry ADDR]... [--seed-banks] [--music-index [FILE]] "
                        "[--text FILE] [--map FILE] [--png FILE] [--summary FILE] [--cov FILE] [--evidence FILE] "
                        "[--watch] [--unbounded] [--time-limit N] [--cd-hle-trace] [--cd-hle-coverage] [--arcade-card] [kernel options --*]\n");
        return 2;
    }
    const char *path = NULL, *png = NULL, *midx_file = NULL;
    DpPceOptions opt = dp_pce_options();
    DpCliCommon cc = { .jobs = 1 };
    int core_flag = 1;   // the kernel is the only PCE engine
    int cd_trace = 0, cd_coverage = 0, cd_arcade = 0;
    int multitap = 0, use_core = core_flag; DpCoreConfig kcfg; dp_core_config_default(&kcfg);
    kcfg.visits_per_pc = 50000;   // Raiden at 2 M steps: natural 116 bytes at 64 visits, 2220 at 50000 (frame waits are long loops)
    for (int i = 3; i < argc; i++) {
        const char *a = argv[i];
        if (0) {}
        else if (!strcmp(a, "--core")) {}   // accepted: the kernel is the only engine
        else if (core_flag && dp_core_parse_option(&kcfg, argc, argv, i)) { i += dp_core_parse_option(&kcfg, argc, argv, i) - 1; }   // only with --core: the old engine owns --attract-frames etc.
        // P14/M4: the historical engine's options answer instead of silently doing nothing
        else if (!strcmp(a, "--novelty") || !strcmp(a, "--novelty-frames") || !strcmp(a, "--novelty-archive") || !strcmp(a, "--novelty-cells")
              || !strcmp(a, "--pad-fork-cap") || !strcmp(a, "--irq-fork-cap") || !strcmp(a, "--no-static") || !strcmp(a, "--no-infer")
              || !strcmp(a, "--seed-vectors") || !strcmp(a, "--ctx-cap") || !strcmp(a, "--ctx-live") || !strcmp(a, "--loop-cap")
              || !strcmp(a, "--bank-dispatch") || !strcmp(a, "--demo") || !strcmp(a, "--lot") || !strcmp(a, "--spool")
              || !strcmp(a, "--tree") || !strcmp(a, "--export-state") || !strcmp(a, "--second-pass") || !strcmp(a, "--seed")
              || !strcmp(a, "--no-irq-fork")) {
            fprintf(stderr, "deepeel: pce: %s: option retirée avec le moteur historique\n", a);
            return 2;
        }
        // legacy aliases of the kernel's session options
        else if (!strcmp(a, "--play") && i + 1 < argc) kcfg.play_frames = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--sessions") && i + 1 < argc) kcfg.play_sessions = (uint32_t)strtoul(argv[++i], NULL, 0);
        DP_CLI_COMMON(opt, cc)
        DP_CLI_PLAYED(opt)
        else if (!strcmp(a, "--queue-max") && i + 1 < argc) opt.queue_max = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--seed-banks")) opt.seed_banks = 1;
        else if (!strcmp(a, "--music-index")) { if (i + 1 < argc && argv[i + 1][0] != '-') midx_file = argv[++i]; else midx_file = ""; }
        else if (!strcmp(a, "--entry") && i + 1 < argc) {
            if (opt.entry_count >= 16) { fprintf(stderr, "deepeel: at most 16 --entry\n"); return 2; }
            opt.entries[opt.entry_count++] = (uint16_t)strtoul(argv[++i], NULL, 0);
        }
        else if (!strcmp(a, "--png") && i + 1 < argc) png = argv[++i];   // --summary/--cov/--romdata come from DP_CLI_COMMON
        else if (!strcmp(a, "--tas") && i + 1 < argc) {
            if (opt.tas_count < 8) snprintf(opt.tas_paths[opt.tas_count++], 512, "%s", argv[++i]);
            else { fprintf(stderr, "deepeel: at most 8 TAS movies\n"); return 2; }
        }
        else if (!strcmp(a, "--arcade-card")) cd_arcade = 1;
        else if (!strcmp(a, "--cd-hle-trace")) cd_trace = 1;
        else if (!strcmp(a, "--cd-hle-coverage")) cd_coverage = 1;
        else if (!strcmp(a, "--multitap")) multitap = 1;
        else if (skip_mapwin(argc, argv, &i)) {}
        else if (!path) path = a;
        else { fprintf(stderr, "deepeel: unknown option %s\n", a); return 2; }
    }
    const char *rtcode_path = cc.rtcode; int pce_jobs = cc.jobs, pce_watch = cc.watch; const char *pce_dump = cc.dump;
    const char *text = cc.text, *map = cc.map, *pce_ev = cc.evidence;
    dp_cli_arm_stop(cc.time_limit);
    if (opt.fork_cap > 255) opt.fork_cap = 255; // per-site counters are bytes
    if (multitap && pce_jobs > 1) { // the scan state is process-global: one instance only
        fprintf(stderr, "deepeel: --multitap keeps its scan state process-wide; running on one instance\n");
        pce_jobs = 1;
    }
    dp_pce_multitap(multitap);
    size_t size;
    uint8_t *data = nes_read_file(path, &size);
    if (!data) { fprintf(stderr, "deepeel: cannot read %s\n", path); return 1; }
    const int cd = dp_pce_is_cd(data, size);
    if ((cd_trace || cd_coverage || cd_arcade) && !cd) {
        fprintf(stderr, "deepeel: CD options require a PCE CD image\n");
        free(data);
        return 2;
    }
    dp_pce_cd_hle_config(cd_trace, cd_coverage);
    DpMusicSeed *mseeds = NULL; size_t mn = 0; DpMusicKernelSeeds mks = {0};
    if (!cd) {   // music-rip index: the shared glue reports the match for this dump and
        // runtime-verifies the local rips; the entry points seed both engines
        // (kernel: seeds + banks + regs; legacy: confirmed entries with the
        // rip's calling convention) — never silent
        static const char *const plats[] = {"PCE"};
        const char *const rip_dirs[] = { "output/gbs", "output/joshw" };
        const char *rb = strrchr(path, '/'); rb = rb ? rb + 1 : path;
        const uint8_t *img = data; size_t img_size = size;   // the verification reads the image
        if ((size & 0x1FFF) == 512) { img = data + 512; img_size = size - 512; }   // copier header
        DpMusicSeedCtx mctx = { rip_dirs, 2, img, img_size, rb };
        DpMusicSeedStats mst;
        int mrc = dp_music_seeds_cli(midx_file, plats, 1, data, size, img_size, NULL, &mseeds, &mn, &mst, NULL, &mctx);
        if ((mrc == DP_MUSIC_SEEDS_LOAD_ERR && midx_file) || mrc == DP_MUSIC_SEEDS_ALLOC) { free(data); return 1; }
        if (mn)
            fprintf(stderr, "deepeel: pce: %zu music-rip entry point(s) matched — the explorer seeds them (init carries the song in A on the rip's stack)\n", mn);
    }
    opt.music_seeds = mseeds;
    opt.music_seed_count = (unsigned)mn;
    if (use_core) {
        if (!dp_pce_init(data, size)) { fprintf(stderr, "deepeel: --core: not a PCE image\n"); free(data); return 1; }
        if (cd_arcade && !dp_pce_cd_arcade_enable()) {
            fprintf(stderr, "deepeel: cannot allocate Arcade Card RAM\n");
            dp_pce_close();
            free(data);
            return 1;
        }
        DpMachine *km = dp_machine_pce();
        if (km) {
            dp_machine_pce_source(km, data, size);
            if (cd_arcade) {
                dp_machine_pce_arcade(km);
                km->name = cd_coverage ? "pce-arcade-coverage" : "pce-arcade";
            } else if (cd_coverage) km->name = "pce-cd-coverage";
        }
        size_t hdr = size % 0x2000 == 512 ? 512 : 0;   // B8: the whole HuCard, pages scanned at their journaled windows
        kcfg.rom_image = data + hdr; kcfg.rom_image_size = dp_pce_rom_size();
        kcfg.jobs = (unsigned)pce_jobs;
        if (cd) {
            kcfg.no_forced_ram_cut = 1; // The synthetic System Card lives outside the disc image.
            kcfg.no_infer = 1;
            kcfg.no_closure = 1; // CD provenance is a runtime overlay, not HuCard MPR mirroring.
        }
        uint32_t pepc[16]; for (int e = 0; e < opt.entry_count; e++) pepc[e] = opt.entries[e];
        if (!km) { free(data); return 1; }
        if (mn) {   // each seed's pc is the window this dump's MPR already shows, else re-banked (bank_view)
            if (dp_music_seeds_kernel(&mks, mseeds, mn, 0x4000, km)) { km->close(km); free(mseeds); free(data); return 1; }
            if (mks.skipped) fprintf(stderr, "deepeel: pce: %zu music-rip seed(s) outside every MPR window of this dump (another banking)\n", mks.skipped);
        }
        DpSeedSet kseeds;
        // P1: --seed-banks was parsed but never passed on; every 16 KiB block of the image is
        // seeded at the $4000-$7FFF window (the one dp_pce_bank16 programs, P16)
        unsigned pbanks = (opt.seed_banks && km->bank_view) ? (unsigned)((size - hdr) / 0x4000) : 0;
        if (seedset_build(&kcfg, &mks, pepc, NULL, (size_t)opt.entry_count, pbanks, 0x4000, &kseeds)) { free(data); return 1; }
        kcfg.hooks = dp_machine_pce_hooks();
        kcfg.snap_cov = argv_cov(argc, argv);
        if (opt.max_total) kcfg.max_total = opt.max_total;
        if (opt.max_steps) kcfg.max_path_steps = opt.max_steps;
        if (opt.fork_cap) kcfg.fork_site_cap = opt.fork_cap;
        if (opt.queue_max) { kcfg.queue_max = opt.queue_max; kcfg.queue_auto = 0; }
        DpMovie kmov; memset(&kmov, 0, sizeof kmov);
        if (opt.tas_count > 0) {
            char terr[160] = "";
            if (dp_movie_load("pce", opt.tas_paths[0], &kmov, terr, sizeof terr)) { kcfg.tas_masks32 = kmov.masks; kcfg.tas_frames = kmov.frames; kcfg.dsy_rom = path; kcfg.dsy_movie = opt.tas_paths[0]; }
            else fprintf(stderr, "deepeel: --tas: %s\n", terr);
        }
        DpCoreResult kr;
        kcfg.watch_every = opt.watch_every;
        if (pce_watch) dp_fbwatch_start("deepeel pce watch");
        int kok = dp_core_explore_cli(km, dp_pce_rom_size(), &kcfg, &kr, argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text"));
        dp_movie_free(&kmov);
        if (pce_watch) dp_fbwatch_stop();
        if (pce_dump && dp_fb_dump_ppm(pce_dump)) fprintf(stderr, "deepeel: no frame to dump\n");
        if (kok) { dp_core_report(stdout, "pce", &kr); core_outputs(argc, argv, "pce", path, km, &kr); }
        dp_core_result_free(&kr);
        km->close(km); seedset_free(&kseeds);
        dp_music_seeds_kernel_free(&mks); free(mseeds);
        free(data);
        return kok ? 0 : 1;
    }
    free(data);
    fprintf(stderr, "deepeel: pce: the kernel is the only engine (the historical explorer is retired)\n");
    return 2;
}

static int cmd_snes(int argc, char **argv) {
#ifndef DP_HAS_SNES
    (void)argc; (void)argv;
    fprintf(stderr, "deepeel: the m0boy SNES runtime was unavailable at build time\n");
    return 2;
#else
    if (argc < 4 || strcmp(argv[2], "explore")) return usage(), 2;
    const char *rom = argv[3], *tas = NULL;
    DpCoreConfig cfg;
    DpCliCommon cc = {0};
    dp_core_config_default(&cfg);
    cfg.no_tas_jitter = 1;
    cfg.visits_per_pc = 2000000;
    cfg.snap_cov = argv_cov(argc, argv);
    for (int i = 4; i < argc; i++) {
        const char *a = argv[i];
        int used = dp_core_parse_option(&cfg, argc, argv, i);
        if (used) { i += used - 1; continue; }
        if (!strcmp(a, "--tas") && i + 1 < argc) tas = argv[++i];
        else if (!strcmp(a, "--jobs") && i + 1 < argc) ++i; // one singleton per campaign worker
        else if (!strcmp(a, "--max-total") && i + 1 < argc) cfg.max_total = strtoull(argv[++i], NULL, 0);
        else if (i + 1 < argc && (!strcmp(a, "--text") || !strcmp(a, "--summary") ||
                                !strcmp(a, "--map") || !strcmp(a, "--cov"))) ++i;
        DP_CLI_WATCH(cfg, cc)
        else if (!skip_mapwin(argc, argv, &i)) {
            fprintf(stderr, "deepeel snes: unknown option %s\n", a);
            return 2;
        }
    }
    size_t size;
    uint8_t *image = nes_read_file(rom, &size);
    size_t header = image && size % 32768 == 512 ? 512 : 0;
    if (!image || size < header + 32768 || size > 16 * 1024 * 1024) {
        fprintf(stderr, "deepeel snes: invalid image %s\n", rom);
        free(image);
        return 2;
    }
    DpMovie movie = {0};
    char emu[80], error[256];
    if (tas) {
        if (!dp_movie_load("snes", tas, &movie, error, sizeof error)) {
            fprintf(stderr, "deepeel snes: %s\n", error);
            free(image);
            return 2;
        }
        dp_tasshot_emu(rom, movie.frames, tas, emu, sizeof emu);
        if (!*emu) {
            fprintf(stderr, "deepeel snes: TASVideos could not resolve %s (%u frames)\n", tas, movie.frames);
            dp_movie_free(&movie);
            free(image);
            return 2;
        }
        fprintf(stderr, "deepeel snes: replay %s (%u frames, source %s)\n", tas, movie.frames, emu);
        cfg.tas_masks32 = movie.masks;
        cfg.tas_frames = movie.frames;
        cfg.tas_emu = emu;
        cfg.dsy_rom = rom; cfg.dsy_movie = tas;
    }
    cfg.rom_image = image + header;
    cfg.rom_image_size = size - header;
    extern DpMachine *dp_machine_snes(const uint8_t *, uint32_t, const DpMovie *, unsigned, int, unsigned, uint32_t, int, int, int, int);
    const char *phase = getenv("DEEPEEL_DSY_SNES_BOUNDARY");
    unsigned boundary = !(tas || cfg.dsy_boot_frames) || !phase ? 0 :
                        !strcmp(phase, "lsnes-v085-compatibility") ? 241 :
                        !strcmp(phase, "snes9x-compatibility") ? 224 :
                        phase[0] >= '0' && phase[0] <= '9' ? (unsigned)atoi(phase) : 0;
    const char *compat = getenv("DEEPEEL_TAS_SNES_COMPAT");
    if (tas && (!compat || !*compat) && !strncmp(emu, "Snes9x", 6))
        compat = "snes9x";
    int lsnes_v085 = tas && compat && !strcmp(compat, "lsnes-v085");
    int bsnes_v087_poweron = tas && compat && !strcmp(compat, "bsnes-v087-randomized");
    int bsnes_replay_timing = lsnes_v085 || bsnes_v087_poweron;
    if (bsnes_v087_poweron && strcasecmp(emu, "BizHawk 2.5.2")) {
        fprintf(stderr, "deepeel snes: bsnes-v087-randomized requires a BizHawk 2.5.2 movie\n");
        dp_movie_free(&movie);
        free(image);
        return 2;
    }
    if (bsnes_v087_poweron) boundary = 225;
    else if (tas && !boundary && !strncmp(emu, "Snes9x", 6)) boundary = 224;
    // lsnes v085 and Snes9x fill WRAM with 0x55; randomized Libsnes
    // uses the runtime's power-on stream.
    int s9x_poweron = (tas || cfg.dsy_boot_frames) && compat && !strcmp(compat, "snes9x");
    int wram_fill = s9x_poweron || (tas && compat &&
                    (!strcmp(compat, "lsnes-v085") || !strcmp(compat, "lsnes-v085-wram")))
                  ? 0x55 : -1;
    const int session_screen = cfg.live_frame && (tas || cfg.random_runs || cfg.play_frames ||
                                                   (!cfg.no_start_attract && cfg.attract_frames));
    const int draw_steps = session_screen || cfg.watch_every || cfg.tas_summary || cfg.save_frames ||
                           (tas && (cfg.flight_dir || getenv("DEEPEEL_FLIGHT_DIR") || dp_fb_ref_configured()));
    DpMachine *machine = dp_machine_snes(cfg.rom_image, (uint32_t)cfg.rom_image_size,
                                        &movie, boundary, wram_fill,
                                        bsnes_replay_timing ? 186 : 0,
                                        bsnes_replay_timing ? 24607104u / 24u : 0,
                                        lsnes_v085 ? 0xff : -1,
                                        s9x_poweron, bsnes_v087_poweron, draw_steps);
    DpCoreResult result;
    const char *hint = argv_opt(argc, argv, "--summary");
    if (cc.watch) {
        dp_fbwatch_start("deepeel SNES watch (m0boy)");
        if (tas) {
            const char *base = strrchr(tas, '/');
            dp_fbwatch_caption(base ? base + 1 : tas);
        }
    }
    int ok = dp_core_explore_cli(machine, cfg.rom_image_size, &cfg, &result, hint);
    if (cc.watch) dp_fbwatch_stop();
    if (cc.dump && dp_fb_dump_ppm(cc.dump)) fprintf(stderr, "deepeel: no frame to dump\n");
    if (ok && result.flags) {
        dp_core_report(stdout, "snes", &result);
        core_outputs(argc, argv, "snes", rom, machine, &result);
    }
    machine->observe(machine, NULL, NULL);
    dp_core_result_free(&result);
    dp_movie_free(&movie);
    free(image);
    return ok ? 0 : 1;
#endif
}

static void md_regs_print(void);
static int cmd_regs(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[2], "md")) { md_regs_print(); return 0; }
    if(argc>=3 && !strcmp(argv[2],"msx")) { dp_msx_regs(stdout); return 0; }
    if (argc >= 3 && !strcmp(argv[2], "nes")) { dp_nes_regs(stdout); return 0; }
    if (argc >= 3 && !strcmp(argv[2], "pce")) { dp_pce_regs(stdout); return 0; }
    if (argc >= 3 && !strcmp(argv[2], "ngp")) {
        const DpPlatform *p = dp_ngp_platform();
        printf("%s register registry (%d entries, %d irqs):\n", p->name, p->io_reg_count, p->irq_count);
        for (int i = 0; i < p->io_reg_count; i++) {
            const DpIoReg *r = &p->io_regs[i];
            printf("  %06x-%06x  %-8s %-10s %s%s%s\n", r->lo, r->hi, r->name, r->category,
                   (r->rw & 1) ? "r" : "-", (r->rw & 2) ? "w" : "-", (r->rw & 3) ? " " : "-");
        }
        for (int i = 0; i < p->irq_count; i++)
            printf("  irq %s: vector $%06x, slot %d\n", p->irqs[i].name, p->irqs[i].vector, p->irqs[i].bit);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[2], "ws")) {
        const DpPlatform *p = dp_ws_platform();
        printf("%s register registry (%d entries, %d irqs):\n", p->name, p->io_reg_count, p->irq_count);
        for (int i = 0; i < p->io_reg_count; i++) {
            const DpIoReg *r = &p->io_regs[i];
            printf("  %04x-%04x  %-12s %-10s %s%s%s\n", r->lo, r->hi, r->name, r->category,
                   (r->rw & 1) ? "r" : "-", (r->rw & 2) ? "w" : "-", (r->rw & 3) ? " " : "-");
        }
        for (int i = 0; i < p->irq_count; i++)
            printf("  irq %s: vector slot %d\n", p->irqs[i].name, p->irqs[i].bit);
        return 0;
    }
    if (argc >= 3 && (!strcmp(argv[2], "gp32") || !strcmp(argv[2], "saturn") || !strcmp(argv[2], "neogeo"))) {
        const DpPlatform *p = !strcmp(argv[2], "saturn") ? dp_saturn_platform() :
                              !strcmp(argv[2], "neogeo") ? dp_neogeo_platform() : dp_machine_gp32_platform();
        printf("%s register registry (%d entries, %d irqs):\n", p->name, p->io_reg_count, p->irq_count);
        for (int i = 0; i < p->io_reg_count; i++) {
            const DpIoReg *r = &p->io_regs[i];
            printf("  %08x-%08x  %-10s %-10s %s%s\n", r->lo, r->hi, r->name, r->category, (r->rw & 1) ? "r" : "-", (r->rw & 2) ? "w" : "-");
        }
        for (int i = 0; i < p->irq_count; i++) printf("  irq %-6s source %d\n", p->irqs[i].name, p->irqs[i].bit);
        return 0;
    }
    const DpSegaSystem *sega = argc >= 3 ? dp_sega_system(argv[2]) : NULL;
    if (sega) { dp_sega_regs(stdout, sega); return 0; }
    if (argc < 3 || strcmp(argv[2], "gb")) {
        fprintf(stderr, "deepeel regs <platform> — platforms: gb, sg, sms, gg, msx, nes, pce, ngp, ws, gp32, saturn, neogeo\n");
        return 2;
    }
    const DpPlatform *p = dp_platform_gb();
    printf("%s register registry (%d entries, %d irqs):\n", p->name, p->io_reg_count, p->irq_count);
    for (int i = 0; i < p->io_reg_count; i++) {
        const DpIoReg *r = &p->io_regs[i];
        printf("  %04x-%04x  %-8s %-10s %s%s%s", r->lo, r->hi, r->name, r->category,
               (r->rw & 1) ? "r" : "-", (r->rw & 2) ? "w" : "-", (r->rw & 3) ? " " : "-");
        if (r->impl) {
            printf("  impl:");
            if (r->impl & DP_IMPL_BANK_LO) printf(" bank-lo");
            if (r->impl & DP_IMPL_BANK_HI) printf(" bank-hi");
            if (r->impl & DP_IMPL_RAM_BANK) printf(" ram-bank");
            if (r->impl & DP_IMPL_RAMG) printf(" ramg");
            if (r->impl & DP_IMPL_MODE) printf(" mode");
            if (r->impl & DP_IMPL_DMA_SRC) printf(" dma");
            if (r->impl & DP_IMPL_HDMA) printf(" hdma");
            if (r->impl & DP_IMPL_IRQ) printf(" irq");
            if (r->impl & DP_IMPL_EVENT) printf(" event");
            if (r->impl & DP_IMPL_WINDOW) printf(" window");
            if (r->impl & DP_IMPL_MODELLED) printf(" modelled");
        }
        printf("\n");
    }
    for (int i = 0; i < p->irq_count; i++)
        printf("  irq %s: vector $%04x, IE bit %d\n", p->irqs[i].name, p->irqs[i].vector, p->irqs[i].bit);
    return 0;
}

static int cmd_dis(int argc, char **argv) {
    if (argc < 4) return usage(), 2;
    char err[256];
    DpCart *cart = dp_cart_load(argv[2], err, sizeof err);
    if (!cart) {
        fprintf(stderr, "deepeel: %s\n", err);
        return 1;
    }
    uint16_t bank;
    uint16_t addr;
    if (!parse_entry(argv[3], &bank, &addr)) {
        fprintf(stderr, "deepeel: bad address '%s' (bank:addr)\n", argv[3]);
        dp_cart_free(cart);
        return 2;
    }
    if ((size_t)bank * 0x4000 >= cart->rom_size) {
        fprintf(stderr, "deepeel: bank %u outside ROM\n", (unsigned)bank);
        dp_cart_free(cart);
        return 2;
    }
    int n = argc > 4 ? atoi(argv[4]) : 16;
    // disassembly walks one bank linearly through a windowed view
    const uint8_t *view = cart->rom + (size_t)bank * 0x4000;
    uint32_t view_size = cart->rom_size > (uint32_t)bank * 0x4000 ? cart->rom_size - (uint32_t)bank * 0x4000 : 0;
    uint16_t a = addr & 0x3FFF;
    uint16_t win = addr < 0x4000 ? 0 : 0x4000;
    for (int i = 0; i < n; i++) {
        if (a >= view_size) break;
        char txt[64];
        int len = sm83_disasm(view, view_size, a, txt, sizeof txt);
        printf("%2d:%04x  %s\n", bank, a + win, txt);
        if (len <= 0) break;
        a = (uint16_t)(a + len);
    }
    dp_cart_free(cart);
    return 0;
}

// closure rounds: the static flow proposes the unvisited entries of known
// code, the machine disposes (a fresh total search from each), until a round
// seeds nothing — accepted or refused — or the round cap is reached.  A
// refused seed is retried the next round, once the search freed queue room.
// Each search gets a fresh wall.

static void md_regs_print(void) {
    printf("megadrive register registry (%d entries):\n", dp_md_reg_count);
    for (int i = 0; i < dp_md_reg_count; i++)
        printf("  %06x-%06x  %-12s %s\n", dp_md_regs[i].lo, dp_md_regs[i].hi, dp_md_regs[i].name,
               dp_md_regs[i].category);
}

// The exploration options every kernel-driven platform command accepts alike (watch window, caps, progress,
// jobs); returns 1 when argv[*i] was consumed (and advances *i past its value).
static int explore_common_option(DpCoreConfig *cfg, int argc, char **argv, int *i, int *watch, const char **dump) {
    const char *o = argv[*i];
    const int more = *i + 1 < argc;
    if (!strcmp(o, "--watch-dump") && more) {
        const char *path = argv[++*i];
        if (dump) *dump = path;
        setenv("DP_WATCH_SMOOTH", "0", 0);
        if (!cfg->watch_every) cfg->watch_every = 2;
    } else if (!strcmp(o, "--watch")) {   // the kernel's game-screen window (SDL2), 1..60 img/s (default 30)
        int fps = 30;
        if (more && argv[*i + 1][0] >= '0' && argv[*i + 1][0] <= '9') fps = atoi(argv[++*i]);
        if (fps < 1) fps = 1;
        if (fps > 60) fps = 60;
        if (watch) *watch = 1;
        cfg->watch_every = (unsigned)(60 / fps);
    } else if (!strcmp(o, "--max-total") && more) cfg->max_total = strtoull(argv[++*i], NULL, 0);
    else if (!strcmp(o, "--fork-cap") && more) cfg->fork_site_cap = (uint32_t)strtoul(argv[++*i], NULL, 0);
    else if (!strcmp(o, "--progress") && more) cfg->progress_secs = (unsigned)strtoul(argv[++*i], NULL, 0);
    else if (!strcmp(o, "--cov-every") && more) cfg->snap_secs = (unsigned)strtoul(argv[++*i], NULL, 0);
    else if (!strcmp(o, "--jobs") && more) {
        ++*i;
        if (!strcmp(argv[*i], "auto")) { cfg->jobs = (unsigned)auto_jobs(); cfg->adaptive = 1; }
        else cfg->jobs = (unsigned)strtoul(argv[*i], NULL, 0);
    } else return 0;
    return 1;
}

static int cmd_neogeo(int argc, char **argv)
{
    // deepeel neogeo profile REF.dsy FRAME OUT [--items FILE]: the MAME-reference
    // handoff frame becomes an m0boy boot profile (the former tools/neogeo_boot_profile.py)
    if (argc >= 6 && !strcmp(argv[2], "profile")) {
        const char *items = NULL;
        for (int i = 6; i < argc; ++i)
            if (!strcmp(argv[i], "--items") && i + 1 < argc) items = argv[++i];
            else { fprintf(stderr, "deepeel neogeo profile: unknown option %s\n", argv[i]); return 2; }
        char err[256];
        char items_buf[4096];
        if (!items) {   // the schema sits next to the capture
            const char *slash = strrchr(argv[3], '/');
            size_t prefix = slash ? (size_t)(slash + 1 - argv[3]) : 0;
            if (prefix + sizeof "mame-items.tsv" > sizeof items_buf) return 2;
            memcpy(items_buf, argv[3], prefix);
            memcpy(items_buf + prefix, "mame-items.tsv", sizeof "mame-items.tsv");
            items = items_buf;
        }
        const uint32_t frame = (uint32_t)strtoul(argv[4], NULL, 0);
        return dp_neogeo_ref_profile(argv[3], frame, items, argv[5], err, sizeof err) ? 0 : (fprintf(stderr, "deepeel neogeo profile: %s\n", err), 2);
    }
    if (argc < 4 || strcmp(argv[2], "explore")) return usage(), 2;
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.hooks = dp_neogeo_hooks();
    cfg.snap_cov = argv_cov(argc, argv);
    const char *cart = argv[3], *bios = NULL, *bios_entry = NULL, *bios_key = NULL, *tas = NULL, *dump = NULL;
    const char *boot_profile = NULL, *bios_hle = NULL;
    const char *rtc_arg = NULL;
    uint32_t rtc_epoch = 1262304000u;   /* 2010-01-01 UTC, real Unix seconds */
    int rtc_set = 0;
    int watch = 0, picture = 1, raw_events = 0, sound_cpu = 0;
    for (int i = 4; i < argc; ++i) {
        const char *arg = argv[i];
        if (explore_common_option(&cfg, argc, argv, &i, &watch, &dump) ||
            skip_mapwin(argc, argv, &i)) continue;
        int used = dp_core_parse_option(&cfg, argc, argv, i);
        if (used) { i += used - 1; continue; }
        if (!strcmp(arg, "--dsy-no-image")) picture = 0;
        else if (!strcmp(arg, "--dsy-events")) raw_events = 1;
        else if (!strcmp(arg, "--cpu") && i + 1 < argc) {
            const char *cpu = argv[++i];
            if (strcmp(cpu, "m68k") && strcmp(cpu, "z80")) {
                fprintf(stderr, "deepeel neogeo: --cpu expects m68k or z80\n");
                return 2;
            }
            sound_cpu = !strcmp(cpu, "z80");
        }
        else if (!strcmp(arg, "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(arg, "--bios-entry") && i + 1 < argc) bios_entry = argv[++i];
        else if (!strcmp(arg, "--bios-key") && i + 1 < argc) bios_key = argv[++i];
        else if (!strcmp(arg, "--boot-profile") && i + 1 < argc) boot_profile = argv[++i];
        else if (!strncmp(arg, "--bios-hle=", 11)) bios_hle = arg + 11;
        else if (!strcmp(arg, "--bios-hle") && i + 1 < argc) bios_hle = argv[++i];
        else if (!strcmp(arg, "--tas") && i + 1 < argc) tas = argv[++i];
        else if (!strcmp(arg, "--rtc") && i + 1 < argc) rtc_arg = argv[++i];
        else if (i + 1 < argc && (!strcmp(arg, "--cov") || !strcmp(arg, "--map") ||
                 !strcmp(arg, "--summary") || !strcmp(arg, "--text") || !strcmp(arg, "--rtcode"))) ++i;
        else { fprintf(stderr, "deepeel neogeo: unknown or incomplete option %s\n", arg); return 2; }
    }

    char movie_path[4096], movie_err[256];
    if (tas && dp_tasdb_movie(tas, movie_path, sizeof movie_path, NULL, movie_err, sizeof movie_err)) {
        fprintf(stderr, "deepeel neogeo: %s\n", movie_err);
        return 2;
    }
    if (tas && movie_path[0]) tas = movie_path;
    DpMovie movie = {0};
    DpMachine *m = NULL;
    uint8_t *image = NULL;
    int status = 2;
    char err[256], emu[128];
    if (tas) {
        /* the movie names the BIOS the MAME core booted (default "euro") */
        if (!dp_movie_load("neogeo", tas, &movie, err, sizeof err)) {
            fprintf(stderr, "deepeel neogeo: %s\n", err);
            return 2;
        }
    }
    /* The HLE BIOS is the default: a BIOS image is used only when --bios (or --boot-profile) asks for it.  The
     * variant follows --bios-key, then the BIOS the movie names, then "euro"; --bios-hle NAME overrides. */
    const char *key = bios_key ? bios_key : (movie.neogeo_bios[0] ? movie.neogeo_bios : NULL);
    if (!bios && !bios_hle && !boot_profile) bios_hle = key ? key : "euro";
    char default_bios[4096];
    if (!bios && boot_profile) {
        const char *slash = strrchr(cart, '/');
        size_t prefix = slash ? (size_t)(slash + 1 - cart) : 0;
        if (prefix + sizeof "neogeo.zip" > sizeof default_bios) return 2;
        memcpy(default_bios, cart, prefix);
        memcpy(default_bios + prefix, "neogeo.zip", sizeof "neogeo.zip");
        bios = default_bios;
    }
    NgRoms roms;
    if (!ng_cart_load(&roms, cart, bios, key, bios_entry, err, sizeof err)) {
        fprintf(stderr, "deepeel neogeo: %s\n", err);
        return 2;
    }
    if (tas) {
        dp_tasshot_emu(cart, movie.frames, tas, emu, sizeof emu);
        if (!*emu) {
            fprintf(stderr, "deepeel neogeo: TASVideos could not resolve %s (%u frames)\n", tas, movie.frames);
            goto done;
        }
        fprintf(stderr, "deepeel neogeo: replay %u frames, source %s\n", movie.frames, emu);
        /* Recorder quirks (MAME-derived 68000 multiply timing) come from the
         * compat profile; the runtime itself stays on the MC68000 timing. */
        int knobs = dp_emu_profile_apply("neogeo", emu, 0);
        if (knobs)
            fprintf(stderr, "deepeel neogeo: compat profile applied (%d settings)\n", knobs);
        cfg.tas_masks32 = movie.masks;
        cfg.tas_frames = movie.frames;
        cfg.tas_emu = emu;
        cfg.dsy_rom = cart;
        cfg.dsy_movie = tas;
    }
    /* RTC priority: explicit --rtc (incl. "system" for live play), then the
     * clock the TAS pins in its SyncSettings, then the 2010 reference. */
    if (rtc_arg) {
        if (!strcmp(rtc_arg, "system") || !strcmp(rtc_arg, "host")) {
            time_t now = time(NULL);
            if (now < 0) { fprintf(stderr, "deepeel neogeo: cannot read the host clock\n"); goto done; }
            rtc_epoch = (uint32_t)now;
            rtc_set = 1;
        } else if (dp_rtc_parse(rtc_arg, &rtc_epoch)) {
            rtc_set = 1;
        } else {
            fprintf(stderr, "deepeel neogeo: invalid --rtc value %s\n", rtc_arg);
            goto done;
        }
    } else if (tas && movie.neogeo_rtc_valid) {
        rtc_epoch = movie.neogeo_rtc;
        rtc_set = 1;
    }
    size_t size;
    image = dp_neogeo_image(&roms, &size);
    m = dp_machine_neogeo(&roms, sound_cpu);
    if (!image || !m) {
        fprintf(stderr, "deepeel neogeo: cannot allocate machine or compact ROM image\n");
        status = 1;
        goto done;
    }
    if (boot_profile) {
        uint32_t frame;
        if ((bios_entry && strcmp(bios_entry, "sp1-u2")) ||
            !dp_neogeo_boot_profile(m, boot_profile, &frame) || (tas && frame >= movie.frames)) {
            fprintf(stderr, "deepeel neogeo: invalid US MVS v2 boot profile %s\n", boot_profile);
            goto done;
        }
        fprintf(stderr, "deepeel neogeo: HLE boot at movie frame %u\n", frame);
    }
    if (bios_hle) {
        const char *chosen = NULL;
        if (boot_profile) {
            fprintf(stderr, "deepeel neogeo: choose either --bios-hle or --boot-profile\n");
            goto done;
        }
        if (!dp_neogeo_enable_hle(m, bios_hle, &chosen, tas != NULL)) {
            fprintf(stderr, "deepeel neogeo: no HLE boot state for variant %s\n", bios_hle);
            goto done;
        }
        fprintf(stderr, "deepeel neogeo: HLE BIOS armed (variant %s)\n", chosen ? chosen : bios_hle);
    }
    dp_neogeo_set_rtc(m, rtc_epoch);
    if (rtc_set)
        fprintf(stderr, "deepeel neogeo: RTC epoch %u (%s)\n", rtc_epoch,
                rtc_arg ? "explicit --rtc" : "from the movie");
    cfg.rom_image = image;
    cfg.rom_image_size = size;
    if (cfg.dsy_path) dp_neogeo_capture(m, picture, raw_events);
    if (watch) dp_fbwatch_start("deepeel Neo Geo MVS watch");
    DpCoreResult result;
    const char *hint = argv_opt(argc, argv, "--summary");
    if (!hint) hint = argv_cov(argc, argv);
    int ok = dp_core_explore_cli(m, size, &cfg, &result, hint);
    if (watch) dp_fbwatch_stop();
    if (dump && dp_fb_dump_ppm(dump)) fprintf(stderr, "deepeel neogeo: no frame to dump\n");
    if (ok && result.flags) {
        dp_core_report(stdout, "neogeo", &result);
        core_outputs(argc, argv, "neogeo", cart, m, &result);
    }
    dp_core_result_free(&result);
    status = ok ? 0 : 1;

done:
    if (m) m->close(m);
    free(image);
    dp_movie_free(&movie);
    ng_roms_free(&roms);
    return status;
}

static int cmd_md(int argc, char **argv) {
    const char *md_rtcode = NULL;
    if (argc < 4) return usage(), 2;
    char err[256];
    DpMdCart c;
    if (dp_md_cart_load(&c, argv[3], err, sizeof err)) {
        fprintf(stderr, "deepeel: %s\n", err);
        return 1;
    }
    int rc = 0;
    if (!strcmp(argv[2], "dis")) {
        if (argc < 5) { dp_md_cart_free(&c); return usage(), 2; }
        uint32_t pc = (uint32_t)strtoul(argv[4], NULL, 16);
        int n = argc > 5 ? atoi(argv[5]) : 16;
        for (int i = 0; i < n && pc < c.size; i++) {
            DpM68kInsn in;
            unsigned len = dp_m68k_decode(c.rom + pc, c.size - pc, pc, &in);
            printf("%06X  %s\n", pc, in.text);
            pc += len ? len : 2;
        }
    } else if (!strcmp(argv[2], "explore")) {
        DpCoreConfig kcfg; dp_core_config_default(&kcfg);
        kcfg.max_path_steps = 50000000;   // boot clears RAM/VRAM with millions of dbf iterations before the first interrupt is unmasked
        kcfg.hooks = dp_machine_md_hooks();
        kcfg.snap_cov = argv_cov(argc, argv);   // periodic coverage snapshot next to the final one
        kcfg.visits_per_pc = 2000000;   // the header checksum loop runs ROM-size/2 iterations (Sonic 1: 262144): the old 262144 cap cut it one short; was 262144 at 2 M steps: natural 32 bytes at 64 visits, 126 at 262144 (old engine ~134)
        const char *md_core_tas = NULL, *md_kdump = NULL; int md_kwatch = 0; uint32_t md_entry[16]; size_t md_ne = 0;
        for (int i = 4; i < argc; i++) {
            if (!strcmp(argv[i], "--tas") && i + 1 < argc) { md_core_tas = argv[++i]; continue; }
            if (!strcmp(argv[i], "--entry") && i + 1 < argc) {   // an extra root, a 24-bit address
                if (md_ne >= 16) { fprintf(stderr, "deepeel: at most 16 --entry\n"); rc = 2; break; }
                md_entry[md_ne++] = (uint32_t)strtoul(argv[++i], NULL, 0); continue;
            }
            int used = dp_core_parse_option(&kcfg, argc, argv, i);
            if (used) { i += used - 1; continue; }
            if (explore_common_option(&kcfg, argc, argv, &i, &md_kwatch, &md_kdump)) continue;
        }
        DpMdMach *mm = dp_mdmach_open(c.rom, c.size);
        if (mm) dp_mdmach_reset(mm);   // power-on state: the 68000 starts from the vectors (without it the path faults)
        DpMachine *km = mm ? dp_machine_md(mm) : NULL;
        if (km) dp_machine_md_source(km, c.rom, c.size);
        kcfg.rom_image = c.rom; kcfg.rom_image_size = c.size;   // B8 on the linear ROM
        DpMusicKernelSeeds mks = {0}; DpSeedSet kseeds = {0};
        if (!rc && km && seedset_build(&kcfg, &mks, md_entry, NULL, md_ne, 0, 0, &kseeds)) { km->close(km); km = NULL; }
        if (rc) { if (km) km->close(km); }
        else if (!km) { fprintf(stderr, "deepeel: md: cannot open the ROM\n"); rc = 1; }
        else {
            DpMovie kmov; memset(&kmov, 0, sizeof kmov);
            if (md_core_tas) {   // GMV / BK2 pads -> kernel mask
                char terr[160] = "";
                if (dp_movie_load("md", md_core_tas, &kmov, terr, sizeof terr)) { kcfg.tas_masks32 = kmov.masks; kcfg.tas_frames = kmov.frames; kcfg.dsy_rom = argv[3]; kcfg.dsy_movie = md_core_tas; }
                else fprintf(stderr, "deepeel: --tas: %s\n", terr);
            }
            DpCoreResult kr;
            if (md_kwatch) {
                dp_fbwatch_start("deepeel md watch");
                if (md_core_tas) { const char *b = strrchr(md_core_tas, '/'); dp_fbwatch_caption(b ? b + 1 : md_core_tas); }   // the window title names the replayed movie
            }
            rc = dp_core_explore_cli(km, c.size, &kcfg, &kr, argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text")) ? 0 : 1;
            if (md_kwatch) dp_fbwatch_stop();
            if (md_kdump && dp_fb_dump_ppm(md_kdump)) fprintf(stderr, "deepeel: no frame to dump\n");
            if (!rc) {
                // Mega Drive header: overseas title at $150 (48 bytes), else the domestic one at $120; ASCII, spaces squeezed
                for (int hv = 0; hv < 2 && !kr.rom_title[0]; hv++) {
                    uint32_t ho = hv ? 0x120u : 0x150u; size_t tl = 0; int sp = 0;
                    for (uint32_t k = 0; ho + k < c.size && k < 48 && tl + 1 < sizeof kr.rom_title; k++) {
                        unsigned char ch = c.rom[ho + k];
                        if (ch == ' ' || ch == 0) { sp = tl > 0; continue; }
                        if (ch < 0x21 || ch > 0x7e) continue;
                        if (sp) kr.rom_title[tl++] = ' ';
                        sp = 0; kr.rom_title[tl++] = (char)ch;
                    }
                    kr.rom_title[tl] = 0;
                }
                dp_core_report(stdout, "md", &kr); core_outputs(argc, argv, "md", argv[3], km, &kr);
            }
            dp_core_result_free(&kr);
            dp_movie_free(&kmov);
            km->close(km);
            seedset_free(&kseeds);
        }
    } else rc = (usage(), 2);
    dp_md_cart_free(&c);
    return rc;
}


// deepeel ngp explore ROM [options]: the Neo Geo Pocket through the m0boy
// runtime (TLCS-900H).  The machine boots the cartridge directly, so the
// default root is the header's entry point (the reset PC); --entry adds
// 24-bit roots.  `deepeel ngp dis ROM ADDR [N]` disassembles from a
// cartridge address (the $200000 window).
static int cmd_ngp(int argc, char **argv) {
    if (argc < 4) return usage(), 2;
    int rc = 0;
    size_t size = 0;
    uint8_t *raw = nes_read_file(argv[3], &size);
    if (!raw) { fprintf(stderr, "deepeel: cannot read %s\n", argv[3]); return 1; }
    uint8_t *data = raw;
    // some dumps carry a loader's padding prefix, the header then sits at
    // 0x20100: strip it so the image maps flat from $200000 (as m0boy does)
    uint32_t pc0 = size >= 0x30 ? (uint32_t)data[0x1C] | ((uint32_t)data[0x1D] << 8) | ((uint32_t)data[0x1E] << 16) : 0;
    uint8_t mode0 = size >= 0x30 ? data[0x23] : 0xFF;
    if (!(pc0 >= 0x200000u && pc0 < 0xA00000u && (mode0 == 0x00 || mode0 == 0x10)) && size >= 0x20130) {
        uint32_t pc = data[0x2011C] | ((uint32_t)data[0x2011D] << 8) | ((uint32_t)data[0x2011E] << 16);
        uint8_t mode = data[0x20123];
        if (pc >= 0x200000u && pc < 0xA00000u && (mode == 0x00 || mode == 0x10)) {
            data += 0x20100; size -= 0x20100;
        }
    }
    if (!strcmp(argv[2], "dis")) {
        if (argc < 5) { free(raw); return usage(), 2; }
        uint32_t off = (uint32_t)strtoul(argv[4], NULL, 16);
        if (off < 0x200000u) off += 0x200000u;   // accept both the image offset and the cartridge address
        uint32_t img = off - 0x200000u;
        int n = argc > 5 ? atoi(argv[5]) : 16;
        for (int i = 0; i < n && img < size; i++) {
            DpTlcsInsn in;
            unsigned len = dp_tlcs900_decode(data + img, size - img, off, &in);
            printf("%06X  %s\n", off, in.text);
            unsigned adv = len ? len : 1;
            off += adv; img += adv;
        }
    } else if (!strcmp(argv[2], "explore")) {
        DpCoreConfig kcfg; dp_core_config_default(&kcfg);
        kcfg.hooks = dp_machine_ngp_hooks();
        kcfg.snap_cov = argv_cov(argc, argv);   // periodic coverage snapshot next to the final one
        uint32_t entry[16]; size_t ne = 0;
        int kwatch = 0; const char *kdump = NULL; const char *ktas = NULL; int tas_any_rom = 0;
        for (int i = 4; i < argc && !rc; i++) {
            if (!strcmp(argv[i], "--tas") && i + 1 < argc) { ktas = argv[++i]; continue; }   // a BizHawk .bk2 replayed as the first path
            if (!strcmp(argv[i], "--tas-any-rom")) { tas_any_rom = 1; continue; }
            if (!strcmp(argv[i], "--entry") && i + 1 < argc) {   // an extra root, a 24-bit cartridge address
                if (ne >= 16) { fprintf(stderr, "deepeel: at most 16 --entry\n"); rc = 2; break; }
                entry[ne++] = (uint32_t)strtoul(argv[++i], NULL, 0); continue;
            }
            int used = dp_core_parse_option(&kcfg, argc, argv, i);
            if (used) { i += used - 1; continue; }
            if (explore_common_option(&kcfg, argc, argv, &i, &kwatch, &kdump)) continue;
            if (!strcmp(argv[i], "--text") && i + 1 < argc) ++i;   // the outputs: written by core_outputs from argv
            else if (!strcmp(argv[i], "--map") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--summary") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--cov") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--rtcode") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--mapwin") && i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '8') ++i;   // handled in main() (with the optional scale)
            else if (!strcmp(argv[i], "--mapwin")) {}
            else { fprintf(stderr, "deepeel: unknown option %s\n", argv[i]); rc = 2; }
        }
        DpMachine *km = rc ? NULL : dp_machine_ngp();
        if (km) dp_machine_ngp_source(km, data, size);
        if (ktas && !rc) {   // NGP pad (Up Down Left Right A B Option) -> kernel bits; the Power column is ignored
            DpBzMovie bz; memset(&bz, 0, sizeof bz);
            size_t rn = 0; uint8_t *rd = nes_read_file(ktas, &rn);
            char terr[160] = "";
            if (!rd || !dp_bz_load(rd, rn, &bz, terr, sizeof terr)) {
                fprintf(stderr, "deepeel: --tas: %s\n", terr[0] ? terr : "cannot read the movie");
                free(rd); rc = 1;
            } else if (strcasecmp(bz.platform, "NGP")) {
                fprintf(stderr, "deepeel: --tas: movie platform %s, not NGP\n", bz.platform);
                dp_bz_free(&bz); free(rd); rc = 1;
            } else {
                int up = dp_bz_find(&bz, "Up"), dn = dp_bz_find(&bz, "Down"), lf = dp_bz_find(&bz, "Left"),
                    rt = dp_bz_find(&bz, "Right"), a = dp_bz_find(&bz, "A"), b = dp_bz_find(&bz, "B"),
                    op = dp_bz_find(&bz, "Option");
                if (up < 0 || dn < 0 || lf < 0 || rt < 0 || a < 0 || b < 0 || op < 0) {
                    fprintf(stderr, "deepeel: --tas: movie LogKey lacks an NGP pad column\n");
                    dp_bz_free(&bz); free(rd); rc = 1;
                } else {
                    uint8_t sha[20]; char hex[41];
                    dp_sha1(raw, (size_t)(data - raw) + size, sha);   // digest of the file as loaded (the header SHA1 covers the whole dump)
                    for (int i = 0; i < 20; i++) snprintf(hex + i * 2, 3, "%02X", sha[i]);
                    if (strcasecmp(hex, bz.sha1) && !tas_any_rom) {   // another revision desyncs by construction
                        fprintf(stderr, "deepeel: TAS %s refused: recorded on another ROM (movie %s, file %s); --tas-any-rom forces it\n", ktas, bz.sha1, hex);
                        dp_bz_free(&bz); free(rd); rc = 1;
                    } else {
                        if (!strcasecmp(hex, bz.sha1)) fprintf(stderr, "deepeel: TAS %s: ROM identity verified (%s)\n", ktas, bz.sha1);
                        uint32_t *kmasks = malloc((bz.nframes ? bz.nframes : 1) * sizeof *kmasks);
                        if (!kmasks) rc = 1;
                        else {
                            for (uint32_t f = 0; f < bz.nframes; f++) {
                                uint32_t k = 0;
                                if (dp_bz_held(&bz, f, up)) k |= DP_IN_UP;
                                if (dp_bz_held(&bz, f, dn)) k |= DP_IN_DOWN;
                                if (dp_bz_held(&bz, f, lf)) k |= DP_IN_LEFT;
                                if (dp_bz_held(&bz, f, rt)) k |= DP_IN_RIGHT;
                                if (dp_bz_held(&bz, f, a)) k |= DP_IN_B1;
                                if (dp_bz_held(&bz, f, b)) k |= DP_IN_B2;
                                if (dp_bz_held(&bz, f, op)) k |= DP_IN_START;   // Option
                                kmasks[f] = k;
                            }
                            kcfg.tas_masks32 = kmasks;
                            kcfg.tas_frames = bz.nframes;
                            kcfg.dsy_rom = argv[3]; kcfg.dsy_movie = ktas;
                        }
                        if (rc) { dp_bz_free(&bz); free(rd); }
                        else if (getenv("DEEPEEL_TAS_MASKS")) {   // the movie as lr_dsy masks (U D L R B A Option -), for the BizHawk reference side
                            FILE *mf = fopen(getenv("DEEPEEL_TAS_MASKS"), "wb");
                            if (mf) {
                                for (uint32_t f = 0; f < bz.nframes; f++) {
                                    uint32_t k = kcfg.tas_masks32[f]; uint8_t r = (uint8_t)(k & 0x0F);
                                    if (k & DP_IN_B2) r |= 0x10; if (k & DP_IN_B1) r |= 0x20; if (k & DP_IN_START) r |= 0x40;
                                    fputc(r, mf);
                                }
                                fclose(mf);
                            }
                            dp_bz_free(&bz); free(rd);
                        } else { dp_bz_free(&bz); free(rd); }
                    }
                }
            }
        }
        // the main thread boots its own machine first: the start state (the
        // header's entry, the reset PC) is saved from it before the workers clone
        if (km && km->attach && !km->attach(km)) { km->close(km); km = NULL; }
        kcfg.rom_image = data; kcfg.rom_image_size = size;   // B8: the cov offsets are the image offsets
        DpMusicKernelSeeds mks = {0}; DpSeedSet kseeds = {0};
        if (!rc && (!km || seedset_build(&kcfg, &mks, entry, NULL, ne, 0, 0, &kseeds))) {
            fprintf(stderr, "deepeel: ngp: cannot open the ROM\n");
            if (km) km->close(km);
            km = NULL; rc = 1;
        }
        if (km) {
            DpCoreResult kr;
            if (kwatch) dp_fbwatch_start("deepeel ngp watch");
            rc = dp_core_explore_cli(km, size, &kcfg, &kr, argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text")) ? 0 : 1;
            if (kwatch) dp_fbwatch_stop();
            if (kdump && dp_fb_dump_ppm(kdump)) fprintf(stderr, "deepeel: no frame to dump\n");
            if (!rc) {
                // Neo Geo Pocket header: the 12-byte name at 0x24 (printable run; the
                // Japanese releases carry UTF-16, the run is empty then — the file stem shows)
                size_t tl = 0;
                for (uint32_t k = 0x24; k < 0x30 && k < size && tl + 1 < sizeof kr.rom_title; k++) {
                    unsigned char ch = data[k];
                    if (ch >= 0x20 && ch < 0x7f) kr.rom_title[tl++] = (char)ch;
                }
                kr.rom_title[tl] = 0;
                dp_core_report(stdout, "ngp", &kr); core_outputs(argc, argv, "ngp", argv[3], km, &kr);
            }
            dp_core_result_free(&kr);
            km->close(km);
            seedset_free(&kseeds);
        }
    } else rc = (usage(), 2);
    free(raw);
    return rc;
}


static int saturn_address(const char *arg, uint32_t *value)
{
    char *end;
    errno = 0;
    unsigned long n = strtoul(arg, &end, 0);
    if (errno || end == arg || *end || !n || n > UINT32_MAX) return 0;
    *value = (uint32_t)n;
    return 1;
}

static volatile sig_atomic_t saturn_capture_interrupted;

static void saturn_capture_interrupt(int signal_number)
{
    (void)signal_number;
    saturn_capture_interrupted = 1;
}

static int saturn_capture_cancelled(void)
{
    return saturn_capture_interrupted;
}

static int saturn_nvram_lock(const char *path)
{
    char *lock = malloc(strlen(path) + sizeof ".lock");
    if (!lock) return -1;
    sprintf(lock, "%s.lock", path);
    int fd = open(lock, O_CREAT | O_RDWR, 0600);
    free(lock);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) {
        const int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

static int saturn_nvram_default(char *path, size_t capacity)
{
    const char *state = getenv("XDG_STATE_HOME");
    const char *home = getenv("HOME");
    int n = (state && state[0] == '/') ? snprintf(path, capacity, "%s/deepeel", state) :
            (home && home[0] == '/') ? snprintf(path, capacity, "%s/.local/state/deepeel", home) : -1;
    static const char name[] = "/saturn.nvram";
    if (n < 0 || (size_t)n + sizeof name > capacity) { errno = EINVAL; return 0; }
    if (!du_mkdir_p(path)) return 0;
    memcpy(path + n, name, sizeof name);
    return 1;
}

static void saturn_command_close(DpMachine *m, SaturnImage *image, uint8_t *bios)
{
    if (m) m->close(m);
    dp_saturn_set_bios(NULL, 0);
    free(bios);
    saturn_image_close(image);
}

static const char *dump_domain_name;   // DEEPEEL_DUMP_DOMAIN: the one domain the diagnostic dump keeps
static int dump_domain_wanted(const char *name) { return !strcmp(name, dump_domain_name); }

static int cmd_saturn(int argc, char **argv)
{
    if (argc < 4) return usage(), 2;
    const int live = !strcmp(argv[2], "play");
    if (!live && strcmp(argv[2], "explore")) return usage(), 2;
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.hooks = dp_saturn_hooks();
    cfg.visits_per_pc = 4000000;   // boot delay loops count up to hundreds of thousands of iterations (Sonic Jam: three nested waits before the first CD command)
    cfg.exact_bounded = 1;   // a TVSTAT/HIRQ poll spins on an unchanging state: cut it at the first exact repeat
    cfg.attract_frames = 0;
    int saturn_watch = 0;   // --watch [FPS]: the explorer's replayed sessions (attract, movie, random pads) on screen
    uint32_t load_addr = 0, entry = 0;
    uint8_t *bios = NULL; size_t bios_size = 0;
    const char *bios_path = NULL, *nvram = NULL, *boot_cache = NULL;
    int bios_handoff = 0;
    DpSaturnBiosProfile bios_profile = DP_SATURN_BIOS_DEFAULT;
    const char *saturn_tas = NULL, *dsy_pad_path = NULL;
    int dsy_window = live, dsy_no_image = 0, mute = 0, cart_ram = 0;
    for (int i = 4; i < argc; i++) {
        const char *opt = argv[i];
        if (!strcmp(opt, "--load") || !strcmp(opt, "--entry")) {
            uint32_t *addr = !strcmp(opt, "--load") ? &load_addr : &entry;
            if (++i == argc || !saturn_address(argv[i], addr)) {
                fprintf(stderr, "deepeel saturn: invalid address for %s\n", opt);
                return 2;
            }
            continue;
        }
        if (!strcmp(opt, "--bios-hle") || !strcmp(opt, "--bios") || !strcmp(opt, "--bios-handoff")) {
            if (bios_path || bios_profile || ++i == argc) {
                fprintf(stderr, "deepeel saturn: select one BIOS mode and provide its argument\n");
                return 2;
            }
            if (!strcmp(opt, "--bios-hle")) {
                if (!strcmp(argv[i], "jp-1.00")) bios_profile = DP_SATURN_BIOS_JP_100;
                else if (!strcmp(argv[i], "us-1.00a")) bios_profile = DP_SATURN_BIOS_US_100A;
                else {
                    fprintf(stderr, "deepeel saturn: unknown HLE revision %s (jp-1.00, us-1.00a)\n", argv[i]);
                    return 2;
                }
            } else {
                bios_path = argv[i];
                bios_handoff = !strcmp(opt, "--bios-handoff");
            }
            continue;
        }
        if (i + 1 < argc && !strcmp(opt, "--boot-cache")) { boot_cache = argv[++i]; continue; }
        if (i + 1 < argc && !strcmp(opt, "--nvram")) { nvram = argv[++i]; continue; }
        if (i + 1 < argc && !strcmp(opt, "--jobs")) {
            const char *value = argv[++i];
            if (!strcmp(value, "auto")) cfg.jobs = (unsigned)auto_jobs();
            else if (!saturn_address(value, &cfg.jobs)) {
                fprintf(stderr, "deepeel saturn: invalid --jobs\n");
                return 2;
            }
            continue;
        }
        if (i + 1 < argc && (!strcmp(opt, "--max-total") || !strcmp(opt, "--max-steps"))) {
            int total = !strcmp(opt, "--max-total");
            char *end;
            const char *value = argv[++i];
            errno = 0;
            uint64_t budget = strtoull(value, &end, 0);
            if (errno || end == value || *end || *value == '-' || (!total && budget > UINT32_MAX)) {
                fprintf(stderr, "deepeel saturn: invalid budget for %s\n", opt);
                return 2;
            }
            if (total) cfg.max_total = budget;
            else cfg.max_path_steps = (uint32_t)budget;
            continue;
        }
        if (i + 1 < argc && !strcmp(opt, "--tas")) { saturn_tas = argv[++i]; continue; }
        if (i + 1 < argc && !strcmp(opt, "--dsy-pad")) { dsy_pad_path = argv[++i]; continue; }
        if (!strcmp(opt, "--dsy-no-image")) { dsy_no_image = 1; continue; }
        if (!strcmp(opt, "--cart-ram-4m")) { cart_ram = 1; continue; }
        if (live && !strcmp(opt, "--mute")) { mute = 1; continue; }
        if (!strcmp(opt, "--dsy-window")) { dsy_window = 1; continue; }
        if (!live && !strcmp(opt, "--watch")) {
            saturn_watch = 30;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') saturn_watch = atoi(argv[++i]);
            if (saturn_watch < 1) saturn_watch = 1;
            if (saturn_watch > 60) saturn_watch = 60;
            continue;
        }
        int used = dp_core_parse_option(&cfg, argc, argv, i);
        if (used) i += used - 1;
        else if (i + 1 < argc && (!strcmp(opt, "--text") || !strcmp(opt, "--summary") ||
                 !strcmp(opt, "--map") || !strcmp(opt, "--cov") || !strcmp(opt, "--sh2-coverage") ||
                 !strcmp(opt, "--dsy-run") || !strcmp(opt, "--dsy-frames") || !strcmp(opt, "--dsy-ppm"))) i++;
        else if (!skip_mapwin(argc, argv, &i)) {
            fprintf(stderr, "deepeel saturn: unknown or incomplete option %s\n", opt);
            return 2;
        }
    }
    SaturnImage image;
    char error[256];
    const char *sh2_coverage = argv_opt(argc, argv, "--sh2-coverage");
    const char *dsy_out = argv_opt(argc, argv, "--dsy-run");
    if (boot_cache && !bios_handoff) {
        fprintf(stderr, "deepeel saturn: --boot-cache requires --bios-handoff FILE\n");
        return 2;
    }
    if ((nvram || bios_handoff) && (!(dsy_out || dsy_window) || saturn_tas)) {
        fprintf(stderr, "deepeel saturn: --nvram and --bios-handoff require playback or capture without --tas\n");
        return 2;
    }
    if (live && dsy_pad_path) {   // play --tas FILM follows the replay path, then hands the pad back to the keyboard
        fprintf(stderr, "deepeel saturn: use explore for recorded pad files\n");
        return 2;
    }
    if (dsy_no_image && !dsy_out) {
        fprintf(stderr, "deepeel saturn: --dsy-no-image requires --dsy-run\n");
        return 2;
    }
    if (dsy_pad_path && (!dsy_out || saturn_tas)) {
        fprintf(stderr, "deepeel saturn: --dsy-pad requires --dsy-run and no --tas\n");
        return 2;
    }
    if (!saturn_image_open(&image, argv[3], load_addr, entry, error, sizeof error)) {
        fprintf(stderr, "deepeel saturn: %s\n", error);
        return 2;
    }
    image.cart_ram_enabled = cart_ram;
    if (bios_path) {
        FILE *bf = fopen(bios_path, "rb");
        if (bf) {
            bios = malloc(0x80000);
            if (bios) bios_size = fread(bios, 1, 0x80000, bf);
            if (ferror(bf) || (bios_handoff && (fgetc(bf) != EOF || ferror(bf)))) bios_size = 0;
            fclose(bf);
        }
        if (bios_size < 8 || (bios_handoff && (bios_size != 0x80000 || !image.sector_size))) {
            fprintf(stderr, "deepeel saturn: cannot use BIOS %s (handoff requires a 512 KiB BIOS and a bootable disc)\n", bios_path);
            free(bios);
            saturn_image_close(&image);
            return 2;
        }
    }
    dp_saturn_set_bios(bios, bios_size);
    DpMachine *m = bios_profile ? dp_machine_saturn_hle(&image, bios_profile)
                                   : dp_machine_saturn(&image);
    if (!m) {
        fprintf(stderr, "deepeel saturn: %s\n", bios_profile
                ? "revision profiles require a bootable disc" : "cannot initialize runtime");
        saturn_command_close(NULL, &image, bios);
        return 1;
    }
    if (sh2_coverage) dp_saturn_cover_sh2(m);
    DpMovie saturn_movie = {0};
    unsigned skipped = 0;
    char saturn_source[256];
    if (saturn_tas) {   // --tas FILE.bkm or FILE.bk2: the pad masks drive the run (DSY capture) and the explorer's replay path
        char terr[256];
        if (!dp_movie_load("saturn", saturn_tas, &saturn_movie, terr, sizeof terr)) {
            fprintf(stderr, "deepeel saturn: --tas: %s\n", terr);
            saturn_command_close(m, &image, bios);
            return 2;
        }
        dp_tasshot_emu(image.data_path ? image.data_path : argv[3], saturn_movie.frames, saturn_tas, saturn_source, sizeof saturn_source);
        if (!*saturn_source) {
            fprintf(stderr, "deepeel saturn: TASVideos could not resolve the source emulator for %s (%u frames)\n",
                    saturn_tas, saturn_movie.frames);
            dp_movie_free(&saturn_movie);
            saturn_command_close(m, &image, bios);
            return 2;
        }
        if ((saturn_movie.saturn_initial_time[0] || !strcmp(saturn_source, "BizHawk 2.4.2")) &&
            !dp_saturn_replay_rtc(m, saturn_movie.saturn_initial_time, saturn_movie.saturn_language)) {
            fprintf(stderr, "deepeel saturn: %s replay requires valid deterministic RTC and language settings\n",
                    saturn_source);
            dp_movie_free(&saturn_movie);
            saturn_command_close(m, &image, bios);
            return 2;
        }
        fprintf(stderr, "deepeel saturn: replay %s (%u frames, source %s)\n",
                saturn_tas, saturn_movie.frames, saturn_source);
        skipped = dp_saturn_hle_skipped_frames(m, saturn_source, saturn_movie.frames);
        if (skipped)
            fprintf(stderr, "deepeel saturn: HLE skipped %u BIOS frames; replay begins at movie frame %u\n",
                    skipped, skipped + 1);
        cfg.tas_masks32 = saturn_movie.masks + skipped;
        cfg.tas_frames = saturn_movie.frames - skipped;
        cfg.tas_emu = saturn_source;
        cfg.dsy_rom = argv[3];
        cfg.dsy_movie = saturn_tas;   // the aligned capture resolves the film's emulator through TASVideos
    }
    if (dsy_window && !dp_fbwatch_available()) {
        fprintf(stderr, "deepeel saturn: %s requires the SDL2 viewer\n", live ? "play" : "--dsy-window");
        dp_movie_free(&saturn_movie);
        saturn_command_close(m, &image, bios);
        return 2;
    }
    char default_nvram[4096];
    if (live && !nvram) {
        if (!saturn_nvram_default(default_nvram, sizeof default_nvram)) {
            perror("deepeel saturn: default NVRAM directory");
            dp_movie_free(&saturn_movie);
            saturn_command_close(m, &image, bios);
            return 1;
        }
        nvram = default_nvram;
    }
    if (dsy_out || dsy_window) {
        dp_saturn_prepare_playback(m);
        if (dsy_no_image) dp_saturn_omit_capture_image(m);
        const int capture_picture = dsy_out && !dsy_no_image;
        const char *limit = argv_opt(argc, argv, "--dsy-frames");
        const int compare_watch = dsy_window && getenv("DEEPEEL_REF_FEED");
        unsigned frames = limit ? (unsigned)strtoul(limit, NULL, 10) : live ? UINT32_MAX : 60;
        const unsigned film_offset = compare_watch ? skipped : 0;
        if (compare_watch) {
            if (frames <= film_offset) {
                fprintf(stderr, "deepeel saturn: watch frame limit precedes the HLE handoff\n");
                dp_movie_free(&saturn_movie);
                saturn_command_close(m, &image, bios);
                return 2;
            }
            frames -= film_offset;
        }
        struct sigaction old;
        int direct = 0;
        const int handle_interrupt = dsy_window || bios_handoff || nvram;
        if (handle_interrupt) {
            const struct sigaction action = { .sa_handler = saturn_capture_interrupt };
            if (sigaction(SIGINT, &action, &old) != 0) {
                perror("deepeel saturn: SIGINT");
                dp_movie_free(&saturn_movie);
                saturn_command_close(m, &image, bios);
                return 1;
            }
        }
        int nvram_fd = -1;
        int ready = 1;
        if (nvram) {
            nvram_fd = saturn_nvram_lock(nvram);
            ready = nvram_fd >= 0 && dp_saturn_nvram_load(m, nvram);
            if (!ready) perror(nvram);
        }
        if (ready && bios_handoff) {
            int hit = 0;
            if (boot_cache) {
                char build_id[65];
                if (!du_mkdir_p(boot_cache)) {
                    perror(boot_cache);
                    ready = 0;
                } else {
                    const char *id = dp_sha256_file_hex("/proc/self/exe", build_id) ? build_id : NULL;
                    if (!id) fprintf(stderr, "deepeel saturn: executable fingerprint unavailable, bypassing boot cache\n");
                    ready = dp_saturn_boot_cached(m, boot_cache, id, saturn_capture_cancelled, &hit);
                    if (ready) fprintf(stderr, "deepeel saturn: boot cache %s\n", hit ? "hit" : "miss");
                }
            } else {
                ready = dp_saturn_boot_to_ip(m, saturn_capture_cancelled);
            }
            if (ready) fprintf(stderr, "deepeel saturn: BIOS handoff at frame %llu\n", (unsigned long long)m->frame(m));
            else fprintf(stderr, "deepeel saturn: BIOS did not reach disc IP entry %08x\n", image.entry);
        }
        if (!ready) {
            if (nvram_fd >= 0) close(nvram_fd);
            if (handle_interrupt) sigaction(SIGINT, &old, NULL);
            dp_movie_free(&saturn_movie);
            saturn_command_close(m, &image, bios);
            return saturn_capture_interrupted ? 130 : 1;
        }
        if (dsy_window) {
            direct = !compare_watch && dp_saturn_window_start(m, "deepeel Saturn Vulkan");
            if (live) dp_saturn_live_start(m, !mute);
            if (!direct && dp_fbwatch_start(live ? "deepeel Saturn" : "deepeel Saturn DSY3") != 0) {
                if (live) dp_saturn_live_stop(m);
                sigaction(SIGINT, &old, NULL);
                if (nvram_fd >= 0) close(nvram_fd);
                dp_movie_free(&saturn_movie);
                saturn_command_close(m, &image, bios);
                return 1;
            }
            const char *base = strrchr(argv[3], '/');
            dp_fbwatch_caption(base ? base + 1 : argv[3]);
            dp_fbwatch_progress(film_offset, frames + film_offset, 0);
        }
        DpDsyWriter w = {0};
        int ok = !dsy_out || dp_dsy_open_ex(&w, dsy_out, 0, dp_dsy_env_interval());
        FILE *pad = dsy_pad_path ? fopen(dsy_pad_path, "rb") : NULL;
        if (dsy_pad_path && !pad) { perror(dsy_pad_path); ok = 0; }
        static uint32_t px[DP_PICTURE_MAX];
        const int timing = getenv("DEEPEEL_SATURN_TIMING") != NULL;
        const int pace = getenv("DEEPEEL_NO_PACE") == NULL;
        const double saturn_fps = 59.82;
        const int64_t frame_period_ns = 16716817;
        struct timespec speed_start = {0};
        struct timespec last_title = {0};
        unsigned speed_frames = 0;
        char speed[64] = "";
        uint64_t emulation_ns = 0, output_ns = 0;
        unsigned timed_frames = 0;
        const char *pad_shift_env = getenv("DP_TAS_PAD_SHIFT");
        const int pad_shift = pad_shift_env ? atoi(pad_shift_env) : 0;
        for (unsigned f = 1; f && ok && !saturn_capture_interrupted && f <= frames; f++)
        {
            if (dsy_window && !direct && dp_stop) break;
            if (compare_watch) dp_fb_sync_gate((uint64_t)f + film_offset);
            if (compare_watch && dp_stop) break;
            if (direct && dp_saturn_window_closed(m)) { saturn_capture_interrupted = 1; break; }
            const int64_t movie_frame = (int64_t)f - 1 - pad_shift;
            const int movie_active = saturn_movie.masks && (!live || movie_frame < cfg.tas_frames);
            if (live && !movie_active) dp_saturn_live_input(m);
            if (movie_active)
                m->set_input(m, movie_frame >= 0 && movie_frame < cfg.tas_frames
                            ? cfg.tas_masks32[movie_frame] : 0);
            if (pad) {
                uint8_t bytes[2] = { 0 };
                const size_t n = fread(bytes, 1, sizeof bytes, pad);
                if (ferror(pad) || n == 1 || (bytes[1] & 0xe0)) {
                    fprintf(stderr, "deepeel saturn: invalid pad mask at frame %u\n", f);
                    ok = 0;
                    break;
                }
                m->set_input(m, bytes[0] | (uint32_t)bytes[1] << 8);
            }
            struct timespec t0;
            if (timing || dsy_window) clock_gettime(CLOCK_MONOTONIC, &t0);
            int pw = 0, ph = 0;
            int closed = 0;
            ok = live ? dp_saturn_live_frame(m, &closed) : m->advance_frame(m, 0);
            if (closed) { saturn_capture_interrupted = 1; break; }
            struct timespec emulated;
            if (timing) clock_gettime(CLOCK_MONOTONIC, &emulated);
            if (ok && dsy_out)
                ok = dsy_window && capture_picture ? dp_saturn_capture_picture(m, &w, f, px, &pw, &ph) : dp_dsy_capture(&w, m, f);
            else if (!ok && dsy_out) {
                if (dp_dsy_capture(&w, m, f))
                    fprintf(stderr, "deepeel saturn: saved stopped state at DSY frame %u\n", f);
                else
                    fprintf(stderr, "deepeel saturn: could not save stopped state\n");
            }
            if (ok && dsy_window) {
                if (direct && !capture_picture) dp_saturn_window_present(m);
                if (direct && !dp_saturn_window_active(m)) {
                    direct = 0;
                    ok = dp_fbwatch_start("deepeel Saturn") == 0;
                    if (!ok) break;
                }
                if (!direct) {
                    if (!pw || !ph) m->render(m, px, DP_PICTURE_MAX, &pw, &ph);
                    if (pw > 0 && ph > 0) dp_fb_publish(px, pw, ph, (uint64_t)f + film_offset);
                }
            }
            struct timespec completed;
            if (ok && (timing || dsy_window)) clock_gettime(CLOCK_MONOTONIC, &completed);
            if (timing && ok) {
                emulation_ns += (emulated.tv_sec - t0.tv_sec) * INT64_C(1000000000) +
                                emulated.tv_nsec - t0.tv_nsec;
                output_ns += (completed.tv_sec - emulated.tv_sec) * INT64_C(1000000000) +
                             completed.tv_nsec - emulated.tv_nsec;
                ++timed_frames;
            }
            if (ok && dsy_window) {
                if (f == 1) speed_start = t0;
                ++speed_frames;
                if (speed_frames == 30 || f == frames) {
                    const double seconds = difftime(completed.tv_sec, speed_start.tv_sec) +
                                           (completed.tv_nsec - speed_start.tv_nsec) * 1e-9;
                    if (seconds > 0) {
                        const double fps = speed_frames / seconds;
                        snprintf(speed, sizeof speed, "  %.1f fps  %.2fx", fps, fps / saturn_fps);
                    }
                    speed_start = completed;
                    speed_frames = 0;
                }
                if (direct) {
                    const int64_t title_elapsed = (int64_t)(completed.tv_sec - last_title.tv_sec) *
                                                 INT64_C(1000000000) + completed.tv_nsec - last_title.tv_nsec;
                    if (f == 1 || f == frames || title_elapsed >= INT64_C(100000000)) {
                        char title[128];
                        snprintf(title, sizeof title, "deepeel Saturn Vulkan | Frame %u%s", f, speed);
                        dp_saturn_window_title(m, title);
                        last_title = completed;
                    }
                } else {
                    const unsigned total = live && frames == UINT32_MAX ? 0 : frames + film_offset;
                    dp_fbwatch_progress(f + film_offset, total, f == frames);
                    if (speed[0]) dp_fbwatch_progress_info(speed);
                }
                if (pace && !compare_watch) {
                    const int64_t elapsed = (int64_t)(completed.tv_sec - t0.tv_sec) * INT64_C(1000000000) +
                                            completed.tv_nsec - t0.tv_nsec;
                    if (elapsed < frame_period_ns) {
                        const struct timespec delay = {0, frame_period_ns - elapsed};
                        nanosleep(&delay, NULL);
                    }
                }
            }
        }
        if (compare_watch && !saturn_capture_interrupted && !dp_stop) {
            if (!ok) {
                const unsigned movie_frame = (unsigned)m->frame(m) + film_offset;
                fprintf(stderr, "deepeel saturn: watch stopped at movie frame %u\n", movie_frame);
                dp_fbwatch_progress(movie_frame, frames + film_offset, 0);
                dp_fbwatch_progress_info("  emulation stopped");
            }
            const struct timespec delay = { .tv_nsec = 50000000 };
            while (!saturn_capture_interrupted && !dp_stop) nanosleep(&delay, NULL);
        }
        if (timed_frames)
            fprintf(stderr, "Saturn timing (%u frames): emulation %.3f ms/frame, output %.3f ms/frame\n",
                    timed_frames, emulation_ns / (1e6 * timed_frames), output_ns / (1e6 * timed_frames));
        if (dsy_window) {
            if (!direct) dp_fbwatch_stop();
            if (live) dp_saturn_live_stop(m);
        }
        if (w.f) dp_dsy_close(&w);
        if (pad) fclose(pad);
        if (getenv("DEEPEEL_DUMP_DOMAIN") && getenv("DEEPEEL_DUMP_FILE") && m->dmap) {   // diagnostic: the last state of one domain
            dump_domain_name = getenv("DEEPEEL_DUMP_DOMAIN");
            DpDomain dd[8]; unsigned nd = dp_dm_domains(m->dmap, dd, 8, dump_domain_wanted);
            for (unsigned i = 0; i < nd; i++) {
                FILE *df = fopen(getenv("DEEPEEL_DUMP_FILE"), "wb"); if (df) { fwrite(dd[i].data, 1, dd[i].len, df); fclose(df); }
            }
        }
        if (!ok) {
            if (live) fprintf(stderr, "deepeel saturn: playback stopped at frame %u\n", (unsigned)m->frame(m));
            else fprintf(stderr, "deepeel saturn: dsy capture stopped at frame %u of %u\n", (unsigned)m->frame(m), frames);
        }
        const char *ppm = argv_opt(argc, argv, "--dsy-ppm");   // the last frame, as a PPM
        if (ppm && m->render) {
            int pw = 0, ph = 0;
            FILE *o = m->render(m, px, DP_PICTURE_MAX, &pw, &ph) ? fopen(ppm, "wb") : NULL;
            if (o) { fprintf(o, "P6\n%d %d\n255\n", pw, ph); for (int i = 0; i < pw * ph; i++) { fputc(px[i] >> 16, o); fputc(px[i] >> 8, o); fputc(px[i], o); } fclose(o); }
        }
        if (dp_saturn_handoff_pending(m)) {
            fprintf(stderr, "deepeel saturn: handoff PC %08x was not reached\n", image.entry);
            ok = 0;
        }
        if (sh2_coverage && !dp_saturn_write_sh2(m, sh2_coverage)) { perror(sh2_coverage); ok = 0; }
        int saved = 1;
        if (nvram_fd >= 0) {
            saved = !ok || dp_saturn_nvram_save(m, nvram);
            if (!saved) perror(nvram);
            close(nvram_fd);
        }
        if (handle_interrupt) sigaction(SIGINT, &old, NULL);
        dp_movie_free(&saturn_movie);
        saturn_command_close(m, &image, bios);
        if (!saved) return 1;
        return saturn_capture_interrupted ? (live ? 0 : 130) : (ok ? 0 : 1);
    }
    size_t rom_size = 0;
    uint8_t *rom = dp_saturn_rom_build(&image, &rom_size);
    if (!rom) { fprintf(stderr, "deepeel saturn: out of memory\n"); dp_movie_free(&saturn_movie); saturn_command_close(m, &image, bios); return 1; }
    cfg.rom_image = rom;
    cfg.rom_image_size = rom_size;
    DpCoreResult result;
    const char *hint = argv_opt(argc, argv, "--map");
    if (!hint) hint = argv[3];
    if (saturn_watch) { cfg.watch_every = (unsigned)(60 / saturn_watch); dp_fbwatch_start("deepeel saturn watch"); }
    int ok = dp_core_explore_cli(m, rom_size, &cfg, &result, hint);
    if (saturn_watch) dp_fbwatch_stop();
    if (ok) {
        dp_saturn_report(m, stdout);
        dp_core_report(stdout, "saturn", &result);
        core_outputs(argc, argv, "saturn", argv[3], m, &result);
    }
    if (sh2_coverage && !dp_saturn_write_sh2(m, sh2_coverage)) { perror(sh2_coverage); ok = 0; }
    dp_core_result_free(&result);
    dp_movie_free(&saturn_movie);
    saturn_command_close(m, &image, bios);
    free(rom);
    return ok ? 0 : 1;
}

// deepeel gp32 explore APP [options]: a GP32 application (.fxe, .gxb, .zpk)
// on the m0boy S3C2400 runtime (ARM920T), with the HLE firmware or a BIOS.
// There are no movies for this machine: the coverage comes from the forks,
// many random-pad runs and the static analysis.

// the code map a recompiler consumes: runs of image bytes of one class and one instruction set
static void gp32_write_code(const char *path, const uint8_t *image, size_t size, int64_t bios, const DpCoreResult *r) {
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "deepeel: cannot write %s\n", path); return; }
    uint8_t sha[20]; char hex[41];
    dp_sha1(image, size, sha);
    for (int i = 0; i < 20; i++) snprintf(hex + i * 2, 3, "%02x", sha[i]);
    fprintf(f, "# deepeel gp32 code v1: offset length class(natural|forced|static|inferred|data) mode(arm|thumb|-)\n");
    fprintf(f, "base 0c000000\nimage %zu %s\n", size, hex);
    if (bios >= 0) fprintf(f, "bios %06llx 00000000\n", (unsigned long long)bios);   // from this offset the image is the ROM at address 0
    static const char *const cls[] = { "", "natural", "forced", "static", "inferred", "data" };
    static const char *const modes[] = { "-", "arm", "thumb" };
    size_t n = r->rom_size < size ? r->rom_size : size, from = 0;
    int c0 = 0, m0 = 0;
    for (size_t i = 0; i <= n; i++) {
        int c = 0, m = 0;
        if (i < n) {
            uint8_t fl = r->flags[i];
            if (fl & DP_CORE_NATURAL) c = 1;
            else if (fl & DP_CORE_FORCED) c = 2;
            else if ((fl & DP_CORE_STATIC) || (r->prov && r->prov[i])) c = 3;
            else if (r->inferred && r->inferred[i] == DP_MAP_INF_CODE) c = 4;
            if (fl & DP_CORE_COPIED) c = (c == 1) ? 1 : c;
            if (!c && (fl & DP_CORE_DATA)) c = 5;
            if (c && c != 5 && r->isa_mode) {
                m = r->isa_mode[i];
                // operand bytes carry no mode of their own: the instruction's head does
                if (!m && c == c0) m = m0;
                if (m > 2) m = 0;
            }
        }
        if (c == c0 && m == m0) continue;
        if (c0) fprintf(f, "%06zx %zx %s %s\n", from, i - from, cls[c0], modes[m0]);
        from = i; c0 = c; m0 = m;
    }
    fclose(f);
}

static int cmd_gp32(int argc, char **argv) {
    if (argc < 4 || strcmp(argv[2], "explore")) return usage(), 2;
    DpCoreConfig kcfg; dp_core_config_default(&kcfg);
    kcfg.hooks = dp_machine_gp32_hooks();
    kcfg.snap_cov = argv_cov(argc, argv);
    // a frame is about a million instructions here, and ARM's dense encoding makes the speculative disassembly of holes noise
    kcfg.max_total = 400000000ull; kcfg.max_path_steps = 500000; kcfg.no_spec = 1;
    kcfg.visits_per_pc = 4000000;   // clearing or decompressing megabytes and waiting for a frame are loops of millions of iterations
    kcfg.frontier_lz4 = 1;   // a state is mostly zeroed caches and sparse page ids
    kcfg.no_irq_jitter = 1;  // one delivery point per interrupt: this SoC takes it at once
    unsigned irq_cap = 512;
    kcfg.lean_sessions = 1;
    kcfg.random_runs = 24; kcfg.random_min = 1800; kcfg.random_stall = 1800; kcfg.random_hold = 4;
    DpGp32Options o = { .exec_path = argv[3] };
    uint32_t entry[16]; size_t ne = 0;
    int rc = 0, kwatch = 0; const char *kdump = NULL, *code = NULL, *image_out = NULL;
    for (int i = 4; i < argc && !rc; i++) {
        const char *a = argv[i];
        int more = i + 1 < argc;
        if (!strcmp(a, "--bios") && more) o.bios_path = argv[++i];
        else if (!strcmp(a, "--card") && more) o.card_path = argv[++i];
        else if (!strcmp(a, "--card-readonly")) o.card_readonly = 1;
        else if (!strcmp(a, "--probe-frames") && more) o.probe_frames = (unsigned)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--image") && more) {
            const char *v = argv[++i];
            if (!strcmp(v, "auto")) o.image = DP_GP32_IMAGE_AUTO;
            else if (!strcmp(v, "payload")) o.image = DP_GP32_IMAGE_PAYLOAD;
            else if (!strcmp(v, "snapshot")) o.image = DP_GP32_IMAGE_SNAPSHOT;
            else { fprintf(stderr, "deepeel: --image auto|payload|snapshot\n"); rc = 2; }
        }
        else if (!strcmp(a, "--irq-cap") && more) irq_cap = (unsigned)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--cpi") && more) o.cpi = (unsigned)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--code") && more) code = argv[++i];
        else if (!strcmp(a, "--image-out") && more) image_out = argv[++i];
        else if (!strcmp(a, "--spec")) kcfg.no_spec = 0;
        else if (!strcmp(a, "--entry") && more) {   // an extra root, an SDRAM address; an odd address is Thumb
            if (ne >= 16) { fprintf(stderr, "deepeel: at most 16 --entry\n"); rc = 2; break; }
            uint32_t v = (uint32_t)strtoul(argv[++i], NULL, 0);
            entry[ne++] = (v & 1u) ? (v - 1u) | DP_ARM_THUMB : v;
        } else {
            int used = dp_core_parse_option(&kcfg, argc, argv, i);
            if (used) { i += used - 1; continue; }
            if (explore_common_option(&kcfg, argc, argv, &i, &kwatch, &kdump)) continue;
            if (!strcmp(a, "--max-steps") && more) kcfg.max_path_steps = strtoull(argv[++i], NULL, 0);
            else if ((!strcmp(a, "--text") || !strcmp(a, "--map") || !strcmp(a, "--summary") || !strcmp(a, "--cov") ||
                      !strcmp(a, "--rtcode")) && more) ++i;   // written by core_outputs
            else if (!skip_mapwin(argc, argv, &i)) { fprintf(stderr, "deepeel: unknown option %s\n", a); rc = 2; }
        }
    }
    if (rc) return rc;
    const char *hint = argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text");
    // the page store lives beside the frontier, so a state directory is settled before the machine exists
    static char state[1100], cards[1200];
    if (!kcfg.state_dir && (kcfg.unbounded || kcfg.resume || kcfg.campaign)) {
        if (snprintf(state, sizeof state, "%s.state", hint ? hint : "deepeel-unbounded") >= (int)sizeof state) return 2;
        kcfg.state_dir = state;
    }
    o.state_dir = kcfg.state_dir;
    o.irq_cap = kcfg.unbounded ? 0 : irq_cap;
    const char *base = strrchr(argv[3], '/'); base = base ? base + 1 : argv[3];
    if (!getenv("M0_GP32_CARDS")) {   // where a package's card resources are unpacked
        if (kcfg.state_dir) { mkdir(kcfg.state_dir, 0777); snprintf(cards, sizeof cards, "%s/cards", kcfg.state_dir); }
        else snprintf(cards, sizeof cards, "%s.cards", base);
        mkdir(cards, 0777);
        setenv("M0_GP32_CARDS", cards, 1);
    }
    DpMachine *km = dp_machine_gp32(&o);
    if (!km) return 1;
    size_t size = 0;
    const uint8_t *image = dp_gp32_image(km, &size);
    dp_gp32_report(km, stderr);
    char ip[1200];
    if (!image_out && code) { snprintf(ip, sizeof ip, "%s.image.bin", code); image_out = ip; }
    if (image_out) {
        FILE *f = fopen(image_out, "wb");
        if (!f || fwrite(image, 1, size, f) != size) fprintf(stderr, "deepeel: cannot write %s\n", image_out);
        if (f) fclose(f);
    }
    DpMusicKernelSeeds mks = {0}; DpSeedSet kseeds = {0};
    kcfg.rom_image = image; kcfg.rom_image_size = size;
    if ((km->attach && !km->attach(km)) || seedset_build(&kcfg, &mks, entry, NULL, ne, 0, 0, &kseeds)) { km->close(km); return 1; }
    DpCoreResult kr;
    if (kwatch) dp_fbwatch_start("deepeel gp32 watch");
    rc = dp_core_explore_cli(km, size, &kcfg, &kr, hint) ? 0 : 1;
    if (kwatch) dp_fbwatch_stop();
    if (kdump && dp_fb_dump_ppm(kdump)) fprintf(stderr, "deepeel: no frame to dump\n");
    if (!rc) {
        size_t tl = 0;
        for (; base[tl] && base[tl] != '.' && tl + 1 < sizeof kr.rom_title; tl++) kr.rom_title[tl] = base[tl];
        kr.rom_title[tl] = 0;
        dp_core_report(stdout, "gp32", &kr); core_outputs(argc, argv, "gp32", argv[3], km, &kr);
        if (code) gp32_write_code(code, image, size, dp_gp32_bios_offset(km), &kr);
        dp_gp32_report(km, stdout);
        if (kr.reg_reads && kr.reg_writes) dp_gp32_report_refs(km, stdout, kr.reg_reads, kr.reg_writes);
    }
    dp_core_result_free(&kr);
    km->close(km);
    seedset_free(&kseeds);
    return rc;
}

// deepeel ws explore ROM [options]: the WonderSwan/WonderSwan Color through
// the m0boy runtime (V30MZ, a flat 20-bit bus).  The machine boots directly
// into the cartridge's reset flow, so the default root is the reset PC;
// --entry adds 20-bit linear roots.  `deepeel ws dis ROM ADDR [N]`
// disassembles from an image offset (the cov convention, linear=1).
static uint32_t dos_sample_number(const char *text) {
    char *end;
    unsigned long long value = strtoull(text, &end, 10);
    return *text && !*end && value <= UINT32_MAX ? (uint32_t)value : 0;
}

static int dos_capture(DpMachine *m, int argc, char **argv) {
    if (argc != 7) return 2;
    uint32_t first = dos_sample_number(argv[5]), last = dos_sample_number(argv[6]);
    const char *sampling = getenv("DEEPEEL_DSY_STRIDE");
    uint32_t stride = sampling ? dos_sample_number(sampling) : 1;
    if (!first || last < first || !stride) return 2;
    DpDsyWriter writer;
    if (!dp_dsy_open_capture(&writer, argv[4], 1)) return 1;
    uint64_t step = 0;
    int ok = 1;
    while (step < last && m->run(m)) {
        ++step;
        if (step >= first && (step == last || (step - first) % stride == 0)) {
            if (!dp_dsy_capture(&writer, m, (uint32_t)step)) { ok = 0; break; }
        }
    }
    if (step < last) {
        dp_dos_stop_report(m);
        fprintf(stderr, "deepeel: dos: captured %llu of %u requested steps\n",
                (unsigned long long)step, last);
    }
    ok = dp_dsy_flush(&writer) && ok && step == last;
    dp_dsy_close(&writer);
    return ok ? 0 : 1;
}

static int dos_before_step(void *user, DpMachine *m, uint32_t pc) {
    (void)user;
    (void)pc;
    return dp_dos_can_step(m);
}

static int cmd_dos(int argc, char **argv) {
    int hle = argc >= 3 && !strcmp(argv[2], "explore-hle");
    if (argc < 4 || (!hle && strcmp(argv[2], "explore") && strcmp(argv[2], "capture"))) {
        fprintf(stderr, "usage: deepeel dos explore|explore-hle PROGRAM [options] | dos capture PROGRAM OUT.dsy FIRST LAST\n");
        return 2;
    }
    size_t size = 0;
    uint8_t *image = nes_read_file(argv[3], &size);
    const char *ext = strrchr(argv[3], '.');
    const char *name = strrchr(argv[3], '/');
    name = name ? name + 1 : argv[3];
    size_t dir_len = (size_t)(name - argv[3]);
    char *extender = hle ? NULL : malloc(dir_len + sizeof "DOS4GW.EXE");
    size_t extender_size = 0;
    uint8_t *extender_image = NULL;
    if (extender) {
        memcpy(extender, argv[3], dir_len);
        memcpy(extender + dir_len, "DOS4GW.EXE", sizeof "DOS4GW.EXE");
        struct stat st;
        if (!stat(extender, &st) && S_ISREG(st.st_mode) && st.st_size <= 0x100000)
            extender_image = nes_read_file(extender, &extender_size);
        free(extender);
    }
    DpMachine *m = NULL;
    if (image)
        m = hle ? dp_machine_dos_hle(image, size, argv[3])
                : dp_machine_dos(image, size, ext && !strcasecmp(ext, ".com"), name, extender_image, extender_size);
    free(extender_image);
    if (!m) {
        fprintf(stderr, "deepeel: dos: cannot load %s image %s\n", hle ? "DOS LE" : "DOS MZ/COM", argv[3]);
        free(image);
        return 1;
    }
    int rc = 0;
    if (!strcmp(argv[2], "capture")) rc = dos_capture(m, argc, argv);
    else {
        DpCoreConfig cfg;
        dp_core_config_default(&cfg);
        static const DpPlatformHooks hooks = { .before_step = dos_before_step };
        cfg.hooks = &hooks;
        cfg.rom_image = image;
        cfg.rom_image_size = size;
        cfg.no_closure = cfg.no_spec = cfg.no_infer = 1;
        cfg.snap_cov = argv_cov(argc, argv);
        for (int i = 4; i < argc; ++i) {
            const char *a = argv[i];
            int common = !strncmp(a, "--dsy", 5) ? 0 : dp_core_parse_option(&cfg, argc, argv, i);
            if (common) { i += common - 1; continue; }
            if (i + 1 == argc) { rc = 2; break; }
            if (!strncmp(a, "--dsy", 5) ? 0 : explore_common_option(&cfg, argc, argv, &i, NULL, NULL)) continue;
            if (!strcmp(a, "--max-steps")) cfg.max_path_steps = strtoul(argv[++i], NULL, 0);
            else if (!strcmp(a, "--stall-time")) cfg.stall_secs = strtoul(argv[++i], NULL, 0);
            else if (!strcmp(a, "--text") || !strcmp(a, "--summary") ||
                     !strcmp(a, "--map") || !strcmp(a, "--cov")) ++i;
            else { rc = 2; break; }
        }
        if (rc) fprintf(stderr, "deepeel: dos: invalid exploration option\n");
        else {
            DpCoreResult result;
            if (dp_core_explore_cli(m, size, &cfg, &result, argv_opt(argc, argv, "--summary"))) {
                dp_core_report(stdout, m->name, &result);
                core_outputs(argc, argv, m->name, argv[3], m, &result);
                dp_dos_stop_report(m);
            } else rc = 1;
            dp_core_result_free(&result);
        }
    }
    m->close(m);
    free(image);
    return rc;
}

static int cmd_ws(int argc, char **argv) {
    if (argc < 4) return usage(), 2;
    int rc = 0;
    size_t size = 0;
    uint8_t *data = nes_read_file(argv[3], &size);
    if (!data) { fprintf(stderr, "deepeel: cannot read %s\n", argv[3]); return 1; }
    if (!strcmp(argv[2], "dis")) {
        if (argc < 5) { free(data); return usage(), 2; }
        uint32_t off = (uint32_t)strtoul(argv[4], NULL, 16);
        int n = argc > 5 ? atoi(argv[5]) : 16;
        for (int i = 0; i < n && off < size; i++) {
            char text[64];
            int len = dp_v30mz_disasm(data + off, (unsigned)(size - off), off, text, sizeof text);
            printf("%06X  %s\n", off, len ? text : "(bad)");
            off += (uint32_t)(len ? len : 1);
        }
    } else if (!strcmp(argv[2], "explore")) {
        DpCoreConfig kcfg; dp_core_config_default(&kcfg);
        kcfg.hooks = dp_machine_ws_hooks();
        kcfg.snap_cov = argv_cov(argc, argv);
        uint32_t entry[16]; size_t ne = 0;
        int kwatch = 0; const char *ktas = NULL; int tas_any_rom = 0;
        for (int i = 4; i < argc && !rc; i++) {
            if (!strcmp(argv[i], "--tas") && i + 1 < argc) { ktas = argv[++i]; continue; }
            if (!strcmp(argv[i], "--tas-any-rom")) { tas_any_rom = 1; continue; }
            if (!strcmp(argv[i], "--entry") && i + 1 < argc) {
                if (ne >= 16) { fprintf(stderr, "deepeel: at most 16 --entry\n"); rc = 2; break; }
                entry[ne++] = (uint32_t)strtoul(argv[++i], NULL, 0); continue;
            }
            int used = dp_core_parse_option(&kcfg, argc, argv, i);
            if (used) { i += used - 1; continue; }
            if (explore_common_option(&kcfg, argc, argv, &i, &kwatch, NULL)) continue;
            if (!strcmp(argv[i], "--text") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--map") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--summary") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--cov") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--rtcode") && i + 1 < argc) ++i;
            else if (!strcmp(argv[i], "--mapwin") && i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '8') ++i;
            else if (!strcmp(argv[i], "--mapwin")) {}
            else { fprintf(stderr, "deepeel: unknown option %s\n", argv[i]); rc = 2; }
        }
        DpMachine *km = rc ? NULL : dp_machine_ws();
        if (km) dp_machine_ws_source(km, data, size);
        if (ktas && !rc) {   // the BizHawk WonderSwan pad (X1-X4 Y1-Y4 A B Start)
            DpBzMovie bz; memset(&bz, 0, sizeof bz);
            size_t rn = 0; uint8_t *rd = nes_read_file(ktas, &rn);
            char terr[160] = "";
            if (!rd || !dp_bz_load(rd, rn, &bz, terr, sizeof terr)) {
                fprintf(stderr, "deepeel: --tas: %s\n", terr[0] ? terr : "cannot read the movie");
                free(rd); rc = 1;
            } else if (strcasecmp(bz.platform, "WS") && strcasecmp(bz.platform, "WSWAN")) {
                fprintf(stderr, "deepeel: --tas: movie platform %s, not WS\n", bz.platform);
                dp_bz_free(&bz); free(rd); rc = 1;
            } else {
                // the standard WonderSwan pad: X1 left, X3 right, Y1 up, Y3 down
                // (BizHawk names the columns "P1 X1", "P1 Y1", ... on the WSWAN core)
                #define BZ_WS_KEY(k) (dp_bz_find(&bz, k) >= 0 ? dp_bz_find(&bz, k) : dp_bz_find(&bz, "P1 " k))
                int up = BZ_WS_KEY("Y1"), dn = BZ_WS_KEY("Y3"),
                    lf = BZ_WS_KEY("X1"), rt = BZ_WS_KEY("X3"),
                    a = BZ_WS_KEY("A"), b = BZ_WS_KEY("B"), st = BZ_WS_KEY("Start");
                if (up < 0) up = dp_bz_find(&bz, "Up");
                if (dn < 0) dn = dp_bz_find(&bz, "Down");
                if (lf < 0) lf = dp_bz_find(&bz, "Left");
                if (rt < 0) rt = dp_bz_find(&bz, "Right");
                if (up < 0 || dn < 0 || lf < 0 || rt < 0 || a < 0 || b < 0 || st < 0) {
                    fprintf(stderr, "deepeel: --tas: movie LogKey lacks a WonderSwan pad column\n");
                    dp_bz_free(&bz); free(rd); rc = 1;
                } else {
                    uint8_t sha[20]; char hex[41];
                    dp_sha1(data, size, sha);
                    for (int i = 0; i < 20; i++) snprintf(hex + i * 2, 3, "%02X", sha[i]);
                    if (strcasecmp(hex, bz.sha1) && !tas_any_rom) {
                        fprintf(stderr, "deepeel: TAS %s refused: recorded on another ROM (movie %s, file %s); --tas-any-rom forces it\n", ktas, bz.sha1, hex);
                        dp_bz_free(&bz); free(rd); rc = 1;
                    } else {
                        if (!strcasecmp(hex, bz.sha1)) fprintf(stderr, "deepeel: TAS %s: ROM identity verified (%s)\n", ktas, bz.sha1);
                        uint32_t *kmasks = malloc((bz.nframes ? bz.nframes : 1) * sizeof *kmasks);
                        if (!kmasks) rc = 1;
                        else {
                            for (uint32_t f = 0; f < bz.nframes; f++) {
                                uint32_t k = 0;
                                if (dp_bz_held(&bz, f, up)) k |= DP_IN_UP;
                                if (dp_bz_held(&bz, f, dn)) k |= DP_IN_DOWN;
                                if (dp_bz_held(&bz, f, lf)) k |= DP_IN_LEFT;
                                if (dp_bz_held(&bz, f, rt)) k |= DP_IN_RIGHT;
                                if (dp_bz_held(&bz, f, a)) k |= DP_IN_B1;
                                if (dp_bz_held(&bz, f, b)) k |= DP_IN_B2;
                                if (dp_bz_held(&bz, f, st)) k |= DP_IN_START;
                                kmasks[f] = k;
                            }
                            kcfg.tas_masks32 = kmasks;
                            kcfg.tas_frames = bz.nframes;
                            kcfg.dsy_rom = argv[3]; kcfg.dsy_movie = ktas;
                        }
                        dp_bz_free(&bz); free(rd);
                    }
                }
            }
        }
        if (km && km->attach && !km->attach(km)) { km->close(km); km = NULL; }
        kcfg.rom_image = data; kcfg.rom_image_size = size;
        DpMusicKernelSeeds mks = {0}; DpSeedSet kseeds = {0};
        if (!rc && (!km || seedset_build(&kcfg, &mks, entry, NULL, ne, 0, 0, &kseeds))) {
            fprintf(stderr, "deepeel: ws: cannot open the ROM\n");
            if (km) km->close(km);
            km = NULL; rc = 1;
        }
        if (km) {
            DpCoreResult kr;
            if (kwatch) dp_fbwatch_start("deepeel ws watch");
            rc = dp_core_explore_cli(km, size, &kcfg, &kr, argv_opt(argc, argv, "--summary") ? argv_opt(argc, argv, "--summary") : argv_opt(argc, argv, "--text")) ? 0 : 1;
            if (kwatch) dp_fbwatch_stop();
            if (!rc) {
                dp_core_report(stdout, "ws", &kr);
                core_outputs(argc, argv, "ws", argv[3], km, &kr);
            }
            dp_core_result_free(&kr);
            km->close(km);
            seedset_free(&kseeds);
        }
    } else rc = (usage(), 2);
    free(data);
    return rc;
}


// deepeel tas info MOVIE | deepeel tas diff A B : generic BizHawk movie reader (any core)
static int bz_open(const char *path, DpBzMovie *m) {
    size_t n = 0;
    uint8_t *d = nes_read_file(path, &n);
    char err[160] = "";
    if (!d) { fprintf(stderr, "deepeel: cannot read %s\n", path); return 0; }
    int ok = dp_bz_load(d, n, m, err, sizeof err);
    free(d);
    if (!ok) fprintf(stderr, "deepeel: %s: %s\n", path, err);
    return ok;
}
// deepeel desync A.dsy B.dsy [--window N] [--offset-a N] [--offset-b N] [--show K] [--search N] [--ignore block:lo-hi]... [--ring DIR]
// --search N: B may drift by up to N frames (a real BIOS boots in more frames than the HLE hand-off, so the TAS
// inputs land 240 frames apart on Clockwork Knight): the offset is searched at the first frame and re-searched
// whenever a compared frame differs by more than a few thousand bytes, each adoption being reported
// compares two per-frame state streams (src/core/desync.h) and reports the first divergence with the last N frames
static int cmd_desync(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[2], "pack")) {   // deepeel desync pack IN OUT [--snap N] [--aligned]: rewrite any DSY in the standard layout
        const char *in = NULL, *out = NULL; unsigned snap = dp_dsy_env_interval(); int aligned = -1;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--snap") && i + 1 < argc) snap = (unsigned)strtoul(argv[++i], NULL, 10);
            else if (!strcmp(argv[i], "--aligned")) aligned = 1;
            else if (!in) in = argv[i]; else if (!out) out = argv[i];
            else { fprintf(stderr, "deepeel desync pack: unexpected %s\n", argv[i]); return 2; }
        }
        if (!in || !out) { fprintf(stderr, "usage: deepeel desync pack IN OUT [--snap N] [--aligned]\n"); return 2; }
        DsyReader r; if (!dsy_open(&r, in, 0)) return 1;
        r.allow_empty = 1;
        if (aligned < 0) aligned = r.magic == '2' || (r.magic == '3' && r.aligned);
        DpDsyWriter w; if (!dp_dsy_open_ex(&w, out, aligned, snap)) { dsy_close(&r); fprintf(stderr, "deepeel desync pack: cannot create %s\n", out); return 1; }
        DsyRec rec; unsigned long n = 0; int rc;
        while ((rc = dsy_next(&r, &rec)) > 0) {
            const char *nm[64]; const uint8_t *dt[64]; uint32_t ln[64]; unsigned k = rec.n < 64 ? rec.n : 64;
            for (unsigned q = 0; q < k; q++) { nm[q] = rec.b[q].name; dt[q] = rec.b[q].d; ln[q] = rec.b[q].len; }
            dp_dsy_frame(&w, rec.frame, k, nm, dt, ln); dsy_rec_free(&rec); n++;
        }
        dp_dsy_close(&w); dsy_close(&r);
        if (rc < 0) { fprintf(stderr, "deepeel desync pack: %s is damaged\n", in); return 1; }
        printf("packed %lu records -> %s (snapshot every %u)\n", n, out, snap); return 0;
    }
    if (argc >= 6 && !strcmp(argv[2], "image")) {   // desync image A.dsy3 FRAME OUT.ppm [--width W --height H]: one frame's "image" block as PPM
        // FRAME may be a range FIRST-LAST[:STEP]; OUT.ppm then holds a %u that receives the frame number
        char *dash = strchr(argv[4], '-');
        const uint32_t want = (uint32_t)strtoul(argv[4], NULL, 10);
        const uint32_t last = dash ? (uint32_t)strtoul(dash + 1, NULL, 10) : want;
        const char *colon = dash ? strchr(dash, ':') : NULL;
        const uint32_t step = colon ? (uint32_t)strtoul(colon + 1, NULL, 10) : 1;
        unsigned w = 320, h = 224;
        for (int i = 6; i + 1 < argc; i += 2) { if (!strcmp(argv[i], "--width")) w = (unsigned)atoi(argv[i + 1]); else if (!strcmp(argv[i], "--height")) h = (unsigned)atoi(argv[i + 1]); }
        DsyReader r; if (!dsy_open(&r, argv[3], 0)) return 1;
        r.allow_empty = 1;
        DsyRec rec; int rc, found = 0;
        const int ranged = dash != NULL;
        while ((ranged || !found) && (rc = dsy_next(&r, &rec)) > 0) {
            if (rec.frame >= want && rec.frame <= last && (rec.frame - want) % (step ? step : 1) == 0)
                for (unsigned q = 0; q < rec.n; q++)
                    if (!strcmp(rec.b[q].name, "image") && rec.b[q].len >= w * h * 3) {
                        char name[512];
                        if (ranged) snprintf(name, sizeof name, argv[5], rec.frame);   // the user's OUT pattern holds one %u
                        else snprintf(name, sizeof name, "%s", argv[5]);
                        FILE *o = fopen(name, "wb");
                        if (o) { fprintf(o, "P6\n%u %u\n255\n", w, h); fwrite(rec.b[q].d, 1, (size_t)w * h * 3, o); fclose(o); found = 1; }
                    }
            const int done = rec.frame >= last;
            dsy_rec_free(&rec);
            if (done) break;
        }
        dsy_close(&r);
        if (!found) { fprintf(stderr, "deepeel desync image: no image block at frame %u in %s\n", want, argv[3]); return 1; }
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[2], "inspect")) {
        int start = 3, json = 0, sampled = 0, domain_count = 0, sustain = 0;
        unsigned nign = 0; DpDsyIgnore ign[32];
        char *domains[32]; const char *platform = NULL;
        while (start < argc) {
            if (!strcmp(argv[start], "--json")) {
                json = 1;
                start++;
            } else if (!strcmp(argv[start], "--platform") && start + 1 < argc) {
                platform = argv[start + 1];
                start += 2;
            } else if (!strcmp(argv[start], "--sampled")) {
                sampled = 1;
                start++;
            } else if (!strcmp(argv[start], "--sustain") && start + 1 < argc) {
                sustain = atoi(argv[start + 1]);
                start += 2;
            } else if (!strcmp(argv[start], "--ignore") && start + 1 < argc && nign < 32) {
                char *spec = argv[start + 1], *colon = strchr(spec, ':'), *dash = colon ? strchr(colon, '-') : NULL;
                if (!dash || colon - spec >= (long)sizeof ign[0].block) { fprintf(stderr, "desync inspect: --ignore DOMAIN:LO-HI\n"); return 2; }
                memset(&ign[nign], 0, sizeof ign[nign]);
                memcpy(ign[nign].block, spec, (size_t)(colon - spec));
                ign[nign].lo = (uint32_t)strtoul(colon + 1, NULL, 0); ign[nign].hi = (uint32_t)strtoul(dash + 1, NULL, 0); nign++;
                start += 2;
            } else if (!strcmp(argv[start], "--domain") && start + 1 < argc && domain_count < 32 &&
                       argv[start + 1][0] && strlen(argv[start + 1]) < 24 &&
                       strspn(argv[start + 1], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ==
                       strlen(argv[start + 1])) {
                domains[domain_count++] = argv[start + 1];
                start += 2;
            } else break;
        }
        if (argc - start < 2 || argv[start][0] == '-') {
            fprintf(stderr, "usage: deepeel desync inspect [--json] [--sampled] [--sustain N] [--platform NAME] [--ignore DOMAIN:LO-HI]... [--domain NAME]... baseline.dsy candidate.dsy...\n");
            return 2;
        }
        return dp_dsy_inspect_ex(argc - start, argv + start, stdout, json, domain_count, domains, sampled, ign, nign, sustain, platform);
    }
    if (argc < 4) { fprintf(stderr, "usage: deepeel desync A.dsy B.dsy [--domain NAME] [--live-b] [--from FRAME] [--window N] [--offset-a N] [--offset-b N] [--show K] [--ranges] [--baseline] [--search N] [--tolerance N] [--ignore block:lo-hi] [--ring DIR]\n"); return 2; }
    DpDsyOptions o; DpDsyIgnore ign[32]; const char *selected[32];
    memset(&o, 0, sizeof o);
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--window") && i + 1 < argc) o.window = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) o.from = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--offset-a") && i + 1 < argc) o.offset_a = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--offset-b") && i + 1 < argc) o.offset_b = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) o.search = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--tolerance") && i + 1 < argc) o.tolerance = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--show") && i + 1 < argc) o.show = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ring") && i + 1 < argc) o.ring_dir = argv[++i];
        else if (!strcmp(argv[i], "--ranges")) o.ranges = 1;
        else if (!strcmp(argv[i], "--live-b")) o.live_b = 1;
        else if (!strcmp(argv[i], "--domain") && i + 1 < argc && o.domain_count < 32)
            selected[o.domain_count++] = argv[++i];
        else if (!strcmp(argv[i], "--baseline")) o.baseline = 1;
        else if (!strcmp(argv[i], "--ignore") && i + 1 < argc && o.nignore < 32) {
            char *a = argv[++i], *c = strchr(a, ':');
            DpDsyIgnore *g = &ign[o.nignore];
            if (!c) { fprintf(stderr, "--ignore wants block:lo-hi (hex)\n"); return 2; }
            snprintf(g->block, sizeof g->block, "%.*s", (int)(c - a), a);
            g->lo = (uint32_t)strtoul(c + 1, &c, 16);
            g->hi = *c == '-' ? (uint32_t)strtoul(c + 1, NULL, 16) : g->lo;
            o.nignore++;
        } else { fprintf(stderr, "desync: unknown option %s\n", argv[i]); return 2; }
    }
    o.ignore = ign;
    o.domains = o.domain_count ? selected : NULL;
    uint32_t n = 0;
    int rc = dp_dsy_compare(argv[2], argv[3], &o, stdout, &n);
    return rc < 0 ? 2 : rc;
}

static int cmd_tas(int argc, char **argv) {
    if (argc >= 4 && !strcmp(argv[2], "info")) {
        DpBzMovie m;
        if (!bz_open(argv[3], &m)) return 1;
        dp_bz_describe(&m, stdout);
        dp_bz_free(&m);
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[2], "diff")) {
        DpBzMovie a, b;
        if (!bz_open(argv[3], &a)) return 1;
        if (!bz_open(argv[4], &b)) { dp_bz_free(&a); return 1; }
        unsigned oa = 0, ob = 0;
        long f = dp_bz_diff(&a, &b, &oa, &ob);
        printf("A: %s %s %u frames; B: %s %s %u frames\n", a.platform, a.core, a.nframes, b.platform, b.core, b.nframes);
        printf("columns only in A: %u, only in B: %u\n", oa, ob);
        if (f < 0) printf("inputs identical over %u common frames\n", a.nframes < b.nframes ? a.nframes : b.nframes);
        else printf("first differing frame: %ld\n", f);
        dp_bz_free(&a); dp_bz_free(&b);
        return f < 0 ? 0 : 3;
    }
    fprintf(stderr, "usage: deepeel tas info MOVIE | deepeel tas diff MOVIE_A MOVIE_B\n");
    return 2;
}

int dp_tasfetch_command(int argc, char **argv);
int dp_tasdb_command(int argc, char **argv);
int dp_live_command(int argc, char **argv);  // src/gui/liveview.c: the supervisor screen of --live-frame children

static void kmapwin_cb(void *u, const DpCoreResult *r) { dp_kmapwin_start(r, "deepeel ROM map", (int)(intptr_t)u); }
// ---- `deepeel ROM [options]`: the zero-argument entry -------------------------------------------------
// The platform comes from the file (extension, then header), the outputs go to a dedicated directory
// (<rom stem>.deepeel/ unless --out DIR), a saved analysis there is resumed on its own, and the
// worker count and queue size follow the free RAM.  Any explicit option still wins (it comes last).
typedef enum { AR_NONE, AR_GB, AR_NES, AR_PCE, AR_MD, AR_SMS, AR_GG, AR_SG, AR_MSX, AR_NGP, AR_WS, AR_GP32, AR_SNES, AR_DOS, AR_SATURN, AR_NEOGEO } ArSystem;

static const char *const ar_names[] = { "", "gb", "nes", "pce", "md", "sms", "gg", "sg", "msx", "ngp", "ws", "gp32", "snes", "dos", "saturn", "neogeo" };

static ArSystem ar_detect(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return AR_NONE;
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode)) { fclose(f); return AR_NONE; }
    uint8_t h[0x8000 + 16]; size_t n = fread(h, 1, sizeof h, f); fclose(f);
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    char ext[8] = ""; if (dot && (!slash || dot > slash) && strlen(dot) < sizeof ext) for (size_t i = 0; dot[i]; i++) ext[i] = (char)tolower((unsigned char)dot[i]);
    if (!strcmp(ext, ".zip")) return ng_cart_verify(path) ? AR_NEOGEO : AR_NONE;
    if (n >= 4 && !memcmp(h, "NES\x1a", 4)) return AR_NES;
    if (!strcmp(ext, ".sfc") || !strcmp(ext, ".smc")) return AR_SNES;
    if (!strcmp(ext, ".cue") || !strcmp(ext, ".mds") || !strcmp(ext, ".mdf") || !strcmp(ext, ".ccd")) return AR_SATURN;   // disc images: the Saturn explorer (other disc systems have none yet)
    if (!strcmp(ext, ".com") || (n >= 2 && !memcmp(h, "MZ", 2))) return AR_DOS;
    if (!strcmp(ext, ".nes")) return AR_NES;
    if (!strcmp(ext, ".fxe") || !strcmp(ext, ".gxb") || !strcmp(ext, ".zpk")) return AR_GP32;
    if (!strcmp(ext, ".gb") || !strcmp(ext, ".gbc")) return AR_GB;
    if (!strcmp(ext, ".pce") || !strcmp(ext, ".pcecd")) return AR_PCE;
    if (!strcmp(ext, ".gg")) return AR_GG;
    if (!strcmp(ext, ".sms")) return AR_SMS;
    if (!strcmp(ext, ".sg") || !strcmp(ext, ".sc")) return AR_SG;
    if (!strcmp(ext, ".mx1") || !strcmp(ext, ".mx2")) return AR_MSX;
    if (!strcmp(ext, ".md") || !strcmp(ext, ".gen") || !strcmp(ext, ".smd")) return AR_MD;
    if (!strcmp(ext, ".ngp") || !strcmp(ext, ".ngc") || !strcmp(ext, ".ngd")) return AR_NGP;
    if (!strcmp(ext, ".ws") || !strcmp(ext, ".wsc")) return AR_WS;
    // the Neo Geo Pocket header: the 24-bit entry at 0x1C lands in the cartridge
    // windows and the colour-mode byte at 0x23 is 0x00 (mono) or 0x10 (colour);
    // some dumps carry 256 padding bytes, the header then sits at 0x20100
    for (int hv = 0; hv < 2; hv++) {
        size_t ho = hv ? 0x20100u : 0;
        if (n < ho + 0x30) break;
        uint32_t pc = h[ho + 0x1C] | ((uint32_t)h[ho + 0x1D] << 8) | ((uint32_t)h[ho + 0x1E] << 16);
        uint8_t mode = h[ho + 0x23];
        if (pc >= 0x200000u && pc < 0xA00000u && (mode == 0x00 || mode == 0x10)) return AR_NGP;
    }
    if (n >= 0x108 && !memcmp(h + 0x100, "SEGA", 4)) return AR_MD;                       // Mega Drive header
    if (n >= 0x108 && !memcmp(h + 0x104, "\xCE\xED\x66\x66", 4)) return AR_GB;            // Nintendo logo
    static const size_t tmr[3] = { 0x7FF0, 0x3FF0, 0x1FF0 };                              // Master System / Game Gear "TMR SEGA"
    for (int i = 0; i < 3; i++)
        if (n >= tmr[i] + 16 && !memcmp(h + tmr[i], "TMR SEGA", 8)) return (h[tmr[i] + 15] >> 4) >= 5 ? AR_GG : AR_SMS;
    if (n >= 2 && h[0] == 'A' && h[1] == 'B') return AR_MSX;                              // MSX cartridge header
    return AR_NONE;
}

static int ar_has(int argc, char **argv, const char *opt) {
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], opt)) return 1;
    return 0;
}

static int ar_is_subcommand(const char *a) {
    static const char *const names[] = { "frontier", "tasfetch", "tasdb", "compat", "lr", "bh", "md", "nes", "pce", "ngp", "ws", "gp32", "saturn", "neogeo", "snes", "dos", "z80", "explore", "mapx", "maprender", "covmap", "tas", "desync", "live", "map", "regs", "dis", NULL };
    for (int i = 0; names[i]; i++) if (!strcmp(a, names[i])) return 1;
    return 0;
}

static int auto_explore(int argc, char **argv, ArSystem sys) {
    const char *const *names = ar_names;
    const char *rom = argv[1];
    char stem[256] = "rom"; { const char *b = strrchr(rom, '/'); b = b ? b + 1 : rom; snprintf(stem, sizeof stem, "%s", b); char *d = strrchr(stem, '.'); if (d && d != stem) *d = 0; }
    char outdir[1024]; snprintf(outdir, sizeof outdir, "%s.deepeel", stem);
    const char *user[512]; int nu = 0;
    for (int i = 2; i < argc && nu < 500; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) { snprintf(outdir, sizeof outdir, "%s", argv[++i]); continue; }
        user[nu++] = argv[i];
    }
    for (char *p = outdir + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(outdir, 0777); *p = '/'; }
    if (mkdir(outdir, 0777) != 0 && errno != EEXIST) { fprintf(stderr, "deepeel: cannot create %s: %s\n", outdir, strerror(errno)); return 1; }
    static char sdir[1100], fmap[1100], ftxt[1100], fsum[1100], fcov[1100], fjobs[16];
    snprintf(sdir, sizeof sdir, "%s/state", outdir);
    snprintf(fmap, sizeof fmap, "%s/%s.map.png", outdir, stem);
    snprintf(ftxt, sizeof ftxt, "%s/%s.txt", outdir, stem);
    snprintf(fsum, sizeof fsum, "%s/%s.json", outdir, stem);
    snprintf(fcov, sizeof fcov, "%s/%s.cov", outdir, stem);
    char probe[1200]; snprintf(probe, sizeof probe, "%s/identity.bin", sdir);
    int gb_replay = sys == AR_GB && ar_has(argc, argv, "--replay-only") && ar_has(argc, argv, "--tas");
    int resume = !gb_replay && access(probe, R_OK) == 0;
    int jobs = gb_replay ? 1 : auto_jobs(); snprintf(fjobs, sizeof fjobs, "%d", jobs);
    const char *av[640]; int n = 0;
    av[n++] = "deepeel";
    { const char *w[3]; int nw = dp_platform_explore_cmd(sys == AR_GB ? "gb" : names[sys], w);
      if (nw) for (int i = 0; i < nw; i++) av[n++] = w[i]; else { av[n++] = names[sys]; av[n++] = "explore"; } }
    av[n++] = rom;
    if (!gb_replay) {
        av[n++] = "--state-dir"; av[n++] = sdir;
        if (resume) av[n++] = "--resume";
    }
    av[n++] = "--jobs"; av[n++] = fjobs;
    av[n++] = "--max-total"; av[n++] = "4611686018427387904";   // no step wall (a huge budget: the sega parser reads 0 as "default"): the run ends on exhaustion, SIGINT, or 15 minutes without a new ROM byte; the queue is bounded by the RAM (dp_mem_budget)
    av[n++] = "--stall-time"; av[n++] = "900";
    av[n++] = "--map"; av[n++] = fmap;
    av[n++] = "--text"; av[n++] = ftxt;
    av[n++] = "--summary"; av[n++] = fsum;
    av[n++] = "--cov"; av[n++] = fcov;
    if (sys == AR_GB) { static char frt[1100]; snprintf(frt, sizeof frt, "%s/%s.rtcode", outdir, stem); av[n++] = "--rtcode"; av[n++] = frt; }
    if (sys == AR_GP32) { static char fcode[1100]; snprintf(fcode, sizeof fcode, "%s/%s.code", outdir, stem); av[n++] = "--code"; av[n++] = fcode; av[n++] = "--random"; av[n++] = "64"; }   // 64: every distinct pad sequence the kernel can seed
    for (int i = 0; i < nu; i++) av[n++] = user[i];
    av[n] = NULL;
    fprintf(stderr, "deepeel: %s -> %s, outputs in %s/, %s, %d worker(s)\n", rom, names[sys], outdir, resume ? "resuming the saved analysis" : "fresh analysis", jobs);
    switch (sys) {
        case AR_GB:  return cmd_explore(n, (char **)av);
        case AR_NES: return cmd_nes(n, (char **)av);
        case AR_PCE: return cmd_pce(n, (char **)av);
        case AR_MD:  return cmd_md(n, (char **)av);
        case AR_NEOGEO: return cmd_neogeo(n, (char **)av);
        case AR_NGP: return cmd_ngp(n, (char **)av);
        case AR_WS: return cmd_ws(n, (char **)av);
        case AR_DOS: return cmd_dos(n, (char **)av);
        case AR_GP32: return cmd_gp32(n, (char **)av);
        case AR_SNES: return cmd_snes(n, (char **)av);
        default:     return dp_sega_explore_command(n, (char **)av);
    }
}

static DpAfterCampaign g_after_campaign;
void deepeel_after_campaign(DpAfterCampaign fn) { g_after_campaign = fn; }

int deepeel_main(int argc, char **argv) {   // the library entry point; src/deepeel_cli.c is the executable's main
#ifdef __GLIBC__
    // machine states are 100+ KiB buffers allocated and freed at every conditional step: keep them in the heap (the default mmap threshold would map and zero fresh pages each time)
    mallopt(M_MMAP_THRESHOLD, 1 << 20); mallopt(M_TRIM_THRESHOLD, 16 << 20); mallopt(M_ARENA_MAX, 4);
#endif
    if (argc < 2) return usage(), 2;
    for (int i = 2; i < argc; i++)   // --mapwin [SCALE]: the kernel's live ROM map, for every platform (the legacy GB explorer keeps its own)
        if (!strcmp(argv[i], "--mapwin")) {
            int sc = i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '8' ? atoi(argv[i + 1]) : 0;
            dp_core_live_default(kmapwin_cb, (void *)(intptr_t)sc);
            dp_core_live_release(dp_kmapwin_release);
            atexit(dp_kmapwin_stop);
            break;
        }
    // `deepeel <platform words> ROM` with nothing but campaign options is the same campaign as `deepeel ROM`: one discovery window, one
    // option set, whatever the platform (a child of the campaign always carries kernel options such as --jobs, so it never lands here)
    char **cargv = NULL;
    for (size_t pi = 0; pi < dp_platform_count() && !cargv; pi++) {
        const DpPlatInfo *pl = dp_platform_at(pi);
        if (!pl->exts) continue;
        int k = 0; while (k < 3 && pl->cli[k]) k++;
        if (!k || argc < k + 2) continue;
        int match = 1;
        for (int w = 0; w < k && match; w++) match = !strcmp(argv[1 + w], pl->cli[w]);
        if (!match || argv[k + 1][0] == '-' || access(argv[k + 1], R_OK)) continue;
        int only = 1;
        for (int i = k + 2; i < argc && only; i++) {
            if (!strcmp(argv[i], "--live-coverage") || !strcmp(argv[i], "--no-build")) continue;
            if ((!strcmp(argv[i], "--time") || !strcmp(argv[i], "--out") || !strcmp(argv[i], "--movie-id") || !strcmp(argv[i], "--movie-file") || !strcmp(argv[i], "--boot-profile") || !strcmp(argv[i], "--snap-target")) && i + 1 < argc) { i++; continue; }
            int co = dp_auto_child_option(argv[i]);
            if (co == 1 || (co == 2 && i + 1 < argc)) { i += co - 1; continue; }
            only = 0;
        }
        if (!only) continue;
        cargv = calloc((size_t)argc + 1, sizeof *cargv);
        cargv[0] = argv[0]; cargv[1] = argv[k + 1];
        for (int i = k + 2; i < argc; i++) cargv[i - k] = argv[i];
        argc -= k; argv = cargv;
    }
    if (!ar_is_subcommand(argv[1]) && argv[1][0] != '-') {   // `deepeel ROM`: explore is the default, the system comes from the file
        ArSystem sys = ar_detect(argv[1]);
        if (sys == AR_NONE) { fprintf(stderr, "deepeel: %s: not a readable ROM, or its system is not recognised (use `deepeel <system> explore ROM`)\n", argv[1]); return 2; }
        // the campaign options only (--live-coverage, --out DIR, --movie-id ID, one overflow dir) keep `deepeel ROM` a campaign
        int live = 0, camp = 1, ndir = 0;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--live-coverage")) live = 1;
            else if (!strcmp(argv[i], "--no-build")) continue;
            else if ((!strcmp(argv[i], "--time") || !strcmp(argv[i], "--out") || !strcmp(argv[i], "--movie-id") || !strcmp(argv[i], "--movie-file") || !strcmp(argv[i], "--boot-profile") || !strcmp(argv[i], "--snap-target")) && i + 1 < argc) { i++; live = 1; }
            else if (dp_auto_child_option(argv[i]) == 1 || (dp_auto_child_option(argv[i]) == 2 && i + 1 < argc)) i += dp_auto_child_option(argv[i]) - 1;
            else if (argv[i][0] != '-' && !ndir++) { }
            else camp = 0;
        }
        if (camp) {
            char exe[1024];
            ssize_t el = readlink("/proc/self/exe", exe, sizeof exe - 1);
            if (el <= 0) snprintf(exe, sizeof exe, "%s", argv[0]); else exe[el] = 0;
            char stem[256];
            const char *base = strrchr(argv[1], '/');
            snprintf(stem, sizeof stem, "%s", base ? base + 1 : argv[1]);
            char *ext = strrchr(stem, '.');
            if (ext && ext != stem) *ext = 0;
            char outdir[1100];
            snprintf(outdir, sizeof outdir, "%s.deepeel", stem);
            const char *overflow = NULL;
            const char *boot_profile = NULL, *target = NULL;
            const char *ids[64];
            size_t nids = 0;
            unsigned time_limit = 0;
            int build = g_after_campaign != NULL;
            for (int i = 2; i < argc; i++) {
                if (!strcmp(argv[i], "--live-coverage")) continue;
                if (!strcmp(argv[i], "--no-build")) { build = 0; continue; }
                if (!strcmp(argv[i], "--time") && i + 1 < argc) { time_limit = (unsigned)strtoul(argv[++i], NULL, 10); continue; }
                if (!strcmp(argv[i], "--snap-target") && i + 1 < argc) { target = argv[++i]; continue; }
                if (!strcmp(argv[i], "--boot-profile") && i + 1 < argc) { boot_profile = argv[++i]; continue; }
                if (!strcmp(argv[i], "--movie-file") && i + 1 < argc) { dp_auto_force_movie(argv[++i]); continue; }
                int co = dp_auto_child_option(argv[i]);
                if (co) { dp_auto_add_child_arg(argv[i]); if (co == 2 && i + 1 < argc) dp_auto_add_child_arg(argv[++i]); continue; }
                if (!strcmp(argv[i], "--out") && i + 1 < argc)
                    snprintf(outdir, sizeof outdir, "%s", argv[++i]);
                else if (!strcmp(argv[i], "--movie-id") && i + 1 < argc && nids < 64)
                    ids[nids++] = argv[++i];
                else if (argv[i][0] != '-' && !overflow) overflow = argv[i];
                else {
                    fprintf(stderr, "usage: deepeel ROM [OVERFLOW_DIR] [--out DIR] [--time SECONDS] [--no-build] [--movie-id NNNM]...\n");
                    return 2;
                }
            }
            if (target) return dp_auto_snapshot_search(outdir, ar_names[sys], target);
            // a campaign that ends in a build cannot wait for exhaustion: 15 minutes without a new byte end it too
            dp_auto_set_limits(time_limit, build && !time_limit ? 900 : 0);
            if (!build) dp_auto_set_scout(NULL);
            const int rc = dp_auto_campaign(exe, ar_names[sys], argv[1], overflow, 0, outdir, stem, ids, nids, boot_profile);
            return rc || !build ? rc : g_after_campaign(argv[1], ar_names[sys], outdir, stem);
        }
        return auto_explore(argc, argv, sys);
    }
    if (!strcmp(argv[1], "frontier") && argc > 3 && !strcmp(argv[2], "stats")) {
        char kp[700]; snprintf(kp, sizeof kp, "%s/frontier.bin", argv[3]);   // kernel frontier (--core --state-dir)
        FILE *kf = fopen(kp, "rb");
        if (kf) {
            uint32_t kh[3];
            if (fread(kh, 4, 3, kf) == 3 && (kh[0] == 0x31524644u || kh[0] == 0x32524644u)) { printf("frontier: %u kernel states pending (%u bytes each)\n", kh[2], kh[1]); fclose(kf); return 0; }
            fclose(kf);
        }
        char p[700], line[400];
        snprintf(p, sizeof p, "%s/frontier/frontier.idx", argv[3]);
        FILE *f = fopen(p, "r");
        if (!f) { printf("frontier: empty (no %s)\n", p); return 0; }
        uint64_t by_reason[16][4] = {{0}}, by_bank[1024] = {0}, total = 0;
        char names[16][24] = {{0}};
        int lots = 0;
        while (fgets(line, sizeof line, f)) {
            char name[96], rs[32];
            unsigned long long off;
            unsigned cnt, t1, t2, t3, rd;
            int bank, sec;
            if (sscanf(line, "lot %95s count=%u off=%llu reason=%31s bank=%d sec=%d t1=%u t2=%u t3=%u read=%u", name,
                       &cnt, &off, rs, &bank, &sec, &t1, &t2, &t3, &rd) != 10) continue;
            lots++;
            uint64_t left = cnt - rd, tn = (uint64_t)t1 + t2 + t3 ? (uint64_t)t1 + t2 + t3 : 1;
            int ri = 0;
            while (ri < 15 && names[ri][0] && strcmp(names[ri], rs)) ri++;
            snprintf(names[ri], sizeof names[ri], "%s", rs);
            // the per-tier split is of the whole lot: scaled to what is still unread
            by_reason[ri][0] += left;
            by_reason[ri][1] += left * t1 / tn;
            by_reason[ri][2] += left * t2 / tn;
            by_reason[ri][3] += left * t3 / tn;
            if (bank >= 0 && bank < 1024) by_bank[bank] += left;
            total += left;
        }
        fclose(f);
        printf("frontier: %d lots, %llu records pending\n", lots, (unsigned long long)total);
        for (int i = 0; i < 16 && names[i][0]; i++)
            printf("  %-11s %8llu   (tier1 %llu, tier2 %llu, tier3 %llu)\n", names[i], (unsigned long long)by_reason[i][0],
                   (unsigned long long)by_reason[i][1], (unsigned long long)by_reason[i][2],
                   (unsigned long long)by_reason[i][3]);
        for (int b = 0; b < 1024; b++)
            if (by_bank[b]) printf("  bank %-4d   %8llu\n", b, (unsigned long long)by_bank[b]);
        snprintf(p, sizeof p, "%s/frontier/seeds.bin", argv[3]);
        struct stat st;
        if (!stat(p, &st)) printf("  held seeds  %8llu\n", (unsigned long long)(st.st_size / 6));
        return 0;
    }
    if (!strcmp(argv[1], "frontier") && argc > 4 && !strcmp(argv[2], "drain")) {
        char kp[700]; snprintf(kp, sizeof kp, "%s/frontier.bin", argv[4]);   // kernel frontier: resume it to the end
        if (!access(kp, R_OK)) {
            char *av[12]; int n = 0;
            av[n++] = argv[0]; av[n++] = (char *)"explore"; av[n++] = argv[3]; av[n++] = (char *)"--core";
            av[n++] = (char *)"--state-dir"; av[n++] = argv[4]; av[n++] = (char *)"--resume"; av[n] = NULL;
            return cmd_explore(n, av);
        }
        // frontier drain <rom> <state-dir> [--tier N] [--time-limit S]: resume the
        // saved continuations only (an explore --resume run on the same state dir)
        char **av = calloc((size_t)argc + 4, sizeof *av);
        int n = 0;
        av[n++] = argv[0]; av[n++] = (char *)"explore"; av[n++] = argv[3];
        av[n++] = (char *)"--state-dir"; av[n++] = argv[4]; av[n++] = (char *)"--resume";
        for (int i = 5; i < argc; i++) av[n++] = argv[i];
        g_drain_only = 1;
        return cmd_explore(n, av);
    }
    if (!strcmp(argv[1], "tasfetch")) return dp_tasfetch_command(argc, argv);
    if (!strcmp(argv[1], "tasdb")) return dp_tasdb_command(argc, argv);
    if (!strcmp(argv[1], "compat")) return dp_compat_command(argc, argv);
    if (!strcmp(argv[1], "lr")) return dp_lr_command(argc, argv);
    if (!strcmp(argv[1], "bh")) return dp_bh_command(argc, argv);
    if (!strcmp(argv[1], "md")) return cmd_md(argc, argv);
    if (!strcmp(argv[1], "nes")) return cmd_nes(argc, argv);
    if (!strcmp(argv[1], "pce")) return cmd_pce(argc, argv);
    if (!strcmp(argv[1], "ngp")) return cmd_ngp(argc, argv);
    if (!strcmp(argv[1], "ws")) return cmd_ws(argc, argv);
    if (!strcmp(argv[1], "dos")) return cmd_dos(argc, argv);
    if (!strcmp(argv[1], "saturn")) return cmd_saturn(argc, argv);
    if (!strcmp(argv[1], "neogeo")) return cmd_neogeo(argc, argv);
    if (!strcmp(argv[1], "gp32")) return cmd_gp32(argc, argv);
    if (!strcmp(argv[1], "snes")) return cmd_snes(argc, argv);
    if (!strcmp(argv[1], "z80") && argc > 2 && !strcmp(argv[2], "explore"))
        return dp_sega_explore_command(argc, argv);
    if (!strcmp(argv[1], "z80")) return dp_z80_command(argc, argv);
    if (!strcmp(argv[1], "explore")) return cmd_explore(argc, argv);
    if (!strcmp(argv[1], "mapx")) return cmd_mapx(argc, argv);
    if (!strcmp(argv[1], "maprender")) return cmd_maprender(argc, argv);
    if (!strcmp(argv[1], "covmap")) return cmd_covmap(argc, argv);
    if (!strcmp(argv[1], "tas")) return cmd_tas(argc, argv);
    if (!strcmp(argv[1], "desync")) return cmd_desync(argc, argv);
    if (!strcmp(argv[1], "live")) return dp_live_command(argc, argv);
    if (!strcmp(argv[1], "map")) return cmd_map(argc, argv);
    if (!strcmp(argv[1], "regs")) return cmd_regs(argc, argv);
    if (!strcmp(argv[1], "dis")) return cmd_dis(argc, argv);
    return usage(), 2;
}
