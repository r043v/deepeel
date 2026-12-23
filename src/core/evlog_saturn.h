#ifndef DEEPEEL_EVLOG_SATURN_H
#define DEEPEEL_EVLOG_SATURN_H
// Saturn event declaration, shared by deepeel (m0boy core) and the Saturnus reference harness so that both print the same kinds.
#ifdef __cplusplus
extern "C" {
#endif
#include "dsy4/evlog.h"
#include "dsy4/select.h"
#ifdef __cplusplus
}
#endif
enum { SEV_IRQ, SEV_EXC, SEV_DMA, SEV_CDCMD, SEV_REGW, SEV_REGR, SEV_MEMW, SEV_COUNT };
static const DpEvKind g_evlog_saturn[SEV_COUNT] = {
    { "irq",   "vector", NULL,    NULL,    "irq,cpu",        DP_LV_NOTICE },   // interrupt accepted (pc = interrupted instruction)
    { "exc",   "vector", NULL,    NULL,    "irq,cpu",        DP_LV_NOTICE },   // TRAPA / other exception entry
    { "dma",   "src",    "dst",   "count", "dma,scu",        DP_LV_NOTICE },   // SCU DMA transfer started
    { "cdcmd", "cr1cr2", "cr3cr4", NULL,   "cd,io",          DP_LV_NOTICE },   // CD block command executed
    { "regw",  "addr",   "width", "value", "io,reg",         DP_LV_INFO   },   // write to a hardware register (SMPC/SCU/CD/VDP/SCSP/on-chip)
    { "regr",  "addr",   "width", "value", "io,reg",         DP_LV_TRACE  },   // read of a hardware register (trace: named explicitly)
    { "memw",  "addr",   "width", "value", "mem",            DP_LV_TRACE  },   // write into an EVLOG_MEM range
};
// Hardware-register window logged as regw/regr (SMPC, SCU, CD block, SCSP, VDP regs, A-bus control, on-chip): the same on both sides
static inline int sev_hw_region(uint32_t a)
{
    if (a >= 0xfffffe00u) return 1;
    if ((a >> 29) != 0 && (a >> 29) != 1 && (a >> 29) != 5) return 0;
    a &= 0x1fffffffu;
    return (a >= 0x00100000u && a < 0x00180000u) || (a >= 0x01000000u && a < 0x02000000u) || (a >= 0x05800000u && a < 0x05900000u) ||
           (a >= 0x05b00000u && a < 0x05c00000u) || (a >= 0x05d00000u && a < 0x05d00020u) || (a >= 0x05f80000u && a < 0x05fc0000u) ||
           (a >= 0x05fe0000u && a < 0x05ff0000u);
}
#endif
