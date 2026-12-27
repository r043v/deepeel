#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

#ifdef SATURN_HAS_SH2_CORES
enum { BASE = 0x06004000, TAG = 16 };

// Use the machine's tagged snapshots to start at a sampled IRQ boundary.
static int exercise(SaturnImage *image, unsigned side)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    const DpPlatformHooks *hooks = dp_saturn_hooks();
    const unsigned source = side ? SATURN_IRQ_SLAVE_VBLANK : 0;
    const unsigned id = side * 32 + source, vector = side ? 0x43 : 0x40;
    const unsigned handler = side ? 0x140 : 0x120;
    const unsigned start = BASE + side * 0x80, stack = BASE + 0x4000;
    const size_t size = m->state_bytes(m);
    uint8_t *initial = malloc(size), *variant = malloc(size);
    CHECK(initial && variant);
    for (unsigned i = 0; i < 4; ++i)
        m->poke(m, BASE + 0x1000 + vector * 4 + i, (BASE + handler) >> (24 - 8 * i));
    m->save(m, initial);
    CHECK(initial[TAG-1] == '1' && size >= TAG + offsetof(SaturnState, cart_ram));
    SaturnState *hw = (SaturnState *)(initial + TAG);
    hw->slave_on = side;
    hw->slave_wait = 0;
    memset(hw->scu + 0xa0, 0, 4);
    SaturnSh2 *sh = &hw->sh2[side];
    sh->cpu = (SaturnCpu){ .pc = start, .vbr = BASE + 0x1000 };
    sh->cpu.r[15] = stack;
    sh->irq_pending = 1u << source;
    sh->irq_pipe = 1;
    if (side) {
        // Both lines active: postponing one must leave the other armed.
        SaturnSh2 master = hw->sh2[0];
        hw->sh2[0].cpu.sr = 0;
        hw->sh2[0].irq_pending = hw->sh2[0].irq_pipe = 1;
        m->load(m, initial);
        const uint64_t both = 1 | (UINT64_C(1) << id);
        CHECK(hooks->irq_source_ready(NULL, m) == both);
        for (unsigned target = 0; target < 2; ++target) {
            unsigned selected = target ? id : 0;
            CHECK(hooks->irq_source_alt(NULL, m, selected, 1, variant));
            CHECK(hooks->irq_source_ready(NULL, m) == both);
            m->load(m, variant);
            CHECK(hooks->irq_source_ready(NULL, m) == (both ^ (UINT64_C(1) << selected)));
            m->load(m, initial);
        }
        hw->sh2[0] = master;
    }
    for (unsigned delay = 0; delay <= 3; ++delay) {
        m->load(m, initial);
        CHECK(hooks->irq_source_ready(NULL, m) == (UINT64_C(1) << id));
        if (delay) {
            CHECK(hooks->irq_source_alt(NULL, m, id, delay, variant));
            CHECK(hooks->irq_source_ready(NULL, m) == (UINT64_C(1) << id));
            m->load(m, variant);
            CHECK(!hooks->irq_source_ready(NULL, m));
        }
        for (int i = 0; i < 40; ++i) CHECK(m->run(m));
        m->save(m, variant);
        SaturnState *end = (SaturnState *)(variant + TAG);
        const SaturnCpu *cpu = &end->sh2[side].cpu;
        fprintf(stderr, "side %u delay %u events %u vector %x return %x pc %x r1 %x r2 %x\n",
                side, delay, end->ev_n, end->ev[0][2], end->ev[0][3], cpu->pc, cpu->r[1], cpu->r[2]);
        CHECK(end->ev_n == 1 && end->ev[0][1] == source && end->ev[0][2] == vector);
        CHECK(end->ev[0][3] == start + 2 * delay);
        CHECK(cpu->r[1] == 1 && cpu->r[2] == 1 && cpu->r[15] == stack);
        CHECK(cpu->sr == 0 && cpu->pc >= end->ev[0][3] && cpu->pc < start + 0x80);
        CHECK(!end->sh2[side].irq_hold && !(end->sh2[side].irq_pending & (1u << source)));
    }
    m->load(m, initial);
    free(initial);
    free(variant);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 500;
    cfg.max_path_steps = 40;
    cfg.no_sessions = cfg.no_irq_jitter = 1;
    cfg.attract_frames = 0;
    cfg.hooks = hooks;
    DpCoreResult r;
    CHECK(dp_core_explore(m, image->size, &cfg, &r));
    fprintf(stderr, "forks %llu handler %x src %x\n", (unsigned long long)r.irq_forks, r.flags[handler], r.src_flags[handler]);
    CHECK(r.irq_forks && !r.jitter_forks);
    for (unsigned i = handler; i < handler + 6; ++i) {
        CHECK(r.flags[i] & DP_CORE_NATURAL);
        CHECK(r.src_flags[i] & DP_SRC_FORK_NATURAL);
        CHECK(r.src_flags[i] & DP_SRC_IRQ);
    }
    dp_core_result_free(&r);
    m->close(m);
    return 0;
}
#endif

int main(int argc, char **argv)
{
#ifdef SATURN_HAS_SH2_CORES
    SaturnImage image;
    char error[256];
    CHECK(argc == 2 && saturn_image_open(&image, argv[1], BASE, BASE, error, sizeof error));
    CHECK(!exercise(&image, 0));
    CHECK(!exercise(&image, 1));
    saturn_image_close(&image);
    return 0;
#else
    return 77;
#endif
}
