// Vectrex: tooling row and hardware registry.  The machine wraps m0boy's
// Motorola 6809 runtime (targets/vectrex/runtime); exploration uses a
// synthetic reset entry when no system BIOS is supplied.
#include "profile.h"
#include "../platform/vectrex/vectrex_platform.h"

const DpPlatInfo dp_info_vectrex = {
    .id = "vectrex",
    .cli = { "vectrex", "explore" },
    .systems = "Vectrex",
    .exts = " .vec ",
    .infer_exts = " .vec ",
    .native_system = "vectrex",
    .bh_core = "vx",
    .bh_label = "BizHawk Vectrex",
    .bh_extra = "--max-total 2000000000",
    .bundled_reference = 0,
    .explore = X_LONG_WAIT,
};

static const DpIoReg vec_io[] = {
    { 0xd000, 0xd000, "ORB/IRB", "sys", 3, DP_IMPL_MODELLED },
    { 0xd001, 0xd001, "ORA/IRA", "input", 3, DP_IMPL_MODELLED },
    { 0xd002, 0xd002, "DDRB", "sys", 3, DP_IMPL_MODELLED },
    { 0xd003, 0xd003, "DDRA", "sys", 3, DP_IMPL_MODELLED },
    { 0xd004, 0xd005, "T1", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd006, 0xd007, "T1L", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd008, 0xd009, "T2", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd00a, 0xd00a, "SR", "serial", 3, DP_IMPL_MODELLED },
    { 0xd00b, 0xd00b, "ACR", "sys", 3, DP_IMPL_MODELLED },
    { 0xd00c, 0xd00c, "PCR", "sys", 3, DP_IMPL_MODELLED },
    { 0xd00d, 0xd00d, "IFR", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd00e, 0xd00e, "IER", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xd00f, 0xd00f, "ORA_NH", "input", 3, DP_IMPL_MODELLED },
};
#define VEC_IO_N (int)(sizeof vec_io / sizeof vec_io[0])
static const DpIrq vec_irqs[] = {
    { 0, 0xfff8, "VIA_IRQ" },
    { 1, 0xfff2, "SWI3" },
    { 2, 0xfff4, "SWI2" },
    { 3, 0xfff6, "SWI" },
    { 4, 0xfffe, "RESET" },
};
static const DpRegion vec_regions[] = {
    { 0x0000, 0x7fff, "cartridge ROM", DP_SPACE_ROM },
    { 0xc800, 0xcbff, "work RAM", DP_SPACE_WRAM },
    { 0xd000, 0xd7ff, "VIA mirrors", DP_SPACE_IO },
    { 0xe000, 0xffff, "system ROM", DP_SPACE_ROM },
};
static int vec_find(uint32_t a) {
    if ((a & 0xf800u) == 0xd000u) return (int)(a & 15u);
    if (a >= 0xd000u && a <= 0xd00fu) return (int)(a - 0xd000u);
    return -1;
}
const DpPlatform *dp_vectrex_platform(void) {
    static const DpPlatform p = {
        "vectrex", vec_io, VEC_IO_N, vec_irqs, (int)(sizeof vec_irqs / sizeof vec_irqs[0]),
        vec_regions, (int)(sizeof vec_regions / sizeof vec_regions[0]), NULL, 0, 0, vec_find,
    };
    return &p;
}
