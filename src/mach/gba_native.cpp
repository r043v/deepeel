// gba_native.cpp: the blocks compiled while a Game Boy Advance program runs.
//
// A background worker turns the straight runs the machines ask for into one C file, compiles
// it with the system compiler and loads it. A site (an address and an instruction) is shared
// by every machine of the cartridge; each machine keeps what it knows of it in its own cache
// and reads the compiled code through it. Modules are never unloaded: a machine may still be
// in one.
#include "gba_native.h"
#include "gba_native_emit.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>
#include <dlfcn.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

struct GbaNativeSite {
    std::atomic<uintptr_t> step{0}, block{0};
    std::atomic<unsigned> raw{0};   // bits 0..15: 0 not an entry, else 1 + n for a block of n; bit 16: a run starts here; bit 17: a run ends here
    bool covered = false;           // a run the compiler was told about holds this instruction
    bool queued = false;            // a run starting here was asked for, with `word` first
    bool stale = false;             // the code in RAM changed since: it is asked for again
    uint32_t word = 0;
};

struct Unit {
    uint32_t tag;
    bool rom;
    std::vector<uint32_t> words;
    std::vector<GbaNativeSite *> sites;
};

// What a module exports: its units, in the order they were asked for.
struct Module {
    struct dp_unit {
        int (*step)(void *);
        int (*block)(void *);
        unsigned length;
    };
    void *handle = nullptr;
    const dp_unit *units = nullptr;
    long ms = 0;
};

namespace {
constexpr size_t batch_steps = 2048;
unsigned g_abi = 0;

// The compiler at work, so that closing does not wait for code nobody will run.
struct Running {
    std::mutex lock;
    pid_t group = 0;   // the driver and its passes
    bool stop = false;
};

uint64_t key_of(uint32_t tag, uint32_t word) { return uint64_t(word) << 32 | tag; }

Module compile(const std::vector<Unit *> &batch, Running &running) {
    const char *tmp = getenv("TMPDIR");
    std::string dir = std::string(tmp && *tmp ? tmp : "/tmp") + "/deepeel-gba-XXXXXX";
    if (!mkdtemp(&dir[0])) return {};
    const std::string source = dir + "/blocks.c", module = dir + "/blocks.so";
    std::vector<GbaNativeUnit> units;
    size_t instructions = 0;
    for (const Unit *u : batch) {
        units.push_back({u->tag & ~1u, (u->tag & 1) != 0, u->rom, u->words});
        instructions += u->words.size();
    }
    Module m;
    const auto started = std::chrono::steady_clock::now();
    if (FILE *f = fopen(source.c_str(), "w")) {
        // A full disk would leave a cut source: give up on the batch, not on each unit in turn.
        const bool written = fputs(gba_native_module(units).c_str(), f) >= 0;
        if (fclose(f) || !written) {
            fprintf(stderr, "gba native: cannot write %s: %s\n", source.c_str(), strerror(errno));
            unlink(source.c_str());
            rmdir(dir.c_str());
            return m;
        }
        const char *args[] = {DP_CC, "-std=gnu11", "-O1", "-fPIC", "-shared", "-fno-semantic-interposition", "-fno-plt",
                              "-fno-asynchronous-unwind-tables", "-fno-stack-protector",
                              "-I" DP_GBA_NATIVE_INC "/gba/runtime", "-I" DP_GBA_NATIVE_INC "/common/runtime",
                              source.c_str(), "-o", module.c_str(), "-Wl,-Bsymbolic", nullptr};
        pid_t pid;
        posix_spawnattr_t own;
        posix_spawnattr_init(&own);
        posix_spawnattr_setflags(&own, POSIX_SPAWN_SETPGROUP);
        const bool spawned = !posix_spawn(&pid, DP_CC, nullptr, &own, const_cast<char **>(args), environ);
        posix_spawnattr_destroy(&own);
        bool stopped = false;
        if (spawned) {
            {
                std::lock_guard<std::mutex> guard(running.lock);
                running.group = pid;
                if (running.stop) kill(-pid, SIGTERM);
            }
            siginfo_t ended;
            while (waitid(P_PID, (id_t)pid, &ended, WEXITED | WNOWAIT) < 0 && errno == EINTR) {}
            {   // forgotten before it is reaped: the number cannot be someone else's yet
                std::lock_guard<std::mutex> guard(running.lock);
                running.group = 0;
                stopped = running.stop;
            }
            int status;
            pid_t done;
            do done = waitpid(pid, &status, 0); while (done < 0 && errno == EINTR);
            if (done == pid && status == 0) {
                m.handle = dlopen(module.c_str(), RTLD_NOW | RTLD_LOCAL);
                if (m.handle) {
                    m.units = (const Module::dp_unit *)dlsym(m.handle, "dp_units");
                    unsigned (*count)(void) = (unsigned (*)(void))dlsym(m.handle, "dp_count");
                    unsigned (*abi)(void) = (unsigned (*)(void))dlsym(m.handle, "dp_abi");
                    if (!m.units || !count || !abi || count() != batch.size() || abi() != g_abi) {
                        fprintf(stderr, "gba native: a module does not match the machine\n");
                        dlclose(m.handle);
                        m.handle = nullptr;
                    }
                } else fprintf(stderr, "gba native: %s\n", dlerror());
            } else if (stopped) {
                // interrupted by the close
            } else if (batch.size() > 1)
                fprintf(stderr, "gba native: %s failed on %zu units (%zu instructions): isolated below\n", DP_CC,
                        batch.size(), instructions);
            else
                fprintf(stderr, "gba native: %s failed on the run at %08x (%zu instructions), which stays with the core; "
                                "set DP_GBA_NATIVE_KEEP to keep its source\n", DP_CC, batch[0]->tag & ~1u, instructions);
        }
    }
    m.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    // A failed run stays with the core: its source tells why, kept on request.
    if (getenv("DP_GBA_NATIVE_KEEP")) {
        if (!m.handle) fprintf(stderr, "gba native: source kept in %s\n", dir.c_str());
    } else { unlink(source.c_str()); unlink(module.c_str()); rmdir(dir.c_str()); }
    return m;
}

void fill(GbaSite *out, GbaNativeSite *s) {
    const unsigned raw = s->raw.load(std::memory_order_acquire);
    out->step = reinterpret_cast<GbaRun>(s->step.load(std::memory_order_acquire));
    out->block = reinterpret_cast<GbaRun>(s->block.load(std::memory_order_acquire));
    out->length = (raw & 0xffffu) ? (raw & 0xffffu) - 1 : 0;
    out->entry = (raw >> 16) & 1;
    out->last = (raw >> 17) & 1;
}
} // namespace

