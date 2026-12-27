// Cortex-M0+ (ARMv6-M): tooling row and hardware registry for m0boy's
// firmware targets (META at 0x4000, Pokitto at 0x0000).  The machine wraps
// m0boy's M0 CPU and common flash/RAM/SysTick/NVIC board model.
#include "profile.h"
#include "../platform/m0plus/m0plus_platform.h"

const DpPlatInfo dp_info_m0plus = {
    .id = "m0plus",
    .cli = { "m0plus", "explore" },
    .systems = "",
    .exts = " .m0 ",
    .native_system = "meta",
    .explore = { .visits = 2000000, .path_steps = 500000, .total = 100000000ull },
};

static const DpIoReg m0_io[] = {
    { 0xe000e010, 0xe000e013, "SYST_CSR", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xe000e014, 0xe000e017, "SYST_RVR", "timer", 3, DP_IMPL_MODELLED },
    { 0xe000e018, 0xe000e01b, "SYST_CVR", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xe000e100, 0xe000e103, "NVIC_ISER", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xe000e180, 0xe000e183, "NVIC_ICER", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xe000e200, 0xe000e203, "NVIC_ISPR", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xe000e280, 0xe000e283, "NVIC_ICPR", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0xe000e400, 0xe000e41f, "NVIC_IPR", "interrupt", 3, DP_IMPL_MODELLED },
    { 0xe000ed04, 0xe000ed07, "SCB_ICSR", "interrupt", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0xe000ed08, 0xe000ed0b, "SCB_VTOR", "sys", 3, DP_IMPL_MODELLED },
    { 0xe000ed20, 0xe000ed23, "SCB_SHPR", "interrupt", 3, DP_IMPL_MODELLED },
};
#define M0_IO_N (int)(sizeof m0_io / sizeof m0_io[0])
static const DpIrq m0_irqs[] = {
    { 14, 0x00000038, "PENDSV" },
    { 15, 0x0000003c, "SYSTICK" },
};
static int m0_find(uint32_t a) {
    for (int i = 0; i < M0_IO_N; i++)
        if (a >= m0_io[i].lo && a <= m0_io[i].hi) return i;
    return -1;
}
const DpPlatform *dp_m0plus_platform(void) {
    static const DpPlatform p = {
        "m0plus", m0_io, M0_IO_N, m0_irqs, (int)(sizeof m0_irqs / sizeof m0_irqs[0]),
        NULL, 0, NULL, 0, 0, m0_find,
    };
    return &p;
}
