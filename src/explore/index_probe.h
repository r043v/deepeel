#pragma once
// Private kernel helpers. A trial has no CopyObs, queue, recorder or coverage writer.
typedef struct {
    DpMachine *m;
    const IndexSite *site;
    int64_t pc;
    unsigned expected, loaded, n;
    size_t reads[32];
    int64_t path[128];
    unsigned steps, consumer_step;
} IndexTrace;

static void index_read(void *user, uint32_t addr, uint8_t value) {
    IndexTrace *t = user;
    if (t->pc < 0) return;
    if (!t->loaded) {
        if ((size_t)t->pc == t->site->load && addr == t->site->addr && value == t->expected)
            t->loaded = 1;
        return;
    }
    if (!t->n && (size_t)t->pc != t->site->reader) return;
    int64_t k = t->m->rom_index(t->m, addr);
    if (k >= 0 && t->n < 32) t->reads[t->n++] = (size_t)k;
}

static void index_trace(DpMachine *m, IndexTrace *t) {
    static const DpObservers probe = { .on_read = index_read };
    m->observe(m, &probe, t);
    for (unsigned step = 0; step < 128 && t->n < 32; step++) {
        t->pc = m->rom_index(m, m->pc(m));
        if (!m->run(m) || !t->loaded) break;
        t->path[t->steps++] = t->pc;
        if (!t->n) {
            if (step >= INDEX_WINDOW) break;
        } else if (!t->consumer_step) t->consumer_step = t->steps;
    }
}

static void index_record(IndexLab *lab, const IndexTrace *base, const IndexTrace *test,
                         const DpCoreResult *loc, uint64_t frame) {
    if (!test->n || test->reads[0] == base->reads[0]) { lab->rejected++; return; }
    // Compare aligned paths only. Keep the first divergent ROM PC after
    // the consumer if it never occurred anywhere in the control trace.
    unsigned i = 0;
    while (i < base->steps && i < test->steps && base->path[i] == test->path[i]) i++;
    if (i >= test->consumer_step && test->consumer_step == base->consumer_step &&
        i < base->steps && i < test->steps && base->path[i] >= 0 && test->path[i] >= 0 &&
        (uint64_t)test->path[i] < loc->rom_size) {
        size_t k = (size_t)test->path[i];
        unsigned b = 0;
        while (b < base->steps && base->path[b] != test->path[i]) b++;
        if (b == base->steps && !(__atomic_load_n(&loc->flags[k], __ATOMIC_RELAXED) & SNAP_OBSERVED)) {
            if (lab->count == INDEX_HINTS) lab->saturated++;
            else lab->hints[lab->count++] = (IndexHint){k, (unsigned)(test->site - lab->sites),
                                                        test->expected, i - test->consumer_step, frame, 1};
        }
    }
    // A changed address at the same consumer is required even for a downstream hint.
    for (unsigned j = 0; j < test->n; j++) {
        size_t k = test->reads[j];
        if (k >= loc->rom_size || (__atomic_load_n(&loc->flags[k], __ATOMIC_RELAXED) & SNAP_OBSERVED)) continue;
        unsigned b = 0;
        while (b < base->n && base->reads[b] != k) b++;
        if (b < base->n) continue;
        if (lab->count == INDEX_HINTS) { lab->saturated++; break; }
        lab->hints[lab->count++] = (IndexHint){k, (unsigned)(test->site - lab->sites),
                                               test->expected, j, frame, 0};
        break;
    }
}

// A separate thread owns the clone, including thread-local emulators. The
// natural worker waits during a batch, so it never observes partial results.
typedef struct IndexRunner {
    pthread_mutex_t mutex;
    pthread_cond_t cv;
    pthread_t thread;
    Worker *worker;
    DpMachine *machine;
    IndexLab *lab;
    IndexSite *site;
    unsigned first;
    uint64_t frame;
    int stop;
} IndexRunner;

static void index_batch(IndexRunner *r) {
    Worker *w = r->worker;
    IndexLab *lab = r->lab;
    DpMachine *m = r->machine;
    IndexSite *s = r->site;
    unsigned v = r->first;
    uint64_t frame = r->frame;
    int unbounded = w->sh->cfg->unbounded;
    static const DpObservers silent = {0};
    m->observe(m, &silent, NULL);
    m->load(m, lab->state);
    if (m->rom_index(m, m->pc(m)) != (int64_t)s->load ||
        m->rom_index(m, s->addr) >= 0 || ridx(m, s->addr) != s->physical) {
        lab->rejected++;
        return;
    }
    int prior = m0_cov_suspect;
    m0_cov_suspect = 1;
    IndexTrace base = { .m = m, .site = s, .expected = m->fetch(m, s->addr) };
    index_trace(m, &base);
    if (!base.n) { lab->rejected++; s->exhausted = 1; }
    IndexTrace test;
    for (; base.n && v < s->hi && !__atomic_load_n(&w->sh->halt, __ATOMIC_RELAXED); v++) {
        if (!index_missing(s, v)) continue;
        if (!unbounded && lab->trials >= INDEX_TRIALS) { lab->saturated++; break; }
        s->tried[v >> 6] |= index_bit(v);
        lab->trials++;
        m->load(m, lab->state);
        m->poke(m, s->addr, (uint8_t)v);
        test = (IndexTrace){ .m = m, .site = s, .expected = v };
        index_trace(m, &test);
        index_record(lab, &base, &test, &w->loc, frame);
    }
    s->exhausted = 1;
    m->observe(m, &silent, NULL);
    m0_cov_suspect = prior;
}