struct GbaNative {
    std::mutex lock;
    std::condition_variable ready;
    bool stop = false, broken = false;
    unsigned failures = 0;
    std::unordered_map<uint64_t, GbaNativeSite *> sites;
    std::deque<Unit> queue, taken;   // asked for; taken by the worker
    std::vector<void *> modules;
    size_t failed = 0, instructions = 0, pending = 0;   // pending: asked for and not compiled yet
    long ms = 0;
    std::thread worker;
    Running running;

    GbaNativeSite *site(uint32_t tag, uint32_t word) {
        auto &s = sites[key_of(tag, word)];
        if (!s) s = new GbaNativeSite;
        return s;
    }

    // The compiled code reaches the sites: the steps of the inner instructions first, the
    // entry (its block, then its step) last: the machines come in from the step.
    void publish(Unit &u, const Module::dp_unit *rows) {
        for (size_t k = u.words.size(); k-- > 0;) {
            auto *site = u.sites[k];
            const auto &row = rows[k];
            if (!k || row.block) {
                site->block.store((uintptr_t)row.block, std::memory_order_release);
                unsigned flags = (1u << 16) | (u.words.size() == 1 ? 1u << 17 : 0);
                unsigned old = site->raw.load(std::memory_order_relaxed);
                while (!site->raw.compare_exchange_weak(old, (old & (1u << 17)) | flags | (row.length + 1),
                                                       std::memory_order_release, std::memory_order_relaxed)) {}
            }
            site->step.store((uintptr_t)row.step, std::memory_order_release);
        }
        instructions += u.words.size();
    }

    // One module per batch; a batch the compiler refuses is compiled unit by unit, so that
    // one run the emitter cannot write leaves the others to the machines.
    void build(std::vector<Unit *> batch) {
        Module m = compile(batch, running);
        if (!m.handle) {
            std::lock_guard<std::mutex> guard(running.lock);
            if (running.stop) { settled(batch.size()); return; }
        }
        if (m.handle) {
            auto *rows = m.units;
            for (Unit *u : batch) {
                publish(*u, rows);
                rows += u->words.size();
            }
            failures = 0;
            settled(batch.size());
            modules.push_back(m.handle);
            ms += m.ms;
            fprintf(stderr, "gba native: module=%zu units=%zu compiled in %ld ms\n", modules.size(), batch.size(), m.ms);
            return;
        }
        if (batch.size() == 1) {
            failed++;
            settled(1);
            if (++failures >= 8 && !broken) {
                broken = true;
                fprintf(stderr, "gba native: the compiler refused eight runs in a row, the rest stays with the core\n");
            }
            return;
        }
        for (Unit *u : batch) build({u});
    }

