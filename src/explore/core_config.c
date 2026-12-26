// Exploration configuration: the defaults and the command-line options every kernel-driven platform command
// shares (split out of core.c, C2).  Nothing here touches a machine or the frontier.
#include "core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REG_SEED_SITE_CAP 4      // distinct regstate seeds per site by default (Sega closure: contexts/2 per (pc, view); --closure-seed-cap overrides)

void dp_core_config_default(DpCoreConfig *c) {
    memset(c, 0, sizeof *c);
    c->max_total = 5000000;
    c->progress_secs = 5;
    c->snap_secs = 600;
    c->max_path_steps = 100000;
    c->fork_site_cap = 4;      // DP_DEFAULT_BRANCH_FORK_CAP
    c->visits_per_pc = 64;
    c->min_secs = 0; c->max_secs = 0; c->stall_secs = 0; c->attract_frames = 216000; c->attract_min = 36000; c->attract_stall = 3600; c->play_frames = 0; c->play_sessions = 1;   // long sessions run wherever the machine has a frame counter (+ set_input for play)
    c->queue_max = 65536; c->queue_auto = 1;
    c->probe_ctx_cap = 8;
    c->bank_fork_cap = 16;
    c->held_steps = 300000;
    c->tas_ckpt_every = 600; c->tas_ckpt_cap = 32; c->ckpt_burst_frames = 60;
    c->closure_seed_cap = REG_SEED_SITE_CAP;
    c->random_frames = 0; c->random_stall = 36000; c->hot_visits = 40; c->ram_mutate = 8;
}

