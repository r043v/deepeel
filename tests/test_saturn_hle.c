#include <stdint.h>
#include <stdio.h>
#include "saturn.h"
#include "saturn_devices.h"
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
    SaturnCpu *cpu = &s->state.cpu;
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

int main(void)
{
    static Saturn s;
    const uint32_t library = 0x06010000, work = 0x06014000, config = 0x06016002;
    saturn_reset(&s, 0x06008000, 0x06100000);
    CHECK(call(&s, 0x0007d600, library, work, config));
    CHECK(peek32(&s, 0x06000354) == work);
    CHECK(peek32(&s, work) == library);
    CHECK(peek32(&s, config) == 0x00010001);
    CHECK(peek32(&s, config + 4) == 1);
    CHECK(peek32(&s, config + 8) == 0);

    const uint32_t format = peek32(&s, work + 8), stat = peek32(&s, work + 12);
    const uint32_t status = 0x06016100;
    saturn_poke(&s, status, 0x55);
    CHECK(call(&s, stat, 0, 1536, status));
    CHECK(s.state.cpu.r[0] == 2);
    CHECK(saturn_peek(&s, status) == 0x55);
    CHECK(call(&s, format, 0, 0, 0));
    CHECK(s.state.cpu.r[0] == 0);
    CHECK(saturn_peek(&s, 0x20180001) == 'B');
    CHECK(saturn_peek(&s, 0x20180021) == 'B');
    CHECK(saturn_peek(&s, 0x20180081) == 0);
    CHECK(call(&s, stat, 0, 1536, status));
    CHECK(s.state.cpu.r[0] == 0);
    CHECK(peek32(&s, status) == 32768);
    CHECK(peek32(&s, status + 4) == 512);
    CHECK(peek32(&s, status + 8) == 64);
    CHECK(peek32(&s, status + 12) == 29550);
    CHECK(peek32(&s, status + 16) == 510);
    CHECK(peek32(&s, status + 20) == 18);
    dp_saturn_hle_seed(&s, seed32);
    const uint32_t dma_vector = 0x0600012c;
    seed32(&s, dma_vector, 0x06008000);
    s.state.cpu.pc = peek32(&s, 0x06000310);
    s.state.cpu.pr = 0x06008000;
    s.state.cpu.r[4] = 0x4b;
    s.state.cpu.r[5] = 0;
    for (unsigned i = 0; i < 8 && s.state.cpu.pc != s.state.cpu.pr; i++)
        CHECK(saturn_step(&s));
    CHECK(s.state.cpu.pc == s.state.cpu.pr);
    CHECK(peek32(&s, dma_vector) == 0x0600087c);

    CHECK(call(&s, peek32(&s, 0x06000328), 1, 0, 0));
    CHECK(peek32(&s, 0x06000324) == 1);
    CHECK(saturn_peek(&s, SATURN_VDP2_REGS + 1) == 1);
    CHECK(s.state.smpc_reset_disabled);
    CHECK(!s.state.slave_on);
    CHECK(!s.state.smpc_done);

    // SYS_INITSCU tail-calls the installed interrupt-mask service.
    seed32(&s, SATURN_SCU + 0x20, 0xffffffffu);
    s.state.cpu.pc = peek32(&s, 0x0600032c);
    s.state.cpu.pr = 0x06008000;
    for (unsigned i = 0; i < 32 && s.state.cpu.pc != s.state.cpu.pr; i++)
        CHECK(saturn_step(&s));
    CHECK(s.state.cpu.pc == s.state.cpu.pr);
    CHECK(s.state.cpu.vbr == 0x06000000);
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
    return 0;
}
