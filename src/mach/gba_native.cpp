// Specialize hot instructions without moving the observer boundary.
#include "gba_native.h"
#include "emitter.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <dlfcn.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
using m0boy::armv4t::LocalAlu;
namespace {
constexpr unsigned capacity = 16384, threshold = 64, batch = 128;
struct Site {
    std::atomic<uint64_t> key{};
    std::atomic<unsigned> hits{};
    std::atomic<GbaOp> run{};
};
bool decode(uint64_t key, Armv4tArm &op) {
    // Register shifts require an extra internal cycle.
    return LocalAlu::decode(key & 1, key >> 32, op) && op.rs == A4_NONE;
}

void *compile(const std::vector<Site *> &sites) {
    char dir[] = "/tmp/deepeel-gba-XXXXXX";
    if (!mkdtemp(dir)) return nullptr;
    std::string source = std::string(dir) + "/ops.c", module = source + ".so";
    FILE *f = fopen(source.c_str(), "w");
    void *handle = nullptr;
    if (f) {
        fputs("#include \"armv4t_exec.h\"\n", f);
        unsigned i = 0;
        for (auto site : sites) {
            uint64_t key = site->key;
            uint32_t pc = uint32_t(key) & ~1u;
            Armv4tArm op{};
            decode(key, op);
            LocalAlu local;
            auto body = local.emit(op, pc);
            body += local.spill(pc + (key & 1 ? 2 : 4));
            fprintf(f, "void op%u(void *p){Armv4tState *cpu=p;\n%s}\n", i++, body.c_str());
        }
        const char *args[] = {DP_CC, "-O2", "-shared", "-fPIC", "-I" DP_ARM_HEADERS,
                              source.c_str(), "-o", module.c_str(), nullptr};
        pid_t pid;
        if (!fclose(f) && !posix_spawn(&pid, DP_CC, nullptr, nullptr, const_cast<char **>(args), environ)) {
            int status;
            pid_t done;
            do done = waitpid(pid, &status, 0); while (done < 0 && errno == EINTR);
            if (done == pid && status == 0) {
                handle = dlopen(module.c_str(), RTLD_NOW | RTLD_LOCAL);
                if (!handle) fprintf(stderr, "gba native: %s\n", dlerror());
            }
        }
    }
    unlink(source.c_str());
    unlink(module.c_str());
    rmdir(dir);
    return handle;
}
}

struct GbaNative {
    Site table[capacity];
    std::mutex lock;
    std::condition_variable ready;
    bool stop = false;
    std::vector<Site *> pending;
    std::vector<void *> modules;
    std::atomic<unsigned> overflow{};
    std::thread worker;

    void build() {
        for (;;) {
            std::unique_lock guard(lock);
            ready.wait(guard, [&]{ return stop || !pending.empty(); });
            if (stop) return;
            // Group instructions reaching the threshold on the same loop.
            if (ready.wait_for(guard, std::chrono::milliseconds(2), [&]{ return stop; })) return;
            auto end = pending.begin() + std::min(pending.size(), size_t(batch));
            std::vector<Site *> sites(pending.begin(), end);
            pending.erase(pending.begin(), end);
            guard.unlock();
            auto handle = compile(sites);
            if (!handle) {
                fprintf(stderr, "gba native: compilation/load failed, continuing with gba_step core\n");
                return;
            }
            modules.push_back(handle);
            unsigned i = 0, thumb = 0, ram = 0;
            for (auto site : sites) {
                auto name = "op" + std::to_string(i++);
                auto fn = reinterpret_cast<GbaOp>(dlsym(handle, name.c_str()));
                if (!fn) { fprintf(stderr, "gba native: %s\n", dlerror()); continue; }
                thumb += site->key & 1;
                ram += uint32_t(site->key) < 0x08000000;
                // Immutable until the last clone closes.
                site->run.store(fn, std::memory_order_release);
            }
            fprintf(stderr, "gba native: module=%zu sites=%u thumb=%u ram=%u threshold=%u\n",
                    modules.size(), i, thumb, ram, threshold);
        }
    }
};

GbaNative *gba_native_open() {
    auto n = new(std::nothrow) GbaNative;
    if (n) {
        try {
            n->pending.reserve(capacity);
            n->worker = std::thread(&GbaNative::build, n);
            return n;
        } catch (...) { delete n; }
    }
    fprintf(stderr, "gba native: worker unavailable\n");
    return nullptr;
}

GbaOp gba_native_lookup(GbaNative *n, uint32_t pc, uint32_t word) {
    uint64_t key = uint64_t(word) << 32 | pc;
    unsigned index = ((pc ^ word) * 2654435761u) >> 18;
    for (unsigned i = 0; i < 8; ++i) {
        auto &site = n->table[(index + i) % capacity];
        uint64_t k = site.key.load(std::memory_order_relaxed);
        if (!k && site.key.compare_exchange_strong(k, key)) k = key;
        if (k != key) continue;
        if (auto fn = site.run.load(std::memory_order_acquire)) return fn;
        if (site.hits.load(std::memory_order_relaxed) < threshold &&
            site.hits.fetch_add(1, std::memory_order_relaxed) == threshold - 1) {
            Armv4tArm op{};
            if (decode(key, op)) {
                std::lock_guard guard(n->lock);
                n->pending.push_back(&site);
                n->ready.notify_one();
            }
        }
        return nullptr;
    }
    n->overflow.store(1, std::memory_order_relaxed);
    return nullptr;
}

void gba_native_close(GbaNative *n) {
    if (!n) return;
    { std::lock_guard guard(n->lock); n->stop = true; }
    n->ready.notify_one();
    n->worker.join();
    for (auto h : n->modules) dlclose(h);
    if (n->overflow) fprintf(stderr, "gba native: site table saturated, using interpreter for misses\n");
    delete n;
}