static void *index_thread(void *arg) {
    IndexRunner *r = arg;
    DpMachine *m = r->machine;
    m0_cov_suspect = 1;
    int ready = (!m->attach || m->attach(m)) && m->state_bytes &&
        m->state_bytes(m) == r->worker->sh->sbytes && m->load && m->poke && m->observe;
    pthread_mutex_lock(&r->mutex);
    for (;;) {
        while (!r->site && !r->stop) pthread_cond_wait(&r->cv, &r->mutex);
        if (r->stop) break;
        if (ready) index_batch(r);
        else r->lab->unavailable = 1;
        r->site = NULL;
        pthread_cond_signal(&r->cv);
    }
    pthread_mutex_unlock(&r->mutex);
    m->close(m);
    return NULL;
}

static IndexRunner *index_start(Worker *w, IndexLab *lab) {
    IndexRunner *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->worker = w;
    r->lab = lab;
    r->machine = w->m->clone(w->m, 1);
    if (!r->machine) goto fail;
    if (pthread_mutex_init(&r->mutex, NULL)) goto close;
    if (pthread_cond_init(&r->cv, NULL)) goto mutex;
    if (!pthread_create(&r->thread, NULL, index_thread, r)) return r;
    pthread_cond_destroy(&r->cv);
mutex:
    pthread_mutex_destroy(&r->mutex);
close:
    r->machine->close(r->machine);
fail:
    free(r);
    return NULL;
}

static void index_stop(IndexRunner *r) {
    if (!r) return;
    pthread_mutex_lock(&r->mutex);
    r->stop = 1;
    pthread_cond_signal(&r->cv);
    pthread_mutex_unlock(&r->mutex);
    pthread_join(r->thread, NULL);
    pthread_cond_destroy(&r->cv);
    pthread_mutex_destroy(&r->mutex);
    free(r);
}

// Called immediately before the natural load. Compare against an unmodified
// replay at the same PC. No speculative execution can spawn a child.
static void index_probe(Worker *w, IndexLab *lab, size_t load, uint64_t frame, int unbounded) {
    unsigned *slot = &lab->pending[load % INDEX_SITES];
    if (!*slot || lab->unavailable) return;
    IndexSite *s = &lab->sites[*slot - 1];
    if (s->load != load) return;
    *slot = 0;
    DpMachine *m = w->m;
    if (m->rom_index(m, s->addr) >= 0 || ridx(m, s->addr) != s->physical) return;
    if (!unbounded && lab->trials >= INDEX_TRIALS) { lab->saturated++; s->exhausted = 1; return; }
    unsigned v = s->lo + 1;
    while (v < s->hi && !index_missing(s, v)) v++;
    if (v >= s->hi) { s->exhausted = 1; return; }
    if (!lab->state) lab->state = malloc(w->sh->sbytes);
    if (!lab->runner) lab->runner = index_start(w, lab);
    IndexRunner *r = lab->runner;
    if (!lab->state || !r) { lab->unavailable = 1; return; }
    m->save(m, lab->state);
    pthread_mutex_lock(&r->mutex);
    r->site = s;
    r->first = v;
    r->frame = frame;
    pthread_cond_signal(&r->cv);
    while (r->site) pthread_cond_wait(&r->cv, &r->mutex);
    pthread_mutex_unlock(&r->mutex);
}

static void index_publish(FILE *f, const IndexLab *lab, const DpCoreResult *loc, uint64_t since) {
    for (unsigned i = 0; i < lab->count; i++) {
        const IndexHint *h = &lab->hints[i];
        const IndexSite *s = &lab->sites[h->site];
        if (s->frame < since || (s->seen[h->value >> 6] & index_bit(h->value)) ||
            (__atomic_load_n(&loc->flags[h->target], __ATOMIC_RELAXED) & SNAP_OBSERVED)) continue;
        uint32_t pad = h->value > s->last ? s->pad_up : s->pad_down;
        fprintf(f, "%c %zx %zx %zx %x %x %u %u %u %u %x suspect\n", h->branch ? 'J' : 'I', h->target, s->reader,
                s->load, s->addr, s->physical, s->lo, s->hi, h->value, h->follow, pad);
    }
}
