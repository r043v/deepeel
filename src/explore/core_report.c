// core_report.c: the kernel's result output — the text report, the coverage file and the transfer seeds.
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "../core/sha1.h"
#include "../report/report.h"
#include "core_internal.h"
#include "static_walk.h"

void dp_core_report(FILE *out, const char *label, const DpCoreResult *r) {
    size_t nat = 0, forced = 0, copied = 0;
    if (!r->flags) { fprintf(out, "deepeel %s: no per-byte coverage flags (replay-only capture)\n", label); return; }
    for (size_t i = 0; i < r->rom_size; i++) {
        if (r->flags[i] & DP_CORE_NATURAL) nat++;
        if (r->flags[i] & DP_CORE_FORCED) forced++;
        if (r->flags[i] & DP_CORE_COPIED) copied++;
    }
    #define U(x) ((unsigned long long)(x))
    fprintf(out, "deepeel %s (generic kernel)\n", label);
    fprintf(out, "steps %llu paths %llu forks %llu pruned-covered %llu\n", U(r->steps), U(r->paths), U(r->forks), U(r->pruned_covered));
    if (r->halted) fprintf(out, "halted: %s\n", r->halted == 1 ? "--max-time reached" : r->halted == 2 ? "--stall-time: no new ROM byte" : r->halted == 4 ? "interrupted" : "spool error");
    if (r->dispatch_forks) fprintf(out, "dispatch forks: %llu (targets of executed code tables not yet run)\n", U(r->dispatch_forks));
    if (r->attract_paths || r->play_paths) fprintf(out, "sessions: %llu attract, %llu play (%llu pad epochs), %llu frames played, %llu steps, %llu stopped by stagnation (%llu on over-visited places), %llu random runs started with mutated RAM cells\n", U(r->attract_paths), U(r->play_paths), U(r->play_epochs), U(r->session_frames), U(r->session_steps), U(r->session_stalls), U(r->hot_stops), U(r->ram_mutated));
    if (r->resumed || r->saved) fprintf(out, "frontier: %llu states resumed, %llu saved\n", U(r->resumed), U(r->saved));
    fprintf(out, "spool: %llu states spilled to disk, %llu left unexplored\n", U(r->spooled), U(r->spool_left));
    if (r->cooperative_yields) fprintf(out, "cooperative yields: %llu\n", U(r->cooperative_yields));
    fprintf(out, "saturation: total %llu path %llu loop %llu site %llu\n", U(r->sat_total), U(r->sat_path), U(r->sat_loop), U(r->sat_site));
    if (r->fork_postponed) fprintf(out, "forks postponed while the queue of large states was full: %llu (their sites stay open for the next pass)\n", U(r->fork_postponed));
    fprintf(out, "losses: closure_stack_dropped %llu pending_dropped %llu deferred %llu\nexact state: repeats cut %llu, states %llu\n", U(r->closure_stack_dropped), U(r->pending_dropped), U(r->deferred), U(r->state_repeats), U(r->exact_states));
    fprintf(out, "static walks stopped or retracted on data %llu (A13)\n", U(r->closure_stopped_data));
    fprintf(out, "static edges to targets outside the mapped ROM view %llu (C3)\n", U(r->closure_unresolved));
    fprintf(out, "index replays %llu\n", U(r->index_replays));
    fprintf(out, "rng-byte forks %llu\n", U(r->rng_forks));
    fprintf(out, "bios-option forks %llu\n", U(r->option_forks));
    fprintf(out, "learned signatures %llu\n", U(r->learned_sigs));
    fprintf(out, "solved forks %llu (tries %llu, promoted from forced %llu)\n", U(r->solved_forks), U(r->solve_tries), U(r->promoted_forced));
    fprintf(out, "tas replay paths %llu\n", U(r->tas_paths));
    fprintf(out, "site-scored picks %llu\n", U(r->site_scored_picks));
    fprintf(out, "novelty picks %llu (new ROM bytes: novelty %llu, plain %llu)\n", U(r->novelty_picks), U(r->novelty_new_bytes), U(r->plain_new_bytes));
    fprintf(out, "workers %llu (short %llu)%s\n", U(r->workers), U(r->workers_short), r->workers_max ? "" : "");
    fprintf(out, "cells %llu, cell-pruned forks %llu, projection-pruned forks %llu\n", U(r->cells), U(r->cell_pruned), U(r->proj_pruned));
    fprintf(out, "deepeel: %llu (target, RAM) cells archived into the checkpoint pool\n", U(r->cells));
    fprintf(out, "decompress runs %llu, compressed ROM bytes %llu\n", U(r->decompress_runs), U(r->compressed_bytes));
    fprintf(out, "seeded RAM states %llu\n", U(r->seeded_ram));
    fprintf(out, "held-pad sessions %llu\n", U(r->sessions));
    fprintf(out, "IRQ forks %llu (timing jitter %llu)\n", U(r->irq_forks), U(r->jitter_forks));
    fprintf(out, "movie checkpoints continued as free paths: %llu (vector seeds from live states: %llu); session checkpoints continued as free paths: %llu, pad bursts from them: %llu\nforks past the per-site cap thanks to a checkpoint epoch %llu (B3)\n", U(r->tas_ckpts), U(r->live_seeds), U(r->sess_ckpts), U(r->ckpt_bursts), U(r->epoch_forks));
    fprintf(out, "held-pad session paths stopped by their own budget: %llu\n", U(r->held_stops));
    fprintf(out, "closure bank writes simulated during walks: %llu\n", U(r->closure_bank_sims));
    fprintf(out, "bank forks: %llu (site cap hit %llu); probe re-arms: %llu (context cap hit %llu)\n", U(r->bank_forks), U(r->bank_fork_sat), U(r->probe_rearms), U(r->probe_ctx_sat));
    fprintf(out, "event probes %llu at %llu sites: %llu forced variants\n", U(r->event_probe_arms), U(r->event_probe_sites), U(r->event_probes));
    fprintf(out, "seeded entry points %llu\n", U(r->seeded));
    if (r->reg_plat && r->reg_n) {   // typed register accesses (natural paths), by registry entry, then by category
        unsigned touched = 0;
        for (int i = 0; i < r->reg_n; i++) touched += r->reg_reads[i] || r->reg_writes[i];
        fprintf(out, "register accesses: %u of %d registry entries touched by natural paths\n", touched, r->reg_n);
        for (int i = 0; i < r->reg_n; i++) {
            if (!r->reg_reads[i] && !r->reg_writes[i]) continue;
            unsigned vals = 0;
            for (int k = 0; k < 8; k++) vals += (unsigned)__builtin_popcount(r->reg_vals[i * 8 + k]);
            const DpIoReg *g = &r->reg_plat->io_regs[i];
            fprintf(out, "  reg $%04X-$%04X %s [%s] reads %llu writes %llu distinct-values %u\n", g->lo, g->hi, g->name, g->category, U(r->reg_reads[i]), U(r->reg_writes[i]), vals);
        }
    }
    if (r->vector_seeds) fprintf(out, "vector seeds (RST/IRQ registry entries) %llu\n", U(r->vector_seeds));
    fprintf(out, "pointer seeds refused by cap %llu\n", U(r->seed_refused_cap));
    if (r->seed_regs_absent) fprintf(out, "register seeds unsupported by the machine: %llu (not seeded)\n", U(r->seed_regs_absent));
    if (r->seed_banks_absent) fprintf(out, "bank seeds the machine cannot show: %llu (not seeded)\n", U(r->seed_banks_absent));
    fprintf(out, "forced RAM cuts %llu\n", U(r->forced_ram_cuts));
    if (r->nonsense_pc || r->nonsense_sp || r->pad_cuts || r->trap_cuts || r->depth_cut)
        fprintf(out, "nonsense cuts: echo/I-O pc %llu, stack outside RAM %llu, padding slides %llu, forced paths at a break %llu, tests past the forced depth %llu\n",
                U(r->nonsense_pc), U(r->nonsense_sp), U(r->pad_cuts), U(r->trap_cuts), U(r->depth_cut));
    if (r->slide_cuts || r->data_cuts)
        fprintf(out, "suspect paths ended: sliding without a transfer %llu, on a byte the game reads %llu\n", U(r->slide_cuts), U(r->data_cuts));
    if (r->pad_unmarked) fprintf(out, "padding ramps executed but not marked as code: %llu instructions (rst $38 / nop runs)\n", U(r->pad_unmarked));
    fprintf(out, "forced taint cuts: indirect %llu, ret %llu\n", U(r->taint_cut_indirect), U(r->taint_cut_ret));
    if (r->exec_wram_rom) fprintf(out, "RAM-executed instructions traced to ROM copy sources: %llu\n", U(r->exec_wram_rom));
    if (r->ra.n) fprintf(out, "runtime code archive: %u distinct instructions executed from RAM/VRAM/HRAM, %u attached to a ROM copy source, %u generated (no ROM source; %u with an approximate ROM producer), %u rewrote an earlier instruction at the same address (self-modifying)\n", r->ra.n, r->ra.attached, r->ra.n - r->ra.attached, r->ra.derived, r->ra.poly);
    fprintf(out, "exec_outside %llu, rom->ram copy bytes %llu (%zu distinct ROM sources), forced %llu\n", U(r->exec_outside), U(r->copy_bytes), copied, U(r->copy_forced));
    DpCoreSection secs[64];
    size_t ns = dp_core_sections(r, secs, 64);
    fprintf(out, "sections %zu\n", ns);
    for (size_t i = 0; i < ns && i < 64; i++)
        fprintf(out, "  section %zu rom-index %zu-%zu natural %zu forced %zu verdict %s live-ram-pages %zu\n", i + 1, secs[i].lo, secs[i].hi, secs[i].natural, secs[i].forced, secs[i].required ? "required" : "speculative", secs[i].live_pages);
    size_t stat_only = 0, prov_only = 0;
    for (size_t i = 0; i < r->rom_size; i++) {
        if ((r->flags[i] & (DP_CORE_STATIC | DP_CORE_NATURAL | DP_CORE_FORCED)) == DP_CORE_STATIC) stat_only++;
        if (r->prov && r->prov[i] && !(r->flags[i] & (DP_CORE_STATIC | DP_CORE_NATURAL | DP_CORE_FORCED))) prov_only++;
    }
    fprintf(out, "speculative gaps: %llu runs, %llu bytes (never counted as known); %llu runs reinforced by an immediate reference (%llu references seen)\n", U(r->spec_runs), U(r->spec_bytes), U(r->spec_ref_runs), U(r->imm_refs));
    fprintf(out, "static closure: roots %llu, bytes %llu, static-only %zu, provisional %zu (untrusted walks, code once confirmed), capped walks %llu, returns followed %llu, RAM-parked code pointers %llu\n", U(r->closure_roots), U(r->closure_bytes), stat_only, prov_only, U(r->closure_capped), U(r->closure_rets), U(r->closure_ptr_stores));
    if (r->static_roots) fprintf(out, "static roots: %llu candidate routine heads from the image analysis (prologues, code pointers)\n", U(r->static_roots));
    if (r->proof_roots) fprintf(out, "static proof from executed transfers: roots %llu, bytes %llu (%llu seen only on forced paths before), of which computed-jump tables %llu\n", U(r->proof_roots), U(r->proof_bytes), U(r->proof_forced), U(r->proof_jt_bytes));
    if (r->closure_entry_refused) fprintf(out, "untrusted walk entries refused (data plausibility, point 3): %llu\n", U(r->closure_entry_refused));
    if (r->closure_stack_invalidations) fprintf(out, "ghost returns discarded on memory-control OUT (port_effect): %llu\n", U(r->closure_stack_invalidations));
    if (r->closure_regs) fprintf(out, "closure registers (C3): seed walks %llu, indirect resolved %llu, indirect unresolved %llu, stack returns %llu, indirect site cap %llu, seeds refused (site cap %llu, set full %llu)\n",
        U(r->closure_reg_roots), U(r->closure_reg_indirect), U(r->closure_reg_miss), U(r->closure_reg_stackrets), U(r->closure_reg_indirect_sat), U(r->closure_reg_seed_sat), U(r->closure_reg_set_sat));
    if (r->inferred) fprintf(out, "static inference: padding %llu, gap code %llu, gap pad %llu, gap data %llu, copy tables %llu (%llu sibling bytes, %llu refused as code), jump tables %llu (%llu bytes)\n", U(r->padding_bytes), U(r->inferred_code), U(r->inferred_pad), U(r->inferred_data), U(r->sib_tables), U(r->sib_bytes), U(r->sib_refused), U(r->jt_tables), U(r->jt_bytes));
    if (r->closure_jp_entries) fprintf(out, "provenance: %llu jp-hl targets, %llu data bytes static\n", U(r->closure_jp_entries), U(r->prov_data_bytes));
    if (r->closure_jp_tables) fprintf(out, "S4 operand tables of executed JP HL: %llu tables, %llu entries\n", U(r->closure_jp_tables), U(r->closure_jp_entries));
    fprintf(out, "rom bytes: natural %zu, forced %zu (speculative), static-only %zu\n", nat, forced, stat_only);
    {
        uint64_t cls[DP_MAP_COUNT];
        DpBuf types;
        dp_buf_init(&types);
        dp_core_typed_classes(r, cls);
        dp_data_types_text(cls, &types);
        fwrite(types.p, 1, types.len, out);
        dp_buf_free(&types);
    }
    // Gap bracket: every ROM byte not proven by a natural execution gets exactly one cause (priority order),
    // so the leftover is explained instead of only counted.
    {
        size_t g_data = 0, g_forced = 0, g_static = 0, g_prov = 0, g_spec = 0, g_icode = 0, g_ipad = 0, g_idata = 0, g_never = 0;
        for (size_t i = 0; i < r->rom_size; i++) {
            uint8_t f = r->flags[i];
            if (f & DP_CORE_NATURAL) continue;
            if (f & DP_CORE_DATA) g_data++;
            else if (f & DP_CORE_FORCED) g_forced++;
            else if (f & DP_CORE_STATIC) g_static++;
            else if (r->prov && r->prov[i]) g_prov++;
            else if (r->spec && r->spec[i]) g_spec++;
            else if (r->inferred && r->inferred[i] == DP_MAP_INF_CODE) g_icode++;
            else if (r->inferred && r->inferred[i] == DP_MAP_INF_PAD) g_ipad++;
            else if (r->inferred && r->inferred[i] == DP_MAP_INF_DATA) g_idata++;
            else g_never++;
        }
        fprintf(out, "gap bracket (bytes not natural, one cause each): read as data %zu, executed only on a forced path %zu (a condition never taken naturally), "
                     "reached by the static closure but never executed %zu, untrusted walk only %zu, speculative disassembly only %zu, "
                     "inferred code %zu, inferred padding %zu, inferred data %zu, never found %zu\n",
                g_data, g_forced, g_static, g_prov, g_spec, g_icode, g_ipad, g_idata, g_never);
    }
    #undef U
}

