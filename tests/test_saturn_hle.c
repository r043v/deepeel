#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_replay.h"
#include "../src/platform/saturn/saturn_platform.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 1; } } while (0)

static uint32_t peek32(const Saturn *s, uint32_t address)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; i++) value = (value << 8) | saturn_peek(s, address + i);
    return value;
}

static int call(Saturn *s, uint32_t pc, uint32_t arg1, uint32_t arg2, uint32_t arg3)
{
    SaturnCpu *cpu = &DP_SAT_CPU_M(&s->state);
    cpu->pc = pc;
    cpu->pr = 0x06008000;
    cpu->r[4] = arg1;
    cpu->r[5] = arg2;
    cpu->r[6] = arg3;
    return saturn_step(s) && cpu->pc == cpu->pr;
}

static void seed32(void *context, uint32_t address, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) saturn_poke(context, address + i, value >> (24 - 8 * i));
}

static int test_handoff_and_nvram(void)
{
    static const uint8_t disc[2048];
    static const uint8_t bios[] = {
        0, 0, 0, 8, 0x06, 0, 0x80, 0,  // Reset PC and SP.
        0xd1, 0x01, 0x41, 0x2b, 0xe0, 0x2a, 0, 9, // MOV.L; JMP; MOV #42,R0 (delay slot).
        0x06, 0, 0x2e, 0,
    };
    const SaturnImage image = {
        .entry = 0x06002e00, .sector_size = sizeof disc,
        .disc = disc, .disc_size = sizeof disc,
    };
    char first[] = "/tmp/deepeel-saturn-nvram-a.XXXXXX";
    char second[] = "/tmp/deepeel-saturn-nvram-b.XXXXXX";
    int a = mkstemp(first), b = mkstemp(second);
    CHECK(a >= 0 && b >= 0);
    close(a);
    close(b);
    CHECK(unlink(first) == 0);
    dp_saturn_set_bios(bios, sizeof bios);
    DpMachine *m = dp_machine_saturn(&image);
    CHECK(m && dp_saturn_nvram_load(m, first));
    CHECK(m->fetch(m, 0x00180001) == 'B');   // power-on format seed, the missing NVRAM file adds nothing
    dp_saturn_format_backup(m);
    for (unsigned i = 0; i < 64; ++i) {
        CHECK(m->fetch(m, 0x00180000 + 2 * i) == 0xff);
        CHECK(m->fetch(m, 0x00180001 + 2 * i) == "BackUpRam Format"[i % 16]);
    }
    CHECK(m->fetch(m, 0x00180081) == 0);
    CHECK(dp_saturn_replay_rtc(m, "2010-01-01T00:00:00", 5));
    m->poke(m, 0x00180101, 0x6a);
    char cache[] = "/tmp/deepeel-saturn-boot.XXXXXX";
    CHECK(mkdtemp(cache));
    int hit;
    CHECK(dp_saturn_boot_cached(m, cache, "test", NULL, &hit) && !hit);
    CHECK(m->pc(m) == image.entry);
    DpRegState regs;
    CHECK(m->get_regs(m, &regs) && regs.v[0] == 42);
    CHECK(dp_saturn_nvram_save(m, first));
    m->close(m);

    m = dp_machine_saturn(&image);
    CHECK(m && dp_saturn_nvram_load(m, first));
    CHECK(m->fetch(m, 0x00180101) == 0x6a);
    CHECK(!dp_saturn_nvram_load(m, second));
    m->poke(m, 0x00180101, 0x7b);  // A different backup must use a separate boot state.
    CHECK(dp_saturn_boot_cached(m, cache, "test", NULL, &hit) && !hit);
    CHECK(m->pc(m) == image.entry);
    m->close(m);

    m = dp_machine_saturn(&image);
    CHECK(m && dp_saturn_nvram_load(m, first));
    CHECK(dp_saturn_boot_cached(m, cache, "test", NULL, &hit) && hit);
    CHECK(m->get_regs(m, &regs) && regs.v[0] == 42);
    CHECK(dp_saturn_nvram_save(m, second));
    FILE *f = fopen(first, "rb"), *g = fopen(second, "rb");
    CHECK(f && g);
    for (int ch; (ch = fgetc(f)) != EOF;) CHECK(ch == fgetc(g));
    CHECK(fgetc(g) == EOF && !ferror(f) && !ferror(g));
    fclose(f);
    fclose(g);
    DIR *dir = opendir(cache);
    CHECK(dir);
    for (struct dirent *entry; (entry = readdir(dir));) {
        if (entry->d_name[0] == '.') continue;
        char path[sizeof cache + 256];
        snprintf(path, sizeof path, "%s/%s", cache, entry->d_name);
        CHECK(unlink(path) == 0);
    }
    closedir(dir);
    CHECK(rmdir(cache) == 0);
    unlink(first);
    unlink(second);
    m->close(m);
    dp_saturn_set_bios(NULL, 0);
    return 0;
}

