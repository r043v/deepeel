// Vectrex bridge checks written from the MC6809 programming manual: the sixteen branch conditions, the illegal
// indexed postbytes, the IRQ vector, the second controller and the register domain.
#include "test_util.h"
#include "../src/core/dpmachine.h"
#include "../src/explore/core_internal.h"
#include "vectrex.h"

static int taken(int cond, uint8_t cc) {
    const int n = !!(cc & 8), z = !!(cc & 4), v = !!(cc & 2), c = !!(cc & 1);
    const int even[8] = {1, !(c || z), !c, !z, !v, !n, n == v, !z && n == v};
    return (cond & 1) ? !even[cond >> 1] : even[cond >> 1];
}

int main(void) {
    static const uint8_t cart[16] = {0x12};
    DpMachine *m = dp_machine_vectrex(cart, sizeof cart, NULL, 0);
    CHECK_MSG(m, "machine");
    if (!m) TEST_DONE("test_vectrex_bridge");
    Vectrex *v = calloc(1, m->state_bytes(m));
    for (int cond = 2; cond < 16; cond++)
        for (int cc = 0; cc < 16; cc++) {
            m->save(m, (uint8_t *)v);
            v->cpu.cc = (uint8_t)cc;
            m->load(m, (uint8_t *)v);
            CHECK_MSG(m->invert_condition(m, cond), "invertible");
            m->save(m, (uint8_t *)v);
            CHECK_MSG(taken(cond, v->cpu.cc) != taken(cond, (uint8_t)cc), "condition not inverted");
        }

    // LDA indexed with a postbyte the 6809 does not define
    static const uint8_t illegal[] = {0x87, 0x8a, 0x8e, 0x8f, 0x90, 0x92, 0x97};
    static const uint8_t legal[] = {0x00, 0x80, 0x82, 0x8b, 0x8d, 0x91, 0x93, 0x9f};
    DpFlowInfo f;
    for (unsigned i = 0; i < sizeof illegal; i++) {
        const uint8_t b[5] = {0xa6, illegal[i]};
        m->isa->flow(b, 0x1000, &f);
        CHECK_MSG(f.kind == DP_FLOW_ILLEGAL, "illegal postbyte accepted");
    }
    for (unsigned i = 0; i < sizeof legal; i++) {
        const uint8_t b[5] = {0xa6, legal[i]};
        m->isa->flow(b, 0x1000, &f);
        CHECK_MSG(f.kind != DP_FLOW_ILLEGAL, "legal postbyte refused");
    }

    // the two prefixed pages: LDS #nn is four bytes, CMPD indexed three
    const uint8_t lds[5] = {0x10, 0xce}, cmpd[5] = {0x10, 0xa3, 0x84};
    m->isa->flow(lds, 0x1000, &f);
    CHECK_MSG(f.length == 4, "LDS immediate");
    m->isa->flow(cmpd, 0x1000, &f);
    CHECK_MSG(f.length == 3, "CMPD indexed");

    CHECK_MSG(m->plat->irqs[0].vector == 0xfff8, "the IRQ vector is $FFF8");

    CHECK_MSG(m->port2, "a second controller");
    m->set_input(m, (uint32_t)(DP_IN_LEFT | DP_IN_B1) << 16 | DP_IN_B2);
    m->save(m, (uint8_t *)v);
    CHECK_MSG(v->joy2_x == 0 && v->joy2_y == 128 && v->buttons == 0x12 && v->via.ay[14] == 0xed, "second pad");

    DpDomain d[8];
    const unsigned n = m->domains(m, d, 8);
    int pc = 0, beam_y = 0, psg = 0;
    for (unsigned i = 0; i < n; i++) {
        if (!strcmp(d[i].name, "cpu_regs")) pc = d[i].len >= offsetof(M6809, pc) + 2;
        if (!strcmp(d[i].name, "via")) beam_y = d[i].len >= offsetof(VIA, beam_y) + 4;
        if (!strcmp(d[i].name, "psg")) psg = 1;
    }
    CHECK_MSG(pc && beam_y && psg, "domains carry pc, beam and PSG");
    free(v);
    m->close(m);

    // the reset vector cell is big-endian: $F010 is code, the byte-swapped $10F0 is open bus
    static uint8_t bios[0x2000];
    bios[0x1010] = 0x12;
    bios[0x1ffe] = 0xf0;
    bios[0x1fff] = 0x10;
    m = dp_machine_vectrex(cart, sizeof cart, bios, sizeof bios);
    CHECK_MSG(m, "machine with a system ROM");
    if (!m) TEST_DONE("test_vectrex_bridge");
    uint32_t entries[DP_ENTRIES_MAX];
    const unsigned ne = platform_entries(m, 1, entries);
    CHECK_MSG(ne == 1 && entries[0] == 0xf010, "big-endian reset vector entry");
    m->close(m);
    TEST_DONE("test_vectrex_bridge");
}