// --cov FILE: coverage in the old engine's line format (bank offset flags hits; flags 1 = natural, 5 = forced)
// The ROM index is the compact bank * $4000 + (addr & $3FFF) on every platform (dp_rom_index), so
// bank = index >> 14 and the offset is the in-bank address — except GB, whose banks 1+ map at
// $4000 and whose old format wrote the mapped address.  The one platform exception lives here,
// named, instead of an inline ternary (P10).
// P10: the cov offset of image byte `index` (16 KiB chunks), from the machine geometry:
// a linear space walks the image at its own addresses (MD, and the MPR-journaled PCE),
// a windowed machine maps bank 0 at code_base and every switchable bank at bank_window
// (GB/Sega/PCE $4000, NES $8000); the bank column already identifies the bank, so a
// wrapped window keeps the byte unambiguous.  0: unknown — image-relative everywhere.
static unsigned cov_bank_offset(const DpMachine *m, size_t index) {
    unsigned bank = (unsigned)(index >> 14), off = (unsigned)(index & 0x3fffu);
    if (m->linear) return off + (bank << 14);
    if (!bank || !m->bank_window) return off;
    return m->bank_window + off;
}

// Replay another revision's coverage as speculative seeds: every executed or
// speculative line of the other campaign whose four-byte instruction window is
// byte-identical between the two images becomes a forced-path seed at the same
// compact index.  Nothing is marked known here — the new ROM proves its own
// bytes by running them; a differing window is never transferred.
size_t dp_core_transfer_seeds(const uint8_t *rom, size_t rom_size,
                              const char *other_rom_path, const char *cov_path,
                              uint32_t **pcs, uint16_t **banks,
                              uint64_t *lines_out, uint64_t *matched_out) {
    *pcs = NULL; *banks = NULL;
    if (lines_out) *lines_out = 0;
    if (matched_out) *matched_out = 0;
    FILE *rf = fopen(other_rom_path, "rb");
    if (!rf) { fprintf(stderr, "deepeel: --cov-transfer: cannot read %s\n", other_rom_path); return 0; }
    if (fseek(rf, 0, SEEK_END) != 0) { fclose(rf); return 0; }
    long rs = ftell(rf);
    if (rs <= 0) { fclose(rf); return 0; }
    if (fseek(rf, 0, SEEK_SET) != 0) { fclose(rf); return 0; }
    size_t on = (size_t)rs, cn = on < rom_size ? on : rom_size;
    if (on != rom_size)
        fprintf(stderr, "deepeel: --cov-transfer: %s is %ld bytes against this ROM's %zu — comparing the common prefix only\n",
                other_rom_path, rs, rom_size);
    uint8_t *other = malloc(cn ? cn : 1);
    if (!other || fread(other, 1, cn, rf) != cn) {
        fclose(rf); free(other);
        fprintf(stderr, "deepeel: --cov-transfer: short read of %s\n", other_rom_path);
        return 0;
    }
    fclose(rf);
    FILE *cf = fopen(cov_path, "r");
    if (!cf) {
        free(other);
        fprintf(stderr, "deepeel: --cov-transfer: cannot read %s\n", cov_path);
        return 0;
    }
    uint8_t *seen = calloc(cn, 1);
    uint32_t *tp = NULL; uint16_t *tb = NULL;
    size_t tn = 0, cap = 0;
    uint64_t lines = 0;
    char line[128];
    while (fgets(line, sizeof line, cf)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        unsigned bank = 0, off = 0, flags = 0;
        if (dp_cov_line_is_ram(line) || sscanf(line, "%x %x %x", &bank, &off, &flags) < 3) continue;
        if (!(flags & 5)) continue;                                  // executed or speculative code only
        if ((off >= 0x4000u) != (bank != 0)) continue;               // the v1 geometry: bank 0 is 0000-3FFF, others 4000-7FFF
        size_t idx = ((size_t)bank << 14) | (off & 0x3fffu);
        if (idx >= cn) continue;
        lines++;
        if (seen[idx]) continue;
        size_t w = cn - idx < 4 ? cn - idx : 4;
        if (memcmp(rom + idx, other + idx, w) != 0) continue;        // exactly similar, byte for byte
        seen[idx] = 1;
        if (tn == cap) {
            cap = cap ? cap * 2 : 1024;
            uint32_t *np = realloc(tp, cap * sizeof *np);
            uint16_t *nb = realloc(tb, cap * sizeof *nb);
            if (!np || !nb) {
                if (np) tp = np;
                if (nb) tb = nb;
                free(tp); free(tb); free(seen); free(other); fclose(cf);
                fprintf(stderr, "deepeel: --cov-transfer: out of memory\n");
                return 0;
            }
            tp = np; tb = nb;
        }
        tb[tn] = (uint16_t)bank;
        tp[tn++] = off;
    }
    fclose(cf);
    free(seen);
    free(other);
    *pcs = tp; *banks = tb;
    if (lines_out) *lines_out = lines;
    if (matched_out) *matched_out = tn;
    return tn;
}