static int test_profile_hle(void)
{
    static uint8_t disc[2048];
    static uint8_t ip[0x88] = {
        0xd1, 0x0d, 0x20, 0x0a, 0x62, 0x12, 0x21, 0x1a, 0x22, 0x28, 0x89, 0,
        [0x84] = 0xe0, 0x2a, 0, 9,  // MOV #42,R0; NOP.
    };
    const SaturnImage image = {
        .entry = 0x06002e00, .base = 0x06002d7c, .size = sizeof ip, .bytes = ip,
        .sector_size = sizeof disc, .disc = disc, .disc_size = sizeof disc,
    };
    CHECK(!dp_machine_saturn_hle(&image, SATURN_BIOS_DEFAULT));
    const SaturnBiosProfile profiles[] = { SATURN_BIOS_JP_100, SATURN_BIOS_US_100A };
    for (unsigned i = 0; i < sizeof profiles / sizeof profiles[0]; ++i) {
        DpMachine *m = dp_machine_saturn_hle(&image, profiles[i]);
        CHECK(m && m->pc(m) == image.entry && m->frame(m) == 0);
        CHECK(m->fetch(m, 0x06000208) == (i ? '0' : 'D'));
        CHECK(m->fetch(m, 0x06000220) == (i ? 0x5b : 0x17));
        CHECK(m->fetch(m, 0x00000804) == 0);
        CHECK(m->fetch(m, 0x00180001) == 'B');   // the power-on format seed
        CHECK(m->fetch(m, 0x06002d7c) == (i ? 0 : 6));
        CHECK(m->fetch(m, 0x06002d80) == (i ? 0x62 : 0));
        DpMachine *worker = m->clone(m, 0);
        CHECK(worker && worker->pc(worker) == image.entry);
        CHECK(worker->fetch(worker, 0x06000208) == (i ? '0' : 'D'));
        worker->close(worker);
        DpRegState regs;
        CHECK(m->run(m) && m->get_regs(m, &regs) && regs.v[0] == 42);
        m->close(m);
        ip[0] = 0;  // A custom preamble stays intact.
    }
    return 0;
}