int dp_core_parse_option(DpCoreConfig *c, int argc, char **argv, int i) {
    const char *a = argv[i];
    if (!strcmp(a, "--cells") && i + 1 < argc) {   // LO-HI: RAM range hashed into a cell
        char *e; unsigned long lo = strtoul(argv[i + 1], &e, 0);
        if (*e == '-') { c->cell_lo = (uint32_t)lo; c->cell_hi = (uint32_t)strtoul(e + 1, NULL, 0); }
        return 2;
    }
    if (!strcmp(a, "--lean-state")) { c->lean_state = 1; return 1; }
    if (!strcmp(a, "--romdata") && i + 1 < argc) { c->romdata_out = argv[i + 1]; return 2; }
    if (!strcmp(a, "--evidence") && i + 1 < argc) { c->evidence_out = argv[i + 1]; return 2; }
    if (!strcmp(a, "--campaign")) { c->campaign = 1; return 1; }
    if (!strcmp(a, "--unbounded")) { c->unbounded = 1; c->max_total = 0; c->fork_site_cap = 0; c->closure_seed_cap = 0; return 1; }   // A8: max_path_steps stays — lifting the caps must not lift the platform's path shape (Zelda: 85 776 naturals bounded, 4 835 unbounded); --max-steps N reshapes it explicitly
    if (!strcmp(a, "--state-dir") && i + 1 < argc) { c->state_dir = argv[i + 1]; return 2; }
    if (!strcmp(a, "--resume")) { c->resume = 1; return 1; }
    if (!strcmp(a, "--spool-max") && i + 1 < argc) { c->spool_max = strtoull(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--no-frontier")) { c->no_frontier = 1; return 1; }
    if (!strcmp(a, "--cov-transfer") && i + 2 < argc) { c->cov_transfer_rom = argv[i + 1]; c->cov_transfer_cov = argv[i + 2]; return 3; }
    if (!strcmp(a, "--cov-hits") && i + 1 < argc) { c->cov_hits_path = argv[i + 1]; return 2; }
    if (!strcmp(a, "--queue-max") && i + 1 < argc) { c->queue_max = (size_t)strtoull(argv[i + 1], NULL, 0); c->queue_auto = 0; return 2; }
    if (!strcmp(a, "--frontier-lz4")) { c->frontier_raw = 0; return 1; }   // the default since 0.611.1
    if (!strcmp(a, "--frontier-raw")) { c->frontier_raw = 1; return 1; }
    if (!strcmp(a, "--no-closure")) { c->no_closure = 1; return 1; }
    if (!strcmp(a, "--no-infer")) { c->no_infer = 1; return 1; }
    if (!strcmp(a, "--no-proj")) { c->no_proj = 1; return 1; }
    if (!strcmp(a, "--no-cells")) { c->no_cells = 1; return 1; }
    if (!strcmp(a, "--probe-ctx-cap") && i + 1 < argc) { c->probe_ctx_cap = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--no-auto-seed")) { c->no_auto_seed = 1; return 1; }
    if (!strcmp(a, "--no-ckpt-bursts")) { c->ckpt_burst_frames = 0; return 1; }
    if (!strcmp(a, "--ckpt-burst-frames") && i + 1 < argc) { c->ckpt_burst_frames = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--no-tas-ckpt")) { c->no_tas_ckpt = 1; return 1; }
    if (!strcmp(a, "--tas-ckpt-every") && i + 1 < argc) { c->tas_ckpt_every = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--fork-site-cap") && i + 1 < argc) { c->fork_site_cap = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--tas-ckpt-cap") && i + 1 < argc) { c->tas_ckpt_cap = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--no-held-budget")) { c->no_held_budget = 1; return 1; }
    if (!strcmp(a, "--held-steps") && i + 1 < argc) { c->held_steps = strtoull(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--no-exact-state")) { c->no_exact = 1; return 1; }
    if (!strcmp(a, "--no-spec")) { c->no_spec = 1; return 1; }
    if (!strcmp(a, "--no-bank-forks")) { c->no_bank_forks = 1; return 1; }
    if (!strcmp(a, "--no-closure-ret")) { c->no_closure_ret = 1; return 1; }
    if (!strcmp(a, "--no-closure-banks")) { c->no_closure_banks = 1; return 1; }
    if (!strcmp(a, "--no-closure-regs")) { c->no_closure_regs = 1; return 1; }
    if (!strcmp(a, "--closure-seed-cap") && i + 1 < argc) { c->closure_seed_cap = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }   // C3: distinct regstate seeds per site (0: no cap)
    if (!strcmp(a, "--bank-fork-cap") && i + 1 < argc) { c->bank_fork_cap = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--pad-full")) { c->pad_full = 1; return 1; }
    if (!strcmp(a, "--pad-full6")) { c->pad_full = 2; return 1; }
    if (!strcmp(a, "--no-event-probes") || !strcmp(a, "--no-event-fork")) { c->no_event_probes = 1; return 1; }
    if (!strcmp(a, "--seed-ram") && i + 1 < argc) {   // LO-HI[=V,V,...]: technique 3 start states
        char *e; unsigned long lo = strtoul(argv[i + 1], &e, 0);
        if (*e != '-') return 0;
        unsigned long hi = strtoul(e + 1, &e, 0);
        c->seed_lo = (uint32_t)lo; c->seed_hi = (uint32_t)hi; c->seed_n = 0;
        if (*e == '=') {
            for (++e; *e && c->seed_n < 8; ) { c->seed_vals[c->seed_n++] = (uint8_t)strtoul(e, &e, 0); if (*e == ',') e++; else break; }
        } else { static const uint8_t d[4] = {0x00, 0xFF, 0x55, 0xAA}; memcpy(c->seed_vals, d, 4); c->seed_n = 4; }
        return 2;
    }
    if (!strcmp(a, "--replay-only")) { c->replay_only = 1; c->no_tas_jitter = 1; return 1; }
    if (!strcmp(a, "--observe")) { c->observe = c->replay_only = 1; c->no_tas_jitter = 1; c->visits_per_pc = 0; return 1; }
    if (!strcmp(a, "--random-min") && i + 1 < argc) { c->random_min = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-no-start") && i + 1 < argc) { c->random_no_start = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-no-select") && i + 1 < argc) { c->random_no_select = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--freeze") && i + 1 < argc) {
        char *end; const uint32_t addr = (uint32_t)strtoul(argv[i + 1], &end, 16);
        const size_t digits = *end == '=' ? strlen(end + 1) : 0;
        if (!digits || digits > 16 || digits % 2 || strspn(end + 1, "0123456789abcdefABCDEF") != digits || c->freeze_n >= DP_FREEZE_MAX) {
            fprintf(stderr, "deepeel: --freeze %s: expected ADDR=HEXBYTES (1 to 8 bytes, %u at most)\n", argv[i + 1], DP_FREEZE_MAX); exit(2);
        }
        c->freeze[c->freeze_n].addr = addr; c->freeze[c->freeze_n].len = (uint8_t)(digits / 2);
        for (size_t k = 0; k < digits / 2; k++) { const char pair[3] = { end[1 + 2 * k], end[2 + 2 * k], 0 }; c->freeze[c->freeze_n].data[k] = (uint8_t)strtoul(pair, NULL, 16); }
        c->freeze_n++; return 2;
    }
    if (!strcmp(a, "--fabricated-forced")) { c->fabricated_forced = 1; return 1; }
    if (!strcmp(a, "--random-walk")) { c->random_walk = 1; return 1; }
    if (!strcmp(a, "--random-hold") && i + 1 < argc) { c->random_hold = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-movie") && i + 1 < argc) { c->random_movie = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-first") && i + 1 < argc) { c->random_first = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--live-flags") && i + 1 < argc) { c->live_flags = argv[i + 1]; return 2; }
    if (!strcmp(a, "--scouts") && i + 1 < argc) { c->scouts = argv[i + 1]; return 2; }
    if (!strcmp(a, "--from-state") && i + 1 < argc) { c->from_state = argv[i + 1]; return 2; }
    if (!strcmp(a, "--resave") && i + 1 < argc) { c->resave = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-stall") && i + 1 < argc) { c->tas_stall_frames = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--snap-every") && i + 1 < argc) { c->snap_every = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--snap-dir") && i + 1 < argc) { c->snap_dir = argv[i + 1]; return 2; }
    if (!strcmp(a, "--snap-index") && i + 1 < argc) { c->snap_index = argv[i + 1]; return 2; }
    if (!strcmp(a, "--snap-window") && i + 1 < argc) { c->snap_window = (unsigned)strtoul(argv[i + 1], NULL, 0); if (c->snap_window > 36000) c->snap_window = 36000; return 2; }
    if (!strcmp(a, "--snap-diverse")) { c->snap_diverse = 1; return 1; }
    if (!strcmp(a, "--snap-live")) { c->snap_live = 1; return 1; }
    if (!strcmp(a, "--snap-first") && i + 1 < argc) { c->snap_first = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tap-frames") && i + 1 < argc) { c->tap_frames = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--snap-radius") && i + 1 < argc) { c->snap_radius = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-patience") && i + 1 < argc) { c->random_patience = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--snap-min") && i + 1 < argc) { c->snap_min = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--live-buffer") && i + 1 < argc) { c->live_token = argv[i + 1]; return 2; }
    if (!strcmp(a, "--live-frame-ms") && i + 1 < argc) { c->live_frame_ms = (unsigned)atoi(argv[i + 1]); return 2; }
    if (!strcmp(a, "--pad-file") && i + 1 < argc) { c->pad_file = argv[i + 1]; return 2; }
    if (!strcmp(a, "--live-frame") && i + 1 < argc) { c->live_frame = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-summary") && i + 1 < argc) { c->tas_summary = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-name") && i + 1 < argc) { c->tas_name = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-emu") && i + 1 < argc) { c->tas_emu = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-any-rom")) { c->tas_any_rom = 1; return 1; }   // replay a movie recorded on another ROM
    if (!strcmp(a, "--tas-profile") && i + 1 < argc) { c->tas_profile = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-rom") && i + 1 < argc) { c->tas_rom = argv[i + 1]; return 2; }
    if (!strcmp(a, "--tas-report") && i + 1 < argc) { c->tas_report = argv[i + 1]; return 2; }
    if (!strcmp(a, "--random") && i + 1 < argc) { c->random_runs = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-frames") && i + 1 < argc) { c->random_frames = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--ram-mutate") && i + 1 < argc) { c->ram_mutate = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--index-pad") && i + 1 < argc) { c->index_pad = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--aim") && i + 1 < argc) { c->aim = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--hot-visits") && i + 1 < argc) { c->hot_visits = (unsigned)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--random-stall") && i + 1 < argc) { c->random_stall = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--save-frames") && i + 1 < argc) { c->save_frames = argv[i + 1]; return 2; }
    if (!strcmp(a, "--save-dir") && i + 1 < argc) { c->save_dir = argv[i + 1]; return 2; }
    if (!strcmp(a, "--flight-dir") && i + 1 < argc) { c->flight_dir = argv[i + 1]; return 2; }
    if (!strcmp(a, "--flight-mb") && i + 1 < argc) { c->flight_mb = (uint32_t)strtoul(argv[i + 1], NULL, 0); c->flight_mb_set = 1; return 2; }
    if (!strcmp(a, "--flight-ram-every") && i + 1 < argc) { c->flight_ram_every = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--flight-disk-every") && i + 1 < argc) { c->flight_disk_every = (uint32_t)strtoul(argv[i + 1], NULL, 0); c->flight_disk_set = 1; return 2; }
    if (!strcmp(a, "--diverge-pct") && i + 1 < argc) { c->diverge_pct = atof(argv[i + 1]); c->diverge_pct_set = 1; return 2; }
    if (!strcmp(a, "--diverge-tol") && i + 1 < argc) { unsigned long v = strtoul(argv[i + 1], NULL, 0); c->diverge_tol = (uint8_t)(v > 255 ? 255 : v); return 2; }
    if (!strcmp(a, "--diverge-frames") && i + 1 < argc) { c->diverge_frames = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--dump-on-input") && i + 1 < argc) { c->dump_on_input = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--stop-on-diverge")) { c->stop_on_diverge = 1; return 1; }
    if (!strcmp(a, "--dsy-boot") && i + 2 < argc) {
        char *end;
        unsigned long frames = strtoul(argv[i + 1], &end, 10);
        if (!frames || frames > UINT32_MAX || *end || argv[i + 1][0] == '-') return 0;
        c->dsy_boot_frames = (uint32_t)frames;
        c->dsy_aligned = 1;
        c->dsy_path = argv[i + 2];
        return 3;
    }
    if ((!strcmp(a, "--dsy") || !strcmp(a, "--dsy-free")) && i + 1 < argc) {   // DSY4 capture: --dsy at completed movie frame boundaries, --dsy-free free-running
        c->dsy_path = argv[i + 1];
        c->dsy_boot_frames = 0;
        c->dsy_aligned = !strcmp(a, "--dsy");
        return 2;
    }
    if (!strcmp(a, "--no-tas-jitter")) { c->no_tas_jitter = 1; return 1; }
    if (!strcmp(a, "--no-sessions")) { c->no_sessions = 1; return 1; }
    if (!strcmp(a, "--no-start-attract")) { c->no_start_attract = 1; return 1; }
    if (!strcmp(a, "--no-nonsense")) { c->no_nonsense = 1; return 1; }
    if (!strcmp(a, "--no-vectors")) { c->no_vectors = 1; return 1; }
    if (!strcmp(a, "--sessions") && i + 1 < argc) { c->sessions = (uint32_t)strtoul(argv[i + 1], NULL, 0); c->no_sessions = 0; return 2; }
    if (!strcmp(a, "--no-irq-jitter")) { c->no_irq_jitter = 1; return 1; }
    if (!strcmp(a, "--no-decompress")) { c->no_decompress = 1; return 1; }
    if (!strcmp(a, "--no-copies")) { c->no_copies = 1; return 1; }
    if (!strcmp(a, "--no-live-seeds")) { c->no_live_seeds = 1; return 1; }
    if (!strcmp(a, "--index-max") && i + 1 < argc) { unsigned long v = strtoul(argv[i + 1], NULL, 0); c->index_max = v > 255 ? 255 : (unsigned)v; return 2; }
    if (!strcmp(a, "--no-index-replay")) { c->no_index_replay = 1; return 1; }
    if (!strcmp(a, "--no-rng-learn")) { c->no_rng_learn = 1; return 1; }
    if (!strcmp(a, "--no-solve")) { c->no_solve = 1; return 1; }
    if (!strcmp(a, "--no-learn-sig")) { c->no_learn_sig = 1; return 1; }
    if (!strcmp(a, "--no-taint-cut")) { c->no_taint_cut = 1; return 1; }
    if (!strcmp(a, "--no-forced-ram-cut")) { c->no_forced_ram_cut = 1; return 1; }
    if (!strcmp(a, "--no-dispatch-forks")) { c->no_dispatch_forks = 1; return 1; }
    if (!strcmp(a, "--no-site-score")) { c->no_site_score = 1; return 1; }
    if (!strcmp(a, "--no-novelty-order")) { c->no_novelty_order = 1; return 1; }
    if (!strcmp(a, "--attract-frames") && i + 1 < argc) { c->attract_frames = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--min-time") && i + 1 < argc) { c->min_secs = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--max-time") && i + 1 < argc) { c->max_secs = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--stall-time") && i + 1 < argc) { c->stall_secs = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--attract-min") && i + 1 < argc) { c->attract_min = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--attract-stall") && i + 1 < argc) { c->attract_stall = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--play-frames") && i + 1 < argc) { c->play_frames = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--play-sessions") && i + 1 < argc) { c->play_sessions = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    if (!strcmp(a, "--visits-per-pc") && i + 1 < argc) { c->visits_per_pc = (uint32_t)strtoul(argv[i + 1], NULL, 0); return 2; }
    return 0;
}
