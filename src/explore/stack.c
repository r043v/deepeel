// stack.c: the campaign's single work stack (see stack.h)
#include "stack.h"
#include "campaign.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

static int tech_of(int kind) { return kind == K_RANDOM ? 0 : kind == K_SPLICE ? 1 : kind == K_IDLE ? 3 : 2; }
static unsigned bucket(size_t score) { unsigned b = 0; while (score && b < STACK_BUCKETS - 1) { score >>= 1; b++; } return b; }
static unsigned region_of(const Task *t) {
    unsigned access = t->key >> 16;
    if (t->depth && access && access < STACK_REGIONS) return access;
    unsigned r = t->frame / CAMP_REGION_FRAMES;
    return r < STACK_REGIONS ? r : STACK_REGIONS - 1;
}

int stack_init(Stack *s, size_t max, size_t ng, const char *const *name, const uint8_t *sibling) {
    memset(s, 0, sizeof *s);
    s->tk = calloc(max, sizeof *s->tk); s->max = max; s->ng = ng; s->name = name; s->sibling = sibling; s->next_id = 1; s->next_uid = 1;
    s->gsnap = calloc(ng, sizeof *s->gsnap); s->region = calloc(ng * STACK_REGIONS, sizeof *s->region);
    const char *score = getenv("DEEPEEL_SCORE");
    if (score) sscanf(score, "%lf,%lf", &s->aging, &s->bonus);
    return s->tk && s->gsnap && s->region;
}
void stack_free(Stack *s) { free(s->tk); free(s->gsnap); free(s->region); free(s->target_sectors); }
static void event(const Stack *s, const Task *t, const char *what) {
    if (s->event) s->event(s->event_ctx, t, what);
}
static void lost(Stack *s, const Task *t) {
    if (!s->dropped++) fprintf(stderr, "deepeel auto: the work stack is full (%zu items): new items are dropped and counted\n", s->max);
    event(s, t, "refused");
}
Task *stack_add(Stack *s, int kind, int group) {
    if (s->nt >= s->max) {
        const Task refused = { .kind = kind, .movie = group };
        lost(s, &refused);
        return NULL;
    }
    Task *t = &s->tk[s->nt++]; memset(t, 0, sizeof *t); t->kind = kind; t->movie = group; t->slot = -1;
    t->uid = s->next_uid++;
    return t;
}
// One pending item on one line, tab separated; the same record in the stack file and in the overflow file.
static int task_line(const Stack *s, const Task *t, int done, char *line, size_t cap) {
    const int n = snprintf(line, cap, "task\t%d\t%d\t%u\t%u\t%u\t%zu\t%u\t%u\t%d\t%s\t%s\t%d\t%llu\t%llu\n", t->kind, done, t->frame,
                           t->pass, t->first, t->score, t->depth, t->key, t->shrink, s->name[t->movie], t->snap, t->target_only, t->uid, t->parent);
    return n > 0 && (size_t)n < cap ? n : 0;
}
// Appends one record. A line cut short by an earlier crash is closed first, so that it cannot swallow the next one.
static int spill_append(Stack *s, const Task *t) {
    if (!s->spill[0] || !s->spill_new) return 0;
    char line[4096];
    const int n = task_line(s, t, 0, line, sizeof line);
    const int fd = n ? open(s->spill, O_RDWR | O_APPEND | O_CREAT, 0666) : -1;
    if (fd < 0) return 0;
    char last = '\n';
    const off_t end = lseek(fd, 0, SEEK_END);
    if (end > 0 && pread(fd, &last, 1, end - 1) != 1) last = 0;
    int ok = last == '\n' || write(fd, "\n", 1) == 1;
    ok = ok && write(fd, line, (size_t)n) == n;
    if (!ok && end >= 0 && ftruncate(fd, end)) {}   // disk full: nothing half written
    ok = !close(fd) && ok;
    if (ok) s->deferred++;
    return ok;
}
Task *stack_push(Stack *s, const Task *proto, int *kept) {
    Task item = *proto;
    item.uid = s->next_uid++;
    if (kept) *kept = 1;
    if (s->nt < s->max) {
        Task *t = &s->tk[s->nt++];
        *t = item;
        t->slot = -1;
        event(s, t, "new");
        return t;
    }
    if (spill_append(s, &item)) { event(s, &item, "deferred"); return NULL; }
    lost(s, &item);
    if (kept) *kept = 0;
    return NULL;
}
unsigned long long stack_on_disk(const Stack *s) { return s->deferred > s->refilled ? s->deferred - s->refilled : 0; }
void stack_compact(Stack *s) {
    size_t n = 0;
    for (size_t i = 0; i < s->nt; i++) {
        const Task *t = &s->tk[i];
        if (t->done && !t->cut && !is_film(t)) { if (t->kind != K_SCOUT) s->played[tech_of(t->kind)]++; continue; }
        if (n != i) s->tk[n] = *t;
        n++;
    }
    s->nt = n;
}
int stack_add_snapshot(Stack *s, int group, const char *snap, unsigned frame, unsigned key, size_t score, unsigned depth, int splice, int forks,
                       unsigned long long parent, unsigned first) {
    size_t needed = 1u + !!splice + !!forks;
    if (s->max - s->nt < needed && !(s->spill_new && s->spill[0])) {
        if (!s->admission_deferred) fprintf(stderr, "deepeel auto: the work stack is full (%zu items): snapshot admission deferred\n", s->max);
        s->admission_deferred = 1;
        return 0;
    }
    s->admission_deferred = 0;
    static const int kinds[] = { K_RANDOM, K_SPLICE, K_FORK };
    for (int i = 0; i < 3; i++) {
        if ((kinds[i] == K_SPLICE && !splice) || (kinds[i] == K_FORK && !forks)) continue;
        Task t = { .kind = kinds[i], .movie = group, .frame = frame, .key = key, .score = score, .depth = depth, .parent = parent, .first = first };
        snprintf(t.snap, sizeof t.snap, "%s", snap);
        stack_push(s, &t, NULL);
    }
    return 1;
}
// What an item is worth: bytes per CPU second measured on items of its kind (same technique, first play or replay, same
// order of magnitude of the score), started from a guess that grows with the score; then corrected by what its
// neighbourhood in the game gave compared with what was expected of it.
static double bucket_rate(const Stack *s, const Task *t) {
    const int tech = tech_of(t->kind);
    const StackStat *st = &s->stat[tech][t->pass != 0][bucket(t->score)];
    const double score = t->score < CAMP_PRIOR_SCORE_CAP ? (double)t->score : (double)CAMP_PRIOR_SCORE_CAP;
    const double secs = tech == 2 ? CAMP_PRIOR_FORK_SECS : CAMP_PRIOR_PADS_SECS;
    const double bytes = (CAMP_PRIOR_BYTES + score / CAMP_PRIOR_SCORE_DIV) * (tech == 2 ? CAMP_PRIOR_FORK_SECS / CAMP_PRIOR_PADS_SECS / 4.0 : 1.0);
    return (st->bytes + CAMP_PRIOR_WEIGHT * bytes) / (st->secs + CAMP_PRIOR_WEIGHT * secs);
}
static double region_factor(const Stack *s, const Task *t) {
    const StackRegion *r = &s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)];
    const double f = (r->got + CAMP_REGION_PRIOR) / (r->expected + CAMP_REGION_PRIOR);
    return f < 0.25 ? 0.25 : f > 4.0 ? 4.0 : f;
}
// 1 without the experiment.  The weight of a kind is the CPU time behind its estimate, in typical runs.
static double uncertainty(const Stack *s, const Task *t) {
    if (s->bonus <= 0) return 1.0;
    const int tech = tech_of(t->kind);
    const double typical = tech == 2 ? CAMP_PRIOR_FORK_SECS : CAMP_PRIOR_PADS_SECS;
    const double seen = s->stat[tech][t->pass != 0][bucket(t->score)].secs / typical;
    return 1.0 + s->bonus * sqrt(log(1.0 + (double)s->launches) / (1.0 + seen));
}
static double priority(const Stack *s, const Task *t) {
    const StackRegion *r = &s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)];
    double p = bucket_rate(s, t) * uncertainty(s, t) * region_factor(s, t) / ((1.0 + r->launches / 4.0) * (1.0 + 2.0 * r->active));
    if (s->sibling[t->movie]) p /= CAMP_SIBLING_DIV;   // another ROM version: its bytes only reach ours by transposition
    return p;
}
static int campaign_allows(const Stack *s, const Task *t) {
    if (s->boot_only && (t->kind != K_RANDOM || t->snap[0])) return 0;
    return t->kind != K_RANDOM || (!s->hold_random && (!s->await_start || t->snap[0]));
}
// Whether a waiting item other than a film may start now, the one test every choice below shares.  A target_only
// item starts through the target slot alone.
static int startable(const Stack *s, const Task *t, int forks_ok, long idle) {
    return t->kind != K_SCOUT && !is_film(t) && !t->pid && !t->done && (t->kind != K_FORK || forks_ok) &&
           (t->kind != K_IDLE || idle < CAMP_IDLE_PARALLEL) && campaign_allows(s, t);
}
static int any_startable(const Stack *s, int forks_ok, long idle) {
    for (size_t i = 0; i < s->nt; i++) if (!s->tk[i].target_only && startable(s, &s->tk[i], forks_ok, idle)) return 1;
    return 0;
}
Task *stack_next(Stack *s, int forks_ok, long fork_cap, long film_cap, unsigned target_every, long target_cap, int *targeted) {
    if (targeted) *targeted = 0;
    s->pick_rate = s->pick_region = s->pick_priority = s->pick_bonus = 0;
    long forks = 0, films = 0, targeting = 0, idle = 0; Task *film = NULL; int other;
    for (size_t i = 0; i < s->ng * STACK_REGIONS; i++) s->region[i].active = 0;
    for (size_t i = 0; i < s->nt; i++) {
        Task *t = &s->tk[i];
        if (t->kind == K_SCOUT) continue;
        if (t->kind == K_IDLE && !t->snap[0]) { t->done = 1; continue; }
        const int waiting = !t->pid && !t->done;
        if (is_film(t) && waiting && !film) film = t;
        if (!is_film(t) && running_task(t))
            s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)].active++;
        targeting += t->targeting && running_task(t);
        films += is_film(t) && running_task(t);
        forks += t->kind == K_FORK && running_task(t);
        idle += t->kind == K_IDLE && running_task(t);
    }
    const int forks_allowed = forks_ok;   // what the memory and disk guards of the caller say
    // the share only protects the other techniques: when none of them has anything waiting (the end of a run), the forks take every free worker
    if (forks >= fork_cap) forks_ok = !any_startable(s, 0, idle) && forks_allowed;
    other = any_startable(s, forks >= fork_cap ? 0 : forks_ok, idle);
    if (film && (films < film_cap || !other)) { s->why = "film"; return film; }
    // the floor: one start in CAMP_FLOOR_EVERY goes to the technique served least, on its coarsest untried snapshot
    int floor = -1;
    if (s->launches % CAMP_FLOOR_EVERY == CAMP_FLOOR_EVERY - 1) {
        int have[STACK_TECHS] = { 0 };
        for (size_t i = 0; i < s->nt; i++) { const Task *t = &s->tk[i]; if (!t->target_only && startable(s, t, forks_ok, idle)) have[tech_of(t->kind)] = 1; }
        for (int k = 0; k < STACK_TECHS; k++) if (have[k] && (floor < 0 || s->picked[k] < s->picked[floor])) floor = k;
    }
    Task *best = NULL; double bp = 0; unsigned best_tier = 0;
    Task *target = NULL; double tp = 0;
    const int target_slot = target_every && targeting < target_cap;
    for (size_t i = 0; i < s->nt; i++) {
        Task *t = &s->tk[i];
        if (!startable(s, t, forks_ok, idle)) continue;
        const StackRegion *r = &s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)];
        // A productive continuation competes with new snapshots in already
        // sampled regions. Keep untouched regions first and dry retries last.
        const unsigned tier = !t->pass && !r->launches ? 0 :
            t->pass && t->score < CAMP_RANDOM_AGAIN ? 2 : 1;
        const double p = priority(s, t);
        if (target_slot && t->target_value > 0) {
            size_t sector = (t->target - 1) / (CAMP_TARGET_SECTOR / CAMP_TARGET_BLOCK);
            const TargetSector *state = &s->target_sectors[sector];
            if (!state->active && (state->misses < CAMP_TARGET_LIMIT(target_every) || t->target_dist * 2 + 1 < state->tried)) {   // a sector given up on is retried from a snapshot at least twice as close
                // Access evidence dominates; the learned rate breaks close ties.
                const double value = t->target_value * (1.0 + p / (1.0 + p)) /
                    ((1.0 + r->active) * (1.0 + state->misses)) *
                    (1.0 + 3.0 * state->remaining / CAMP_TARGET_SECTOR);   // a sector mostly unresolved is worth more than a nearly covered one
                if (!target || value > tp) { target = t; tp = value; }
            }
        }
        if (t->target_only || (floor >= 0 && tech_of(t->kind) != floor)) continue;
        if (!best || tier < best_tier ||
            (tier == best_tier && (p > bp || (p == bp && (t->key & 0xffffu) < (best->key & 0xffffu))))) {
            best = t;
            best_tier = tier;
            bp = p;
        }
    }
    if (target && (!best || (floor < 0 && s->launches % target_every == 1))) {
        if (targeted) *targeted = 1;
        s->why = "target";
        return target;
    }
    if (best) { s->pick_rate = bucket_rate(s, best); s->pick_region = region_factor(s, best); s->pick_priority = bp; s->pick_bonus = uncertainty(s, best); }
    s->why = floor >= 0 ? "floor" : best_tier == 0 ? "untouched region" : best_tier == 1 ? "best rate" : "dry retry";
    return best;
}
void stack_launched(Stack *s, const Task *t) {
    if (is_film(t)) return;
    s->launches++;
    s->picked[tech_of(t->kind)]++;
    s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)].launches++;
}
void stack_requeue(Stack *s, const Task *o, int shrink) {
    Task r = { .kind = o->kind, .movie = o->movie, .parent = o->uid, .pass = o->pass, .score = o->score, .key = o->key, .frame = o->frame,
               .first = o->first, .depth = o->depth, .shrink = shrink, .target_only = o->target_only };
    memcpy(r.snap, o->snap, sizeof r.snap);
    stack_push(s, &r, NULL);
}
void stack_result(Stack *s, Task *t, double cpu_secs, size_t boot_tasks) {
    if (is_film(t)) return;
    if (cpu_secs < 0.1) cpu_secs = 0.1;
    StackRegion *r = &s->region[(size_t)t->movie * STACK_REGIONS + region_of(t)];
    r->expected += bucket_rate(s, t) * cpu_secs; r->got += (double)t->gain;
    StackStat *st = &s->stat[tech_of(t->kind)][t->pass != 0][bucket(t->score)];
    if (s->aging > 0) st->bytes *= s->aging, st->secs *= s->aging;
    st->bytes += (double)t->gain; st->secs += cpu_secs; st->n++;
    // a snapshot that still gives is played again, other seeds (a fork exploration is deterministic: once is enough)
    if (!is_pads(t) || t->target_only) return;
    const int ordinary = t->pass + 1 < CAMP_RANDOM_PASSES &&
        (t->pass + 1 < (t->snap[0] ? CAMP_PROBE_RUNS : CAMP_RANDOM_PASSES) || t->gain >= CAMP_RANDOM_AGAIN);
    const int reserve = s->targets_enabled && !ordinary && t->kind == K_RANDOM && t->snap[0] && !s->sibling[t->movie] &&
        s->nt < s->max / 2;
    if (!ordinary && !reserve) return;
    Task n = { .kind = t->kind, .movie = t->movie, .parent = t->uid, .key = t->key, .frame = t->frame, .depth = t->depth, .target_only = reserve,
               .pass = t->pass + 1, .score = t->gain, .first = t->first + (t->snap[0] || t->kind == K_SPLICE ? 1u : (unsigned)boot_tasks) };
    memcpy(n.snap, t->snap, sizeof n.snap);
    stack_push(s, &n, NULL);
}
double stack_rate(const Stack *s, int tech) {
    double b = 0, c = 0;
    for (int r = 0; r < 2; r++) for (int k = 0; k < STACK_BUCKETS; k++) { b += s->stat[tech][r][k].bytes; c += s->stat[tech][r][k].secs; }
    return c > 0 ? b / c : 0;
}

