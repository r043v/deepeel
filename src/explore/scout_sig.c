#include "scout_sig.h"
#include "../core/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void dp_scout_sig(DpScoutSig *s, const char *rom, const char *system, const char *config) {
    char exe[65], game[65];
    s->text[0] = 0;
    if (!config || !system || !dp_sha256_file_hex("/proc/self/exe", exe) || !dp_sha256_file_hex(rom, game)) return;
    const char *cc = getenv("M0BOY_CC"), *cxx = getenv("M0BOY_CXX");
    const int n = snprintf(s->text, sizeof s->text, "deepeel-scout 1\nrevision %s\nrom %s\nsystem %s\n%scompiler %s %s\n",
                           exe, game, system, config, cc && *cc ? cc : "-", cxx && *cxx ? cxx : "-");
    if (n < 0 || (size_t)n >= sizeof s->text) s->text[0] = 0;
}

static int copy_executable(const char *from, const char *to) {
    char part[1600];
    if (snprintf(part, sizeof part, "%s.part", to) >= (int)sizeof part) return 0;
    FILE *in = fopen(from, "rb"), *out = in ? fopen(part, "wb") : NULL;
    int ok = out != NULL;
    char buf[65536];
    for (size_t n; ok && (n = fread(buf, 1, sizeof buf, in)); ) ok = fwrite(buf, 1, n, out) == n;
    if (in) { ok = ok && !ferror(in); fclose(in); }
    if (out) ok = !fclose(out) && ok;
    if (ok) ok = !chmod(part, 0755) && !rename(part, to);
    if (!ok) unlink(part);
    return ok;
}

int dp_scout_publish(const DpScoutSig *s, const char *built, const char *outdir, size_t code, char *good, size_t cap) {
    char sig[1600], part[1610], binary[65];
    if (snprintf(good, cap, "%s/scout.good", outdir) >= (int)cap ||
        snprintf(sig, sizeof sig, "%s.sig", good) >= (int)sizeof sig) return 0;
    unlink(sig);   // never left describing the previous binary
    if (!copy_executable(built, good)) return 0;
    if (!s->text[0] || !dp_sha256_file_hex(good, binary)) return 1;   // playable now, not reusable later
    snprintf(part, sizeof part, "%s.part", sig);
    FILE *f = fopen(part, "w");
    if (!f) return 1;
    const int ok = fprintf(f, "%sbinary %s\ncode %zu\n", s->text, binary, code) > 0;
    if (fclose(f) || !ok || rename(part, sig)) unlink(part);
    return 1;
}

static const char *line_of(const char *text, const char *key) {
    const size_t n = strlen(key);
    for (const char *l = text; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
        if (!strncmp(l, key, n) && l[n] == ' ') return l + n + 1;
    return NULL;
}

static int same_line(const char *a, const char *b, const char *key) {
    const char *x = line_of(a, key), *y = line_of(b, key);
    if (!x || !y) return 0;
    const size_t n = strcspn(x, "\n");
    return n == strcspn(y, "\n") && !memcmp(x, y, n);
}

int dp_scout_reuse(const DpScoutSig *s, const char *outdir, char *good, size_t cap, size_t *code, const char **why) {
    *why = NULL;
    char sig[1600], had[4096], binary[65];
    if (snprintf(good, cap, "%s/scout.good", outdir) >= (int)cap || access(good, X_OK)) return 0;
    snprintf(sig, sizeof sig, "%s.sig", good);
    FILE *f = fopen(sig, "r");
    if (!f) { *why = "no signature"; return 0; }
    const size_t n = fread(had, 1, sizeof had - 1, f);
    fclose(f);
    had[n] = 0;
    static const struct { const char *key, *why; } same[] = {
        { "deepeel-scout", "unknown signature" }, { "revision", "other deepeel binary" }, { "rom", "other ROM" },
        { "system", "other native system" }, { "platform", "other platform profile" }, { "bios", "other BIOS" },
        { "options", "other machine options" }, { "compiler", "other compiler" } };
    for (size_t i = 0; i < sizeof same / sizeof *same; i++)
        if (!same_line(had, s->text, same[i].key)) { *why = same[i].why; return 0; }
    const char *b = line_of(had, "binary"), *c = line_of(had, "code");
    if (!b || !c || !dp_sha256_file_hex(good, binary) || strncmp(b, binary, 64)) { *why = "binary not the signed one"; return 0; }
    *code = (size_t)strtoull(c, NULL, 10);
    return 1;
}

int dp_scout_net(const DpScoutCost *c, double *so_far, double *per_build) {
    if (!c->builds || !c->inst_bytes || c->inst_cpu <= 0) return 0;
    const double rate = (double)c->inst_bytes / c->inst_cpu;
    *so_far = (double)c->bytes / rate - c->build_cpu - c->pass_cpu;
    *per_build = *so_far / c->builds;
    return 1;
}
