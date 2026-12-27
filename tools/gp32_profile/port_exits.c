#include "arm920t.h"
#include <assert.h>
#include <stdio.h>

#ifdef M0_ARM_PORT
extern void *m0_arm_port_run;
#endif

static unsigned unstable(const S3c2400Bus *bus, uint32_t address, uint32_t *value)
{
    (void)bus; (void)address; (void)value;
    return 0;
}

static uint32_t written_address[4], written_value[4], read_address[4];
static unsigned written_width[4], read_width[4], written_count, read_count;

static bool peripheral_read(void *context, uint32_t address, uint8_t width,
                            bool side_effects, uint32_t *value)
{
    (void)context;
    if (read_count < 4) {
        read_address[read_count] = address;
        read_width[read_count] = width;
    }
    ++read_count;
    *value = 42;
    return true;
}

static bool peripheral_write(void *context, uint32_t address, uint8_t width, uint32_t value)
{
    (void)context;
    if (written_count < 4) {
        written_address[written_count] = address;
        written_width[written_count] = width;
        written_value[written_count] = value;
    }
    ++written_count;
    return true;
}

int main(void)
{
    uint8_t ram[1024] = {0};
    FILE *image = fopen("image.bin", "rb");
    assert(image && fread(ram, 1, 0x400, image) == 0x400 && !fclose(image));
    const unsigned base = S3C2400_SDRAM_BASE;
    S3c2400Bus bus = {.ram = ram, .ram_size = sizeof ram,
                      .mmio = {.read = peripheral_read, .write = peripheral_write}};

    /* An invariant poll returns a hardware wait span without debiting the
       cycle budget or moving past the loop head. */
    static Arm920t probe;
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    unsigned budget = 119;
    uint64_t misses = 0;
    Arm920tAot run = {.left = 200, .budget = &budget, .cost = 1,
                      .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base;
    probe.r[1] = base + 512;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(run.wait_span == UINT32_MAX && budget == 119 && run.left == 198);
    assert(probe.r[15] == base && !misses);

    /* A register-only countdown loop runs to completion without charging
       cycles in the port clock. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 119;
    misses = 0;
    run = (Arm920tAot){.left = 1000, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x80;
    probe.r[3] = 100;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(budget == 119 && probe.r[3] == 0 && run.left < 900);

    /* A paired poll (two loads and two branches) returns a single hardware
       wait span without charging cycles. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 119;
    misses = 0;
    run = (Arm920tAot){.left = 200, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x38;
    probe.r[1] = base + 512;
    probe.r[2] = base + 516;
    probe.r[7] = 0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(run.wait_span == UINT32_MAX && budget == 119 && probe.r[15] == base + 0x38);
    assert(run.left <= 195 && !misses);

    /* An iterated poll (a sample plus a loop-carried countdown) runs its
       translated loop without charging cycles, then leaves after the branch. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 119;
    misses = 0;
    run = (Arm920tAot){.left = 1000, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0xe0;
    probe.r[1] = base + 512;
    probe.r[3] = 100;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(budget == 119 && probe.r[3] == 0 && run.left <= 700);

    /* A peripheral read takes 16 cycles from the next-event span in the port
       clock, without moving the PC out of the instruction being accounted. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 100;
    misses = 0;
    run = (Arm920tAot){.left = 1, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    m0_arm_port_run = &run;
    probe.r[15] = base + 0x100;
    probe.r[1] = 0x14000000u;
    probe.r[0] = 0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    m0_arm_port_run = NULL;
    assert(probe.r[0] == 42 && budget == 84 && run.left == 1);

    /* Constant propagation reaches fixed SDRAM and peripheral word, halfword
       and byte accesses; the unaligned constant stays on the faithful bus
       and rotates like arm920t_step. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 13, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x140;
    written_count = read_count = 0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[2] == 0x11223344u && gp32_load(ram + 0x200, 4) == 0x11223344u);
    assert(gp32_load(ram + 0x204, 2) == 0x3344u && ram[0x206] == 0x44u);
    assert(probe.r[3] == 42 && probe.r[5] == 0x44u);
    assert(written_count == 1 && read_count == 2);
    assert(written_address[0] == 0x14000000u && written_width[0] == 4 &&
           written_value[0] == 42u);
    assert(read_address[0] == 0x14000000u && read_width[0] == 4);
    assert(read_address[1] == 0x14000000u && read_width[1] == 4);
    assert(probe.r[4] == 0x2a000000u && !misses);

    /* Entering the fixed store with another base value fails its guard and
       takes the generic path at the actual address. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 2, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x148;
    probe.r[0] = base + 0x204;
    probe.r[1] = 0xaabbccdd;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(gp32_load(ram + 0x204, 4) == 0xaabbccdd && gp32_load(ram + 0x200, 4) == 0x11223344u);
    assert(probe.r[2] == 0xaabbccddu);

    /* Thumb constant propagation reaches a fixed SDRAM store. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 5, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x180;
    probe.cpsr |= 32;
    gp32_store(ram + 0x300, 0, 4);
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(gp32_load(ram + 0x300, 4) == 0x5a && !misses);

    /* Arm function formed as a C function with local registers and called
       directly from the call site; its guard sees the original code words. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 8, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x1c0;
    probe.r[0] = 0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 1 && !misses);

    /* A modified instruction fails the function guard before touching state
       and asks the caller to fall back to the dispatcher. */
    gp32_store(ram + 0x1e0, 0xe3a00007u, 4); /* mov r0, #7 */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 20, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x1e0;
    probe.r[0] = 123;
    {
        extern int m0_gp32_func_arm_0c0001e0(Arm920t *, Arm920tAot *);
        assert(m0_gp32_func_arm_0c0001e0(&probe, &run) == 2);
        assert(probe.r[0] == 123);
    }
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 20, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x1c0;
    probe.r[0] = 123;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 7 && probe.r[15] == base + 0x1e4 && misses == 1);

    /* Thumb leaf function with local registers, called through its BL pair. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 12, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x280;
    probe.cpsr |= 32;
    probe.r[0] = 0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 1 && !misses);

    /* Formed function with an internal direct call and a MUL leaf. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 40, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x220;
    probe.r[13] = base + 0x3f0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 24 && probe.r[13] == base + 0x3f0 && !misses);

    /* A modified instruction in the inner leaf fails its guard; the outer
       formed function returns to the dispatcher, which runs the new word. */
    gp32_store(ram + 0x2b4, 0xe2800004u, 4); /* add r0, r0, #4 */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 60, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x220;
    probe.r[13] = base + 0x3f0;
    /* The changed word is executed once by the dispatcher and returns to the
       machine; the next run resumes after it and finishes the outer call. */
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[15] == base + 0x2b8 && misses == 1);
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 25 && probe.r[13] == base + 0x3f0 && misses == 1);
    gp32_store(ram + 0x2b4, 0xe2800003u, 4);

    /* Loop inside a formed function and its port back-edge valve. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 120, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x2c0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 15 && !misses);

    /* A loop that outlasts the valve leaves the formed function with the
       event span set and the loop head as the resumed address. */
    {
        extern int m0_gp32_func_arm_0c000340(Arm920t *, Arm920tAot *);
        arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
        budget = 1000;
        misses = 0;
        run = (Arm920tAot){.left = 100000, .budget = &budget, .cost = 1,
                           .interpreted = &misses, .stable_read = unstable};
        probe.r[1] = 5000;
        probe.r[15] = base + 0x340;
        assert(m0_gp32_func_arm_0c000340(&probe, &run) == 1);
        assert(run.wait_span == 1001 && run.port_spins == 0);
        assert(probe.r[15] == base + 0x340 && probe.r[1] == 904 && !misses);
    }

    /* Conditional stores and loads in a formed function. */
    {
        extern int m0_gp32_func_arm_0c000380(Arm920t *, Arm920tAot *);
        arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
        budget = 1000;
        misses = 0;
        run = (Arm920tAot){.left = 20, .budget = &budget, .cost = 1,
                           .interpreted = &misses, .stable_read = unstable};
        gp32_store(ram + 0x3d0, 0x12345678u, 4);
        probe.r[2] = base + 0x3d0;
        probe.r[3] = 0;
        assert(probe.r[0] == 0);
        probe.r[0] = 1; /* streq skipped, ldrne loads */
        assert(m0_gp32_func_arm_0c000380(&probe, &run) == 0);
        assert(probe.r[3] == 0x12345678u && gp32_load(ram + 0x3d0, 4) == 0x12345678u);
        probe.r[0] = 0; /* streq stores, ldrne skipped */
        probe.r[1] = 0xaabbccdd;
        probe.r[3] = 0x55;
        assert(m0_gp32_func_arm_0c000380(&probe, &run) == 0);
        assert(probe.r[3] == 0x55 && gp32_load(ram + 0x3d0, 4) == 0xaabbccddu);
        assert(!misses);
    }

    /* STM with PC stores the architectural return value and writes back. */
    {
        extern int m0_gp32_func_arm_0c000390(Arm920t *, Arm920tAot *);
        arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
        budget = 1000;
        misses = 0;
        run = (Arm920tAot){.left = 10, .budget = &budget, .cost = 1,
                           .interpreted = &misses, .stable_read = unstable};
        probe.r[1] = 0x11112222;
        probe.r[2] = base + 0x3d8;
        assert(m0_gp32_func_arm_0c000390(&probe, &run) == 0);
        assert(gp32_load(ram + 0x3d8, 4) == 0x11112222u);
        assert(gp32_load(ram + 0x3dc, 4) == base + 0x39c && probe.r[2] == base + 0x3e0);
        assert(!misses);
    }

    /* LDM/STM inside a formed function. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 1000;
    misses = 0;
    run = (Arm920tAot){.left = 20, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0x3a0;
    probe.r[4] = 11;
    probe.r[5] = 22;
    probe.r[13] = base + 0x3f0;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(probe.r[0] == 33 && probe.r[13] == base + 0x3f0 && !misses);

    /* A loop with no hardware event reaches the safety valve and asks the
       scheduler for the next event instead of spinning forever. */
    arm920t_reset(&probe, (Arm920tConfig){.bus = &bus}, false);
    budget = 77;
    misses = 0;
    run = (Arm920tAot){.left = 100000, .budget = &budget, .cost = 1,
                       .interpreted = &misses, .stable_read = unstable};
    probe.r[15] = base + 0xc0;
    probe.r[4] = 0;
    probe.cpsr |= 32;
    assert(arm920t_aot_run(&probe, &run) == ARM920T_INSTRUCTION);
    assert(run.wait_span == 78 && budget == 77 && probe.r[15] == base + 0xc0);
    assert(probe.r[4] >= 4096 && !misses);
    return 0;
}