// Text, one record per line, tab separated; groups by name, so that a changed movie list does not mix them up.
int stack_save(const Stack *s, const char *path) {
    char tmp[1300]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w"); if (!f) return 0;
    fprintf(f, "deepeel-stack 1\nnext\t%llu\t%llu\t%llu\t%llu\t%llu\n", s->next_id, s->launches, s->picked[0], s->picked[1], s->picked[2]);
    fprintf(f, "played\t%llu\t%llu\t%llu\t%llu\n", s->played[0], s->played[1], s->played[2], s->dropped);
    fprintf(f, "idle\t%llu\t%llu\n", s->picked[3], s->played[3]);
    fprintf(f, "identity\t%llu\nspill\t%lld\t%llu\t%llu\n", s->next_uid, s->spill_off, s->deferred, s->refilled);
    for (int k = 0; k < STACK_TECHS; k++) for (int r = 0; r < 2; r++) for (int b = 0; b < STACK_BUCKETS; b++) { const StackStat *st = &s->stat[k][r][b]; if (st->n) fprintf(f, "stat\t%d\t%d\t%d\t%.1f\t%.3f\t%u\n", k, r, b, st->bytes, st->secs, st->n); }
    for (size_t g = 0; g < s->ng; g++) {
        fprintf(f, "group\t%u\t%s\n", s->gsnap[g], s->name[g]);
        for (int i = 0; i < STACK_REGIONS; i++) { const StackRegion *r = &s->region[g * STACK_REGIONS + i]; if (r->expected > 0 || r->launches) fprintf(f, "region\t%d\t%.2f\t%.2f\t%s\t%u\n", i, r->got, r->expected, s->name[g], r->launches); }
    }
    for (size_t i = 0; i < s->target_sector_count; i++) {
        const TargetSector *state = &s->target_sectors[i];
        if (state->misses) fprintf(f, "target\t%zu\t%u\t%u\n", i, state->remaining, state->misses);
    }
    for (size_t i = 0; i < s->nt; i++) {
        const Task *t = &s->tk[i];
        const int done = t->done && !t->cut;
        if (t->kind == K_SCOUT || (done && !is_film(t))) continue;   // played items are in the coverage and the statistics; scouts are rebuilt
        char line[4096];
        if (task_line(s, t, done, line, sizeof line)) fputs(line, f);
    }
    if (fflush(f) || ferror(f)) { fclose(f); remove(tmp); return 0; }
    if (fclose(f) || rename(tmp, path)) { remove(tmp); return 0; }
    return 1;
}
static int group_of(const Stack *s, const char *name) { for (size_t g = 0; g < s->ng; g++) if (!strcmp(s->name[g], name)) return (int)g; return -1; }
static int split(char *line, char **v, int max) {   // tab-separated fields, empty ones kept
    int n = 0; line[strcspn(line, "\n")] = 0;
    while (n < max) { v[n++] = line; line = strchr(line, '\t'); if (!line) break; *line++ = 0; }
    return n;
}
// 0: not a record, or its movie or snapshot is gone
static int task_parse(const Stack *s, char **v, int n, Task *t, int *done) {
    if (n != 12 && n != 13 && n != 15) return 0;
    const int kind = atoi(v[1]), g = group_of(s, v[10]); struct stat sb;
    if (kind <= 0 || kind >= K_SCOUT || (kind == K_IDLE && !v[11][0]) || g < 0 || (v[11][0] && stat(v[11], &sb))) return 0;
    memset(t, 0, sizeof *t);
    t->kind = kind; t->movie = g; t->slot = -1;
    *done = atoi(v[2]); t->frame = (unsigned)strtoul(v[3], NULL, 10); t->pass = (unsigned)strtoul(v[4], NULL, 10); t->first = (unsigned)strtoul(v[5], NULL, 10);
    t->score = (size_t)strtoull(v[6], NULL, 10); t->depth = (unsigned)strtoul(v[7], NULL, 10); t->key = (unsigned)strtoul(v[8], NULL, 10); t->shrink = atoi(v[9]);
    snprintf(t->snap, sizeof t->snap, "%s", v[11]);
    t->target_only = n >= 13 && atoi(v[12]);
    if (n == 15) { t->uid = strtoull(v[13], NULL, 10); t->parent = strtoull(v[14], NULL, 10); }
    return 1;
}
// The overflow file is the truth about what waits on disk: a campaign killed after a deferral and before its next save
// has records the saved counters do not know of.
void stack_rescan(Stack *s) {
    FILE *f = s->spill[0] ? fopen(s->spill, "r") : NULL;
    if (!f) return;
    char *line = NULL, *v[16]; size_t cap = 0; ssize_t len; unsigned long long pending = 0;
    if (!fseeko(f, (off_t)s->spill_off, SEEK_SET))
        while ((len = getline(&line, &cap, f)) > 0 && line[len - 1] == '\n') {
            if (split(line, v, 16) != 15 || strcmp(v[0], "task")) continue;
            const unsigned long long uid = strtoull(v[13], NULL, 10);
            if (uid >= s->next_uid) s->next_uid = uid + 1;   // taken: a new task must not reuse it
            pending++;
        }
    if (!ferror(f) && pending > stack_on_disk(s)) s->deferred = s->refilled + pending;
    free(line); fclose(f);
}
size_t stack_refill(Stack *s) {
    if (!s->spill[0] || !stack_on_disk(s) || s->nt >= s->max) return 0;
    FILE *f = fopen(s->spill, "r");
    if (!f) return 0;
    char *line = NULL, *v[16]; size_t cap = 0, got = 0; ssize_t len = 0;
    if (fseeko(f, (off_t)s->spill_off, SEEK_SET)) { fclose(f); return 0; }
    while (s->nt < s->max && (len = getline(&line, &cap, f)) > 0 && line[len - 1] == '\n') {   // a line still being written waits
        s->spill_off += len;
        const int n = split(line, v, 16);
        Task item; int done;
        // a record cut short by a crash was never counted, and the task that produced it runs again: skip it
        if (strcmp(v[0], "task") || n != 15) continue;
        s->refilled++;
        if (!task_parse(s, v, n, &item, &done)) {
            const Task bad = { 0 };
            lost(s, &bad);
            continue;
        }
        Task *t = &s->tk[s->nt++];
        *t = item;
        if (t->uid >= s->next_uid) s->next_uid = t->uid + 1;
        event(s, t, "refilled");
        got++;
    }
    // everything was read and nothing more can come: the counters must not keep waiting for cut lines
    if (len < 0 && !ferror(f) && stack_on_disk(s)) {
        fprintf(stderr, "deepeel auto: %llu deferred items are missing from %s\n", stack_on_disk(s), s->spill);
        s->dropped += stack_on_disk(s);
        s->refilled = s->deferred;
    }
    free(line); fclose(f);
    return got;
}
size_t stack_load(Stack *s, const char *path) {
    FILE *f = fopen(path, "r"); if (!f) return 0;
    char *line = NULL; size_t cap = 0, got = 0, gone = 0; char *v[16];
    if (getline(&line, &cap, f) < 0 || strcmp(line, "deepeel-stack 1\n")) { free(line); fclose(f); return 0; }
    while (getline(&line, &cap, f) > 0) {
        const int n = split(line, v, 16);
        if (!strcmp(v[0], "next") && n == 6) { s->next_id = strtoull(v[1], NULL, 10); s->launches = strtoull(v[2], NULL, 10); for (int k = 0; k < 3; k++) s->picked[k] = strtoull(v[3 + k], NULL, 10); }
        else if (!strcmp(v[0], "idle") && n == 3) {
            s->picked[3] = strtoull(v[1], NULL, 10);
            s->played[3] = strtoull(v[2], NULL, 10);
        }
        else if (!strcmp(v[0], "target") && n == 4) {
            unsigned long long i = strtoull(v[1], NULL, 10);
            unsigned remaining = (unsigned)strtoul(v[2], NULL, 10);
            unsigned misses = (unsigned)strtoul(v[3], NULL, 10);
            if (i < s->target_sector_count && remaining <= CAMP_TARGET_SECTOR && misses <= CAMP_TARGET_LIMIT(2))
                s->target_sectors[i] = (TargetSector){ remaining, misses, 0, 0 };
        }
        else if (!strcmp(v[0], "played") && n == 5) { for (int k = 0; k < 3; k++) s->played[k] = strtoull(v[1 + k], NULL, 10); s->dropped = strtoull(v[4], NULL, 10); }
        else if (!strcmp(v[0], "stat") && n == 7) {
            const unsigned k = (unsigned)atoi(v[1]), r = (unsigned)atoi(v[2]), b = (unsigned)atoi(v[3]);
            if (k < STACK_TECHS && r < 2 && b < STACK_BUCKETS) s->stat[k][r][b] = (StackStat){ atof(v[4]), atof(v[5]), (unsigned)atoi(v[6]) };
        } else if (!strcmp(v[0], "group") && n == 3) { const int g = group_of(s, v[2]); if (g >= 0) s->gsnap[g] = (unsigned)strtoul(v[1], NULL, 10); }
        else if (!strcmp(v[0], "region") && (n == 5 || n == 6)) { const int g = group_of(s, v[4]), i = atoi(v[1]); if (g >= 0 && i >= 0 && i < STACK_REGIONS) s->region[(size_t)g * STACK_REGIONS + i] = (StackRegion){ atof(v[2]), atof(v[3]), n == 6 ? (unsigned)strtoul(v[5], NULL, 10) : 0, 0 }; }
        else if (!strcmp(v[0], "identity") && n == 2) s->next_uid = strtoull(v[1], NULL, 10);
        else if (!strcmp(v[0], "spill") && n == 4) { s->spill_off = strtoll(v[1], NULL, 10); s->deferred = strtoull(v[2], NULL, 10); s->refilled = strtoull(v[3], NULL, 10); }
        else if (!strcmp(v[0], "task")) {
            Task item; int done;
            if (!task_parse(s, v, n, &item, &done)) { gone++; continue; }
            if (!item.uid) item.uid = s->next_uid++;   // a stack written before tasks had an identity
            if (item.uid >= s->next_uid) s->next_uid = item.uid + 1;
            if (s->nt < s->max) {
                Task *t = &s->tk[s->nt++];
                *t = item; t->done = done; got++;
                event(s, t, "restored");
            } else if (!done && spill_append(s, &item)) event(s, &item, "deferred");
            else lost(s, &item);
        }
    }
    if (gone) fprintf(stderr, "deepeel auto: %zu saved items dropped (their movie or snapshot is gone)\n", gone);
    s->dropped += gone;
    free(line); fclose(f);
    return got;
}
