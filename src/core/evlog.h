#ifndef DEEPEEL_EVLOG_H
#define DEEPEEL_EVLOG_H
// Generic cycle-stamped event log.  A platform DECLARES its event kinds (name + the meaning of the three payload words), a core
// EMITS events (frame, tick inside the frame, cpu, kind, pc, a, b, v) and `deepeel desync evdiff` compares two logs without
// knowing the platform: the declarations travel in the log header, like the domains of a DSY.  The same file is compiled into
// reference harnesses (plain C, no dependency) so both sides print byte-identical lines.
//
//   <PREFIX>EVLOG=path           log file or FIFO ("-" = stderr); unset = off.  PREFIX is DEEPEEL_ for deepeel cores, REF_ for harnesses
//   <PREFIX>EVLOG_FRAMES=FROM:TO frames logged (inclusive; default all)
//   <PREFIX>EVLOG_KINDS=RULES    kinds logged, with the shared selector of select.h (NAME, .class, #level, -exclusion); default #debug (everything but "trace" kinds)
//   <PREFIX>EVLOG_MEM=ADDR:LEN[,ADDR:LEN]   hex ranges: writes into them are logged as the "mem.w" kind when the platform declares it
#include <stdint.h>
#include <stddef.h>

typedef struct { const char *name; const char *a, *b, *v; const char *classes; int level; } DpEvKind;   // labels NULL = unused word; classes "cd,irq"; level DP_LV_* (select.h)

typedef struct DpEvLog DpEvLog;
// NULL when the log is off.  `platform` and the declared kinds go to the header.
DpEvLog *dp_evlog_open(const char *prefix, const char *platform, const DpEvKind *kinds, unsigned n);
// 1 when kind `k` (index in the declaration) is logged at `frame`: the cheap test before building an event
int dp_evlog_wants(const DpEvLog *l, unsigned k, uint64_t frame);
// 1 when [addr, addr+width) overlaps a watched memory range
int dp_evlog_mem_hit(const DpEvLog *l, uint32_t addr, unsigned width);
void dp_evlog_emit(DpEvLog *l, uint64_t frame, uint64_t tick, unsigned cpu, unsigned k, uint32_t pc, uint32_t a, uint32_t b, uint32_t v);
// the hook an EVLOG_DUMP rule calls with a reason (deepeel: a flight dump of the frame)
void dp_evlog_set_trigger(void (*fn)(const char *why));
void dp_evlog_close(DpEvLog *l);
#endif