void dp_core_write_cov(const char *path, const char *id, const DpMachine *m, const DpCoreResult *r) {
    if (!path || !path[0]) return;
    if (!r->flags) return;
    FILE *cf = fopen(path, "w");
    if (!cf) return;
    fprintf(cf, "# deepeel %s coverage v1 (generic kernel): bank offset flags(1=exec,2=entry,4=speculative,8=data read by a natural path,16=suspect,32=instruction start) hits\n", id);
    size_t *tok_head = NULL, *tok_next = NULL;
    if (r->cov_tokens_n && r->rom_size) {
        tok_head = malloc(r->rom_size * sizeof *tok_head);
        tok_next = malloc(r->cov_tokens_n * sizeof *tok_next);
        if (tok_head && tok_next) {
            for (size_t k = 0; k < r->rom_size; k++) tok_head[k] = SIZE_MAX;
            for (size_t t = r->cov_tokens_n; t-- > 0; ) {
                const DpCovToken *tk = &r->cov_tokens[t];
                if (tk->rom >= r->rom_size) continue;
                tok_next[t] = tok_head[tk->rom]; tok_head[tk->rom] = t;
            }
        } else { free(tok_head); free(tok_next); tok_head = tok_next = NULL; }
    }
    for (size_t i = 0; i < r->rom_size; i++) {
        uint8_t f = r->flags[i];
        unsigned out = forced_cov_flags(r, i);
        if ((f & DP_CORE_DATA) && !((f & DP_CORE_COPIED) && (f & DP_CORE_NATURAL))) out |= 8;   // a copied byte later executed is code, not plain data
        if (!out) {
            // The suspected code classes go out as flag 4 (speculative, never heat): the
            // static closure's marks, the untrusted probable-code walks, the inferred-code
            // bytes.  A consumer that compiles them acquires the suspect as code.
            if (f & DP_CORE_STATIC) out = 4;
            else if ((r->prov && r->prov[i]) || (r->inferred && r->inferred[i] == DP_MAP_INF_CODE)) out = 20;
            // Sega/MSX: the speculative gap disassembly's routine-bounded runs too, as
            // suspects: m0boy looks for no code by itself on these machines.
            else if (m->cov_windows == 1 && r->spec && r->spec[i] == 2) out = 20;
            else continue;
        }
        if ((f & (DP_CORE_START_NATURAL | DP_CORE_START_FORCED)) || (r->starts && r->starts[i])) out |= 32;
        // Hits are recorded on instruction heads; retain one for covered operands
        // and data, for which the kernel does not maintain a visit counter.
        uint32_t hits = r->hits && r->hits[i] ? r->hits[i] : 1;
        // Executed instruction heads carry their CPU address and context tokens:
        // one line per (address, context) so the two tokens stay paired.
        if (tok_head && tok_head[i] != SIZE_MAX) {
            for (size_t t = tok_head[i]; t != SIZE_MAX; t = tok_next[t]) {
                const DpCovToken *tk = &r->cov_tokens[t];
                fprintf(cf, "%02x %04x %x %u @%0*x ~%0*llx",
                        (unsigned)(i >> 14), cov_bank_offset(m, i), out | (tk->entered ? 2u : 0u), hits,
                        tk->addr > 0xFFFFu ? 6 : 4, tk->addr,
                        m->cov_ctx_digits ? m->cov_ctx_digits : 1, (unsigned long long)tk->ctx);
                fputc('\n', cf);
            }
            continue;
        }
        fprintf(cf, "%02x %04x %x %u", (unsigned)(i >> 14), cov_bank_offset(m, i), out, hits);
        // optional trailing tokens "@ADDR": the CPU addresses the byte was reached at
        for (unsigned w = 0; r->win && w < 8; w++)
            if (r->win[i] >> w & 1) fprintf(cf, " @%04x", w * 0x2000u + (unsigned)(i & 0x1fffu));
        fputc('\n', cf);
    }
    // Keep absolute WRAM addresses separate from ROM indices and Z80 contexts.
    if (!strcmp(id, "md")) for (uint32_t i = 0; i < r->ra.cap; ++i) {
        const DpRamEntry *e = r->ra.e + i;
        if (!e->len || e->pc < 0xff0000u || e->pc > 0xffffffu) continue;
        fprintf(cf, "# m68k-ram %06x %u ", e->pc, e->hits);
        for (unsigned j = 0; j < e->len; ++j) fprintf(cf, "%02x", e->b[j]);
        fputc(10, cf);
    }
    // Second-CPU code in RAM, one v1 line per variant: the address, and in the context the bytes
    // (bit 63, the length in bits 32-34), the form m0recomp reads from the native runtime.
    for (uint32_t i = 0; i < r->ra.cap; ++i) {
        const DpRamEntry *e = r->ra.e + i;
        if (!e->key || !e->len || !(e->pc & DP_RAM_COPROC)) continue;
        const unsigned pc = e->pc & 0xFFFFu;
        uint64_t ctx = (1ull << 63) | ((uint64_t)e->len << 32);
        for (unsigned j = 0; j < e->len; ++j) ctx |= (uint64_t)e->b[j] << (8u * j);
        fprintf(cf, "00 %04x 21 %u @%04x ~%016llx\n", pc, e->hits, pc, (unsigned long long)ctx);
    }
    // the same for the instructions only a static walk found: speculative (flags 4|32), never executed
    for (uint32_t i = 0; i < r->ra_static.cap; ++i) {
        const DpRamEntry *e = r->ra_static.e + i;
        if (!e->key || !e->len || dp_ramarch_has(&r->ra, e->pc, e->b, e->len)) continue;
        const unsigned pc = e->pc & 0xFFFFu;
        uint64_t ctx = (1ull << 63) | ((uint64_t)e->len << 32);
        for (unsigned j = 0; j < e->len; ++j) ctx |= (uint64_t)e->b[j] << (8u * j);
        fprintf(cf, "00 %04x 24 1 @%04x ~%016llx\n", pc, pc, (unsigned long long)ctx);
    }
    dp_ramarch_write_cov(&r->ra, cf);
    free(tok_head); free(tok_next);
    fclose(cf);
}
