/* Differential test against individual AOT fetches, including clock wrap. */
#include "gba_aot_code.h"
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

static GbaBus g, ref;
static unsigned writes, copies;
static void observe(void *ctx, uint32_t addr, unsigned size, unsigned write, uint32_t value)
{
    assert(write && size == 4 && addr == 0x02000000 && value == 0xe3a00001);
    ++writes;
}
static void copied(void *ctx, uint32_t src, uint32_t dst, unsigned size, uint32_t value)
{
    assert(src == 0x02000000 && dst == 0x03000000 && size == 4 && value == 0xe3a00001);
    ++copies;
}

static void matrix(unsigned pc, unsigned size, unsigned count, unsigned q, unsigned age)
{
    const size_t bytes = offsetof(GbaBus, ewram);
    g.now = UINT32_MAX - 2;
    g.prefetch_on = 1;
    g.prefetch_count = q;
    g.prefetch_at = g.now - age;
    g.prefetch_head = pc + 2 * size;
    g.next = g.now + 500;
    memcpy(&ref, &g, bytes);
    for (unsigned i = 0; i < count; ++i) gba_fetch_at(&ref, pc + i * size, size);
    for (int delta = -1; delta <= 1; ++delta) {
        g.next = ref.now + delta;
        ref.next = g.next;
        unsigned char before[offsetof(GbaBus, ewram)];
        memcpy(before, &g, bytes);
        int ok = gba_rom_run(&g, pc, size, count);
        assert(ok == (delta > 0 && age < (8 - q) * g.cost[pc >> 24][0][1]));
        assert(!memcmp(&g, ok ? (void *)&ref : (void *)before, bytes));
    }
}

static void execute(unsigned addr, unsigned expected)
{
    g.cpu.r[15] = addr;
    gba_refill(&g);
    gba_step(&g);
    assert(g.cpu.r[0] == expected);
}

int main(void)
{
    static const uint8_t rom[256];
    assert(gba_init(&g, NULL, 0, rom, sizeof rom));
    for (unsigned ws = 0; ws < 4; ++ws) {
        gba_waitcnt(&g, 0x4000 | (ws == 3 ? 16 : 0));
        unsigned pc = 0x08000100 + (ws % 3 << 25);
        for (unsigned size = 2; size <= 4; size += 2)
            for (unsigned n = 2; n <= 32 / size + 1; ++n)
                for (unsigned q = 0; q <= 8; ++q)
                    for (unsigned age = 0; age <= 8 * g.cost[pc >> 24][0][1]; ++age)
                        matrix(pc, size, n, q, age);
    }
    assert(gba_init(&g, NULL, 0, rom, sizeof rom));
    unsigned pc = 0x08000000;
    gba_waitcnt(&g, 0x4000);
    g.prefetch_on = 1;
    g.prefetch_head = pc + 4;
    g.prefetch_count = 6;
    g.trace = observe;
    g.trace_dma = copied;
    assert(gba_rom_run(&g, pc, 2, 2));
    gba_waitcnt(&g, 0);
    assert(!g.prefetch_on && gba_rom_run(&g, pc, 2, 2));
    gba_waitcnt(&g, 0x4010);
    assert(!g.prefetch_on && gba_rom_run(&g, pc, 2, 2));
    assert(g.prefetch_count == 0 && g.prefetch_at == g.now);
    unsigned e = 0x02000000, i = 0x03000000;
    gba_store(g.ewram, 4, 0xe3a00002);
    gba_store(g.iwram, 4, 0xe3a00003);
    execute(e, 2);
    execute(i, 3);
    uint32_t op = 0xe3a00001;
    gba_memory(&g, e, 4, A4_WRITE, &op);
    execute(e, 1);
    gba_io_write(&g, 0xb0, 4, e);
    gba_io_write(&g, 0xb4, 4, i);
    gba_io_write(&g, 0xb8, 4, 0xc4000001);
    gba_events(&g);
    assert(g.next == g.now + 2);
    g.prefetch_on = 1;
    g.prefetch_head = pc + 4;
    g.prefetch_at = g.now;
    g.prefetch_count = 6;
    assert(!gba_rom_run(&g, pc, 2, 3));
    g.ime = 1;
    g.ie = 1 << 8;
    gba_fetch_at(&g, pc, 2);
    gba_fetch_at(&g, pc + 2, 2);
    assert(writes == 1 && copies == 1 && (g.attention & GBA_IRQ));
    assert(!gba_rom_run(&g, pc + 4, 2, 2));
    g.cpu.cpsr |= A4_I;
    execute(i, 1);
    puts("A2 OK");
}
