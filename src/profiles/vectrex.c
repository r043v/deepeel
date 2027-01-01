// Vectrex: platform registry entry and VIA/cartridge hardware map.
#include "profile.h"
#include "../platform/platform.h"

const DpPlatInfo dp_info_vectrex = {
    .id = "vectrex",
    .cli = { "vectrex", "explore" },
    .exts = " .vec ",
    .infer_exts = " .vec ",
    .native_system = "vectrex",
    .scout = DP_SCOUT_EARLY,
    .explore = { .visits = 200000, .path_steps = 200000, .total = 40000000ull },
};

static const DpIoReg vectrex_io[] = {
    { 0xd000, 0xd000, "ORB",  "input", 3, DP_IMPL_MODELLED },
    { 0xd001, 0xd001, "ORA",  "input", 3, DP_IMPL_MODELLED },
    { 0xd002, 0xd002, "DDRB", "input", 3, DP_IMPL_MODELLED },
    { 0xd003, 0xd003, "DDRA", "input", 3, DP_IMPL_MODELLED },
    { 0xd004, 0xd004, "T1CL", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd005, 0xd005, "T1CH", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd006, 0xd006, "T1LL", "timer", 3, DP_IMPL_MODELLED },
    { 0xd007, 0xd007, "T1LH", "timer", 3, DP_IMPL_MODELLED },
    { 0xd008, 0xd008, "T2CL", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd009, 0xd009, "T2CH", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xd00a, 0xd00a, "SR",   "timer", 3, DP_IMPL_MODELLED },
    { 0xd00b, 0xd00b, "ACR",  "sys",   3, DP_IMPL_MODELLED },
    { 0xd00c, 0xd00c, "PCR",  "sys",   3, DP_IMPL_MODELLED },
    { 0xd00d, 0xd00d, "IFR",  "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xd00e, 0xd00e, "IER",  "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xd00f, 0xd00f, "ORA2", "input", 3, DP_IMPL_MODELLED },
};

static const DpRegion vectrex_regions[] = {
    { 0x0000, 0x7fff, "cartridge", DP_SPACE_ROM },
    { 0xc800, 0xcbff, "work RAM", DP_SPACE_WRAM },
    { 0xd000, 0xd00f, "6522 VIA", DP_SPACE_IO },
    { 0xe000, 0xffff, "system ROM", DP_SPACE_ROM },
};

static const DpEntry vectrex_entries[] = {
    { 0xfffe, DP_SEED_RESET, 1, "reset vector" },
};

static const DpIrq vectrex_irqs[] = {
    { 0, 0xfff8, "VIA IRQ" },
};

const DpPlatform *dp_platform_vectrex(void) {
    static DpPlatform p;
    if (p.name) return &p;
    p.name = "Vectrex (6809 + 6522 VIA + AY-3-8912)";
    p.io_regs = vectrex_io;
    p.io_reg_count = (int)(sizeof vectrex_io / sizeof vectrex_io[0]);
    p.irqs = vectrex_irqs;
    p.irq_count = (int)(sizeof vectrex_irqs / sizeof vectrex_irqs[0]);
    p.regions = vectrex_regions;
    p.region_count = (int)(sizeof vectrex_regions / sizeof vectrex_regions[0]);
    p.entries = vectrex_entries;
    p.entry_count = (int)(sizeof vectrex_entries / sizeof vectrex_entries[0]);
    return &p;
}