    // A batch is compiled (or given up): who waits for the code is told.
    void settled(size_t n) {
        std::lock_guard<std::mutex> guard(lock);
        pending -= n;
        ready.notify_all();
    }

    void run() {
        for (;;) {
            std::unique_lock<std::mutex> guard(lock);
            ready.wait(guard, [&] { return stop || !queue.empty(); });
            if (stop) return;   // what is still queued has nobody left to run it
            // Group the runs discovered on the same loop.
            ready.wait_for(guard, std::chrono::milliseconds(2), [&] { return stop; });
            std::vector<Unit *> batch;
            size_t steps = 0;
            while (!queue.empty() && (batch.empty() || steps + queue.front().words.size() <= batch_steps)) {
                steps += queue.front().words.size();
                taken.push_back(std::move(queue.front()));
                queue.pop_front();
                batch.push_back(&taken.back());
            }
            if (broken) { failed += batch.size(); pending -= batch.size(); ready.notify_all(); continue; }
            guard.unlock();
            build(batch);
        }
    }
};

GbaNative *gba_native_open(unsigned abi) {
    g_abi = abi;
    auto n = new(std::nothrow) GbaNative;
    if (!n) return nullptr;
    try {
        n->worker = std::thread(&GbaNative::run, n);
        return n;
    } catch (...) {
        delete n;
    }
    fprintf(stderr, "gba native: worker unavailable\n");
    return nullptr;
}

int gba_native_site(GbaNative *n, uint32_t tag, uint32_t word, GbaSite *out) {
    std::lock_guard<std::mutex> guard(n->lock);
    GbaNativeSite *s = n->site(tag, word);
    out->site = s;
    // Unknown, or changed since it was compiled: the machine asks for it.
    if (s->stale || !s->covered) return -1;
    if (!s->step.load(std::memory_order_acquire)) return 0;
    fill(out, s);
    return 1;
}

int gba_native_poll(GbaSite *out) {
    GbaNativeSite *s = (GbaNativeSite *)out->site;
    if (!s->step.load(std::memory_order_acquire)) return 0;
    fill(out, s);
    return 1;
}

void gba_native_request(GbaNative *n, uint32_t tag, const uint32_t *words, unsigned count, int rom) {
    if (!count) return;
    std::lock_guard<std::mutex> guard(n->lock);
    const unsigned size = (tag & 1) ? 2u : 4u;
    Unit u;
    u.tag = tag;
    u.rom = rom != 0;
    u.words.assign(words, words + count);
    for (unsigned k = 0; k < count; k++) {
        GbaNativeSite *s = n->site(((tag & ~1u) + k * size) | (tag & 1u), words[k]);
        s->covered = true;
        u.sites.push_back(s);
    }
    // One run per entry and first instruction; again only when the entry was found stale.
    const bool again = u.sites[0]->stale;
    u.sites[0]->stale = false;
    if (u.sites[0]->queued && u.sites[0]->word == words[0] && !again) return;
    u.sites[0]->queued = true;
    u.sites[0]->word = words[0];
    // The last instruction is one the kernel steps in at: it starts a run of its own.
    if (count > 1) {
        GbaNativeSite *last = u.sites.back();
        last->raw.fetch_or(1u << 17, std::memory_order_relaxed);
    }
    n->pending++;
    n->queue.push_back(std::move(u));
    n->ready.notify_one();
}

void gba_native_stale(GbaNative *n, GbaNativeSite *s) {
    std::lock_guard<std::mutex> guard(n->lock);
    s->stale = true;
}


void gba_native_settle(GbaNative *n) {
    std::unique_lock<std::mutex> guard(n->lock);
    n->ready.wait(guard, [&] { return !n->pending; });
}

void gba_native_close(GbaNative *n) {
    if (!n) return;
    {
        std::lock_guard<std::mutex> guard(n->lock);
        n->stop = true;
    }
    {
        std::lock_guard<std::mutex> guard(n->running.lock);
        n->running.stop = true;
        if (n->running.group) kill(-n->running.group, SIGTERM);
    }
    n->ready.notify_all();
    if (n->worker.joinable()) n->worker.join();
    if (n->modules.size() || n->failed || n->taken.size())
        fprintf(stderr, "gba native: modules=%zu units=%zu instructions=%zu failed=%zu compiled in %ld ms\n",
                n->modules.size(), n->taken.size(), n->instructions, n->failed, n->ms);
    for (void *h : n->modules) dlclose(h);
    for (auto &item : n->sites) delete item.second;
    delete n;
}
