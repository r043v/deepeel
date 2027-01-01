// cli.c: the `desync` command line: captures in, report out.  Driving emulators (run, watch, *-reference) belongs to the caller.
#include "desync/cli.h"
#include "desync/decode.h"
#include "dsy4/reader.h"
#include "dsy4/select.h"
#include <stdlib.h>
#include <string.h>

int dp_desync_compare_cmd(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "sectors")) {
        unsigned first, last; char extra;
        if ((argc != 6 && !(argc == 8 && !strcmp(argv[6], "--domain") && *argv[7])) ||
            sscanf(argv[4], "%u%c", &first, &extra) != 1 ||
            sscanf(argv[5], "%u%c", &last, &extra) != 1 || first > last) {
            fprintf(stderr, "usage: desync sectors CAPTURE.dsy TRACK.bin FIRST LAST [--domain NAME]\n"); return 2;
        }
        return dp_dsy_sectors(argv[2], argv[3], first, last, argc == 8 ? argv[7] : "wram", stdout);
    }
    if (argc >= 2 && !strcmp(argv[1], "pack")) {   // desync pack IN OUT [--snap N] [--aligned]: re-chunk a DSY4 (snapshot interval, alignment)
        const char *in = NULL, *out = NULL; unsigned snap = dp_dsy_env_interval(); int aligned = -1;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--snap") && i + 1 < argc) snap = (unsigned)strtoul(argv[++i], NULL, 10);
            else if (!strcmp(argv[i], "--aligned")) aligned = 1;
            else if (!in) in = argv[i]; else if (!out) out = argv[i];
            else { fprintf(stderr, "desync pack: unexpected %s\n", argv[i]); return 2; }
        }
        if (!in || !out) { fprintf(stderr, "usage: desync pack IN OUT [--snap N] [--aligned]\n"); return 2; }
        DsyReader r; if (!dsy_open(&r, in, 0)) return 1;
        if (aligned < 0) aligned = r.aligned;
        DpDsyWriter w; if (!dp_dsy_open_ex(&w, out, aligned, snap)) { dsy_close(&r); fprintf(stderr, "desync pack: cannot create %s\n", out); return 1; }
        DsyRec rec; unsigned long n = 0; int rc;
        while ((rc = dsy_next(&r, &rec)) > 0) {
            const char *nm[64]; const uint8_t *dt[64]; uint32_t ln[64]; unsigned k = rec.n < 64 ? rec.n : 64;
            for (unsigned q = 0; q < k; q++) { nm[q] = rec.b[q].name; dt[q] = rec.b[q].d; ln[q] = rec.b[q].len; }
            dp_dsy_frame(&w, rec.frame, k, nm, dt, ln); dsy_rec_free(&rec); n++;
        }
        dp_dsy_close(&w); dsy_close(&r);
        if (rc < 0) { fprintf(stderr, "desync pack: %s is damaged\n", in); return 1; }
        printf("packed %lu records -> %s (snapshot every %u)\n", n, out, snap); return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "image")) {   // desync image A.dsy FRAME OUT.ppm [--width W --height H]: one frame's "image" block as PPM
        // FRAME may be a range FIRST-LAST[:STEP]; OUT.ppm then holds a %u that receives the frame number
        char *dash = strchr(argv[3], '-');
        const uint32_t want = (uint32_t)strtoul(argv[3], NULL, 10);
        const uint32_t last = dash ? (uint32_t)strtoul(dash + 1, NULL, 10) : want;
        const char *colon = dash ? strchr(dash, ':') : NULL;
        const uint32_t step = colon ? (uint32_t)strtoul(colon + 1, NULL, 10) : 1;
        unsigned w = 320, h = 224;
        for (int i = 5; i + 1 < argc; i += 2) { if (!strcmp(argv[i], "--width")) w = (unsigned)atoi(argv[i + 1]); else if (!strcmp(argv[i], "--height")) h = (unsigned)atoi(argv[i + 1]); }
        DsyReader r; if (!dsy_open(&r, argv[2], 0)) return 1;
        DsyRec rec; int rc, found = 0;
        const int ranged = dash != NULL;
        while ((ranged || !found) && (rc = dsy_next(&r, &rec)) > 0) {
            if (rec.frame >= want && rec.frame <= last && (rec.frame - want) % (step ? step : 1) == 0)
                for (unsigned q = 0; q < rec.n; q++)
                    if (!strcmp(rec.b[q].name, "image") && rec.b[q].len >= w * h * 3) {
                        char name[512];
                        if (ranged) snprintf(name, sizeof name, argv[4], rec.frame);   // the user's OUT pattern holds one %u
                        else snprintf(name, sizeof name, "%s", argv[4]);
                        FILE *o = fopen(name, "wb");
                        if (o) { fprintf(o, "P6\n%u %u\n255\n", w, h); fwrite(rec.b[q].d, 1, (size_t)w * h * 3, o); fclose(o); found = 1; }
                    }
            const int done = rec.frame >= last;
            dsy_rec_free(&rec);
            if (done) break;
        }
        dsy_close(&r);
        if (!found) { fprintf(stderr, "desync image: no image block at frame %u in %s\n", want, argv[2]); return 1; }
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "inspect")) {
        int start = 2, json = 0, sampled = 0, domain_count = 0, sustain = 0;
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
            fprintf(stderr, "usage: desync inspect [--json] [--sampled] [--sustain N] [--platform NAME] [--ignore DOMAIN:LO-HI]... [--domain NAME]... baseline.dsy candidate.dsy...\n");
            return 2;
        }
        return dp_dsy_inspect_ex(argc - start, argv + start, stdout, json, domain_count, domains, sampled, ign, nign, sustain, platform);
    }
    if (argc < 3) { fprintf(stderr, "usage: desync A.dsy B.dsy [--domain NAME] [--live-b] [--from FRAME] [--window N] [--offset-a N] [--offset-b N] [--lag-b N] [--show K] [--ranges] [--m68k-rom ROM] [--baseline] [--search N] [--tolerance N] [--persist N [--until FRAME]] [--ignore block:lo-hi] [--ring DIR]\n"); return 2; }
    DpDsyOptions o; DpDsyIgnore ign[32]; const char *selected[32]; const char *select_rules = NULL;
    memset(&o, 0, sizeof o);
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--window") && i + 1 < argc) o.window = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) o.from = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--offset-a") && i + 1 < argc) o.offset_a = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--offset-b") && i + 1 < argc) o.offset_b = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--lag-b") && i + 1 < argc) { o.lag_b = atoi(argv[++i]); if (o.lag_b < 0) { fprintf(stderr, "desync: --lag-b must be >= 0\n"); return 2; } }
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) o.search = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--persist") && i + 1 < argc) o.persist = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--until") && i + 1 < argc) o.until = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--tolerance") && i + 1 < argc) o.tolerance = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--show") && i + 1 < argc) o.show = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ring") && i + 1 < argc) o.ring_dir = argv[++i];
        else if (!strcmp(argv[i], "--m68k-rom") && i + 1 < argc) o.m68k_rom = argv[++i];
        else if (!strcmp(argv[i], "--ranges")) o.ranges = 1;
        else if (!strcmp(argv[i], "--live-b")) o.live_b = 1;
        else if (!strcmp(argv[i], "--domain") && i + 1 < argc && o.domain_count < 32)
            selected[o.domain_count++] = argv[++i];
        else if (!strcmp(argv[i], "--select") && i + 1 < argc) select_rules = argv[++i];   // select.h rules, expanded below with A's .map tags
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
    if (select_rules) {   // classes and levels travel with the capture: <A>.map carries the "#tag" lines
        char mp[1100]; snprintf(mp, sizeof mp, "%s.map", argv[1]);
        if (!dp_sel_tags_load(mp)) { fprintf(stderr, "desync: --select needs the .map sidecar of %s (tags missing)\n", argv[1]); return 2; }
        unsigned k = dp_sel_names(select_rules, selected + o.domain_count, 32u - (unsigned)o.domain_count);
        if (!k) { fprintf(stderr, "desync: --select %s matches no domain\n", select_rules); return 2; }
        o.domain_count += (int)k; o.soft_domains = 1;
    }
    o.ignore = ign;
    o.domains = o.domain_count ? selected : NULL;
    uint32_t n = 0;
    int rc = dp_dsy_compare(argv[1], argv[2], &o, stdout, &n);
    return rc < 0 ? 2 : rc;
}