static int test_files(Saturn *s, uint32_t table)
{
    const uint32_t desc = 0x06017000, data = 0x002ff100, dir = desc + 64;
    const uint32_t stat = peek32(s, table + 12), save = peek32(s, table + 16);
    const uint32_t load = peek32(s, table + 20), remove_file = peek32(s, table + 24);
    const uint32_t list = peek32(s, table + 28), verify = peek32(s, table + 32);
    const uint32_t first = 0x00180101;
    for (unsigned i = 0; i < 32; i++) saturn_poke(s, desc + i, 0);
    for (unsigned i = 0; i < 11; i++) saturn_poke(s, desc + i, "TESTFILE001"[i]);
    saturn_poke(s, desc + 23, 3);
    seed32(s, desc + 28, 1856);
    for (unsigned i = 0; i < 1856; i++) saturn_poke(s, data + i, (uint8_t)(i + 1));
    DP_SAT_CPU_M(&s->state).r[7] = 0;
    CHECK(call(s, save, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    CHECK(saturn_peek(s, first) == 0x80 && saturn_peek(s, first + 30) == 3);
    // 33 blocks. The table continues after the second block's reserved bytes.
    CHECK(saturn_peek(s, first + 126) == 17 && saturn_peek(s, first + 138) == 18);
    CHECK(saturn_peek(s, first + 202) == 34 && saturn_peek(s, first + 208) == 1);
    CHECK(call(s, stat, 0, 1856, dir) && peek32(s, dir + 16) == 477);
    DP_SAT_CPU_M(&s->state).r[7] = dir;
    saturn_poke(s, dir + 22, 0xff);  // Directory lookup must terminate the comment.
    CHECK(call(s, list, 0, desc, 1) && DP_SAT_CPU_M(&s->state).r[0] == 1);
    for (unsigned i = 0; i < 32; i++) CHECK(saturn_peek(s, dir + i) == saturn_peek(s, desc + i));
    CHECK(saturn_peek(s, dir + 33) == 33);
    CHECK(call(s, save, 0, desc, data) && DP_SAT_CPU_M(&s->state).r[0] == 6);
    DP_SAT_CPU_M(&s->state).r[7] = 0;
    seed32(s, desc + 28, 0xffffffff);
    CHECK(call(s, save, 0, desc, data) && DP_SAT_CPU_M(&s->state).r[0] == 4);
    saturn_poke(s, data, 0);
    CHECK(call(s, verify, 0, desc, data) && DP_SAT_CPU_M(&s->state).r[0] == 7);
    const uint64_t before_load = s->state.cycles;
    CHECK(call(s, load, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    const uint64_t after_load = s->state.cycles;
    CHECK(call(s, verify, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    // The successful verify performs the same backup bus reads. The
    // payload starts 36 bytes into block 2 and crosses 31 boundaries.
    CHECK(after_load - before_load == s->state.cycles - after_load + 22 * 1856 + 78 * 31);
    for (unsigned i = 0; i < 1856; i++) CHECK(saturn_peek(s, data + i) == (uint8_t)(i + 1));
    saturn_poke(s, first + 70, 2); // Cycle back to the first block.
    CHECK(call(s, load, 0, desc, data) && DP_SAT_CPU_M(&s->state).r[0] == 8);
    saturn_poke(s, first + 70, 3);
    CHECK(call(s, remove_file, 0, desc, 0) && !DP_SAT_CPU_M(&s->state).r[0]);
    CHECK(call(s, load, 0, desc, data) && DP_SAT_CPU_M(&s->state).r[0] == 5);
    CHECK(call(s, stat, 0, 1856, dir) && peek32(s, dir + 16) == 510);

    // Keep block 3 occupied while growing the first file across the gap.
    seed32(s, desc + 28, 28);
    CHECK(call(s, save, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    saturn_poke(s, desc + 10, '2');
    CHECK(call(s, save, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    saturn_poke(s, desc + 10, '1');
    seed32(s, desc + 28, 29);
    CHECK(call(s, save, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    CHECK(saturn_peek(s, first + 70) == 4);
    CHECK(call(s, verify, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    saturn_poke(s, desc + 10, '2');
    CHECK(call(s, verify, 0, desc, data) && !DP_SAT_CPU_M(&s->state).r[0]);
    CHECK(call(s, stat, 0, 28, dir) && peek32(s, dir + 16) == 507);
    return 0;
}

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    static Saturn s;
    const uint32_t library = 0x06010000, work = 0x06014000, config = 0x06016002;
    saturn_reset(&s, 0x06008000, 0x06100000);
    // MOV.L R0,@R1 then MOV.W @R1,R2 through the uncached backup window.
    seed32(&s, 0x06008000, 0x21026211);
    DP_SAT_CPU_M(&s.state).r[0] = 0x12345678;
    DP_SAT_CPU_M(&s.state).r[1] = 0x20180000;
    const uint64_t start = s.state.cycles;
    CHECK(saturn_step(&s) && s.state.cycles - start == 17);
    CHECK(saturn_peek(&s, 0x00180003) == 0x78);
    CHECK(saturn_step(&s) && s.state.cycles - start == 26);
    CHECK(DP_SAT_CPU_M(&s.state).r[2] == 0xffffff34);
    saturn_reset(&s, 0x06008000, 0x06100000);
    CHECK(call(&s, 0x0007d600, library, work, config));
    CHECK(peek32(&s, 0x06000354) == work);
    CHECK(peek32(&s, work) == library);
    CHECK(peek32(&s, config) == 0x00010001);
    CHECK(peek32(&s, config + 4) == 0);   // no cartridge: unit id 0, no partition
    CHECK(peek32(&s, config + 8) == 0);

    const uint32_t format = peek32(&s, work + 8), stat = peek32(&s, work + 12);
    const uint32_t status = 0x06016100;
    const uint32_t set_date = peek32(&s, work + 40);
    static const uint8_t leap_day[] = {0, 2, 29, 23, 59};
    for (unsigned i = 0; i < sizeof leap_day; ++i)
        saturn_poke(&s, status + i, leap_day[i]);
    CHECK(call(&s, set_date, status, 0, 0));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 60 * 1440 - 1);
    saturn_poke(&s, status + 1, 3);
    saturn_poke(&s, status + 2, 1);
    CHECK(call(&s, set_date, status, 0, 0));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 61 * 1440 - 1);
    const uint32_t get_date = peek32(&s, work + 36);
    // US 1.00a BUP library, including the leap-year boundary and weekday adjustment.
    static const struct { uint32_t minutes; uint8_t fields[6]; } dates[] = {
        {0, {0, 1, 1, 0, 0, 2}},
        {60 * 1440 - 1, {0, 2, 29, 23, 59, 5}},
        {366 * 1440, {0, 12, 32, 0, 0, 4}},
        {367 * 1440, {1, 1, 2, 0, 0, 5}},
        {1461 * 1440, {4, 1, 1, 0, 0, 0}},
        {43889 * 1440, {120, 2, 29, 0, 0, 1}},
        {43890 * 1440, {120, 3, 1, 0, 0, 1}},
        {UINT32_MAX, {229, 12, 16, 4, 15, 1}},
    };
    saturn_poke(&s, status + 6, 0xa5);
    for (unsigned i = 0; i < sizeof dates / sizeof dates[0]; i++) {
        CHECK(call(&s, get_date, dates[i].minutes, status, 0));
        CHECK(DP_SAT_CPU_M(&s.state).r[0] == dates[i].fields[0]);
        for (unsigned j = 0; j < 6; j++)
            CHECK(saturn_peek(&s, status + j) == dates[i].fields[j]);
        CHECK(saturn_peek(&s, status + 6) == 0xa5);
    }
    // SetDate accepts the overflow day returned by GetDate at the first year boundary.
    CHECK(call(&s, get_date, 366 * 1440, status, 0));
    CHECK(call(&s, set_date, status, 0, 0));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 366 * 1440);
    saturn_poke(&s, status + 1, 1);
    saturn_poke(&s, status + 2, 0);
    CHECK(call(&s, set_date, status, 0, 0));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 0u - 1440u);
    saturn_poke(&s, status + 3, 255);
    saturn_poke(&s, status + 4, 255);
    CHECK(call(&s, set_date, status, 0, 0));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 14115);
    saturn_poke(&s, status, 0x55);
    saturn_poke(&s, 0x00180001, 0);   // break the signature: an unformatted memory is reported as such
    CHECK(call(&s, stat, 0, 1536, status));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 2);
    CHECK(saturn_peek(&s, status) == 0x55);
    const uint64_t before_format = s.state.cycles;
    CHECK(call(&s, format, 0, 0, 0));
    CHECK(s.state.cycles - before_format == 1 + 8 * 32768);
    CHECK(s.extra_cycles == 0);
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 0);
    CHECK(saturn_peek(&s, 0x20180001) == 'B');
    CHECK(saturn_peek(&s, 0x20180021) == 'B');
    CHECK(saturn_peek(&s, 0x20180081) == 0);
    CHECK(call(&s, stat, 0, 1536, status));
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 0);
    CHECK(peek32(&s, status) == 32768);
    CHECK(peek32(&s, status + 4) == 512);
    CHECK(peek32(&s, status + 8) == 64);
    CHECK(peek32(&s, status + 12) == 29550);
    CHECK(peek32(&s, status + 16) == 510);
    CHECK(peek32(&s, status + 20) == 18);
    CHECK(!test_files(&s, work));
    saturn_hle_seed(&s, seed32);
    const uint32_t dma_vector = 0x0600012c;
    seed32(&s, dma_vector, 0x06008000);
    DP_SAT_CPU_M(&s.state).pc = peek32(&s, 0x06000310);
    DP_SAT_CPU_M(&s.state).pr = 0x06008000;
    DP_SAT_CPU_M(&s.state).r[4] = 0x4b;
    DP_SAT_CPU_M(&s.state).r[5] = 0;
    for (unsigned i = 0; i < 8 && DP_SAT_CPU_M(&s.state).pc != DP_SAT_CPU_M(&s.state).pr; i++)
        CHECK(saturn_step(&s));
    CHECK(DP_SAT_CPU_M(&s.state).pc == DP_SAT_CPU_M(&s.state).pr);
    CHECK(peek32(&s, dma_vector) == 0x0600087c);

    CHECK(call(&s, peek32(&s, 0x06000328), 1, 0, 0));
    CHECK(peek32(&s, 0x06000324) == 1);
    CHECK(saturn_peek(&s, SATURN_VDP2_REGS + 1) == 1);
    CHECK(s.state.smpc_reset_disabled);
    CHECK(!s.state.slave_on);
    CHECK(!s.state.smpc_done);

    // SYS_INITSCU tail-calls the installed interrupt-mask service.
    seed32(&s, SATURN_SCU + 0x20, 0xffffffffu);
    DP_SAT_CPU_M(&s.state).pc = peek32(&s, 0x0600032c);
    DP_SAT_CPU_M(&s.state).pr = 0x06008000;
    for (unsigned i = 0; i < 32 && DP_SAT_CPU_M(&s.state).pc != DP_SAT_CPU_M(&s.state).pr; i++)
        CHECK(saturn_step(&s));
    CHECK(DP_SAT_CPU_M(&s.state).pc == DP_SAT_CPU_M(&s.state).pr);
    CHECK(DP_SAT_CPU_M(&s.state).vbr == 0x06000000);
    CHECK(peek32(&s, SATURN_SCU + 0x20) == 0);
    CHECK(peek32(&s, SATURN_SCU + 0x34) == 7);
    CHECK(peek32(&s, SATURN_SCU + 0xb0) == 0x1ff01ff0u);

    static const uint8_t disc = 0;
    s.disc = &disc;
    saturn_cd_reset(&s);
    CHECK(saturn_peek(&s, 0x25890019) == 0x43);
    saturn_cd_boot_hle(&s);
    CHECK(s.state.cdb.commands == 0);
    CHECK(s.state.cdb.hirq == 0x0fc1);
    CHECK(saturn_peek(&s, 0x25890018) == 0x21);
    CHECK(saturn_peek(&s, 0x25890019) == 0);
    CHECK(saturn_peek(&s, 0x25890025) == 150);
    const uint32_t sleep_pc = 0x06004000, handler = sleep_pc + 16, stack = 0x06008000;
    saturn_reset(&s, sleep_pc, stack);
    saturn_poke(&s, sleep_pc, 0x00);
    saturn_poke(&s, sleep_pc + 1, 0x1b);    // SLEEP
    seed32(&s, DP_SAT_CPU_M(&s.state).vbr + 11 * 4, handler);
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, SATURN_SMPC_CKCHG352);
    CHECK(saturn_step(&s) && DP_SAT_CPU_M(&s.state).stop == SATURN_SLEEP);
    for (unsigned i = 0; i < 2048 && DP_SAT_CPU_M(&s.state).pc != handler; ++i)
        CHECK(saturn_step(&s));
    CHECK(DP_SAT_CPU_M(&s.state).pc == handler && DP_SAT_CPU_M(&s.state).stop == SATURN_RUNNING);
    CHECK(!s.state.smpc_done && !s.state.master_nmi_pending);
    CHECK(peek32(&s, stack - 8) == sleep_pc + 2);
    CHECK(peek32(&s, stack - 4) == 0xf0);

    CHECK(!saturn_replay_saturnus_rtc(&s, "2010-02-29T00:00:00", 5));
    CHECK(saturn_replay_saturnus_rtc(&s, "2010-01-01T00:00:00", 5));
    CHECK(s.state.smpc_time_set && s.state.smem[3] == 5);
    CHECK(s.state.smpc_rtc[0] == 0x20 && s.state.smpc_rtc[1] == 0x10 && s.state.smpc_rtc[2] == 0x51);
    return test_handoff_and_nvram() || test_profile_hle();
}
