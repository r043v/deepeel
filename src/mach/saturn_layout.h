#ifndef DP_SATURN_LAYOUT_H
#define DP_SATURN_LAYOUT_H

// The SH-2 contexts of the m0boy Saturn runtime, whichever arrangement the runtime has.  Since "one context per
// real SH-2" (SATURN_HAS_SH2_CORES) the state carries sh2[2] (0: master, 1: slave) and the machine points at the one
// that executes (`sh`); before it, the executing SH-2 sat in `state` itself and the other one in `state.slave`.
// `_M` and `_S` name the master and the slave, `_CUR` the SH-2 that executes (deepeel's observers are called for
// both).  deepeel drives the machine from outside its run loop, where the master executes.

#include "saturn.h"

#ifdef SATURN_HAS_SH2_CORES
#define DP_SAT_LAYOUT 1
#define DP_SAT_CPU_M(st)         ((st)->sh2[0].cpu)
#define DP_SAT_CPU_S(st)         ((st)->sh2[1].cpu)
#define DP_SAT_CPU_CUR(rt)       ((rt)->sh->cpu)
#define DP_SAT_ONCHIP_M(st)      ((st)->sh2[0].onchip)
#define DP_SAT_ONCHIP_S(st)      ((st)->sh2[1].onchip)
#define DP_SAT_IRQ_PENDING_M(st) ((st)->sh2[0].irq_pending)
#define DP_SAT_IRQ_HOLD_M(st)    ((st)->sh2[0].irq_hold)
#define DP_SAT_CACHE_M(st)       ((st)->sh2[0].cache)
#define DP_SAT_CACHE_S(st)       ((st)->sh2[1].cache)
#define DP_SAT_MA_UNTIL_M(st)    ((st)->sh2[0].ma_until)
#define DP_SAT_MA_UNTIL_S(st)    ((st)->sh2[1].ma_until)
// After the state was replaced as a whole (a memcpy of a SaturnState): `sh` points again at the SH-2 that the
// loaded state says is executing.
#define DP_SAT_RESYNC(rt)        saturn_select((rt), (rt)->state.in_slave)
// The raw state that leaves the machine (the DSY domain "satstate" of the handoff capture) is written in the exchange
// layout (SaturnStateDump: the SaturnState of 8abee05), the one every reader knows, whatever the live arrangement.
typedef SaturnStateDump DpSatStateDump;
#define DP_SAT_STATE_DUMP(s, out) saturn_state_dump((s), (out))
#else
#ifdef SATURN_HAS_DIVU_TIMING
#define DP_SAT_LAYOUT 2
#else
#define DP_SAT_LAYOUT 0
#endif
#define DP_SAT_CPU_M(st)         ((st)->cpu)
#define DP_SAT_CPU_S(st)         ((st)->slave.cpu)
#define DP_SAT_CPU_CUR(rt)       ((rt)->state.cpu)
#define DP_SAT_ONCHIP_M(st)      ((st)->onchip)
#define DP_SAT_ONCHIP_S(st)      ((st)->slave.onchip)
#define DP_SAT_IRQ_PENDING_M(st) ((st)->irq_pending)
#define DP_SAT_IRQ_HOLD_M(st)    ((st)->irq_hold)
#define DP_SAT_CACHE_M(st)       ((st)->cache[0])
#define DP_SAT_CACHE_S(st)       ((st)->cache[1])
#define DP_SAT_MA_UNTIL_M(st)    ((st)->ma_until[0])
#define DP_SAT_MA_UNTIL_S(st)    ((st)->ma_until[1])
#define DP_SAT_RESYNC(rt)        ((void)0)
// The exchange layout is the live one.
typedef SaturnState DpSatStateDump;
#define DP_SAT_STATE_DUMP(s, out) (*(out) = (s)->state)
#endif

// The boot cache embeds the Saturn state raw: its magic carries the number of the layout, so that a cache written
// from another arrangement of the state is never read.
#define DP_SAT_BOOT_CACHE_VERSION (3 + DP_SAT_LAYOUT)

#endif