int dp_desync_main(int argc, char **argv) {
    static const struct { const char *name; int (*run)(int, char **); } cmds[] = {
        { "explain", dp_desync_explain }, { "log", dp_desync_log }, { "hw", dp_desync_hw }, { "spins", dp_desync_spins }, { "slips", dp_desync_slips }, { "screens", dp_desync_screens }, { "picdiff", dp_desync_picdiff }, { "blink", dp_desync_blink },
        { "first", dp_desync_first }, { "timeline", dp_desync_timeline }, { "evdiff", dp_desync_evdiff }, { "syncpoints", dp_desync_syncpoints }, { "audible", dp_desync_audible }, { "romcopy", dp_desync_romcopy }, { "costs", dp_desync_costs }, { "info", dp_desync_info },
        { "hashdiff", dp_desync_hashdiff }, { "cyclediff", dp_desync_cyclediff }, { "align", dp_desync_align },
        { "phase", dp_desync_phase }, { "trace-cmp", dp_desync_tracecmp }, { "ports", dp_desync_ports }, { "timing", dp_desync_timing },
        { "events", dp_desync_ng_events }, { "ingest", dp_desync_ingest }, { "dedup", dp_desync_dedup },
    };
    dp_dsy_decoders_builtin();
    if (argc >= 2) for (size_t i = 0; i < sizeof cmds / sizeof *cmds; i++) if (!strcmp(argv[1], cmds[i].name)) return cmds[i].run(argc - 2, argv + 2);
    return dp_desync_compare_cmd(argc, argv);
}
