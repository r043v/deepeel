/* Link the GBA interpreter with -Wl,--wrap=gba_step for a sites.tsv profile. */
#include "gba_core.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    unsigned pc, thumb, visits, taken, loads, stores, address, varied;
} Site;

static Site sites[65536];

static void observe(void *context, uint32_t address, unsigned size, unsigned write, uint32_t value) {
    (void)size;
    (void)value;
    Site *site = context;
    if (write) ++site->stores;
    else {
        if (site->loads && site->address != address) site->varied = 1;
        site->address = address;
        ++site->loads;
    }
}

Armv4tExit __real_gba_step(GbaBus *);

Armv4tExit __wrap_gba_step(GbaBus *g) {
    unsigned pc = g->cpu.r[15], thumb = !!(g->cpu.cpsr & A4_T);
    if (g->halted || (gba_irq_line(g) && !(g->cpu.cpsr & 128))) return __real_gba_step(g);
    unsigned index = ((pc >> 1) + thumb) & 65535;
    for (unsigned n = 0; sites[index].visits &&
         (sites[index].pc != pc || sites[index].thumb != thumb); ++n) {
        if (n == 65535) abort();
        index = (index + 1) & 65535;
    }
    Site *site = &sites[index];
    site->pc = pc;
    site->thumb = thumb;
    if (!++site->visits || g->trace || g->trace_dma) abort();
    void *saved = g->trace_context;
    g->trace_context = site;
    g->trace = observe;
    Armv4tExit result = __real_gba_step(g);
    g->trace = NULL;
    g->trace_context = saved;
    if (g->cpu.r[15] <= pc && result != A4_TRAP) ++site->taken;
    return result;
}

__attribute__((destructor)) static void report(void) {
    FILE *out = fopen("sites.tsv", "w");
    if (!out) abort();
    for (unsigned i = 0; i < 65536; ++i) {
        Site *s = &sites[i];
        if (s->visits && fprintf(out, "%08x %s %u %u %u %u %08x %u\n", s->pc,
                s->thumb ? "thumb" : "arm", s->visits, s->taken, s->loads,
                s->stores, s->address, s->varied) < 0) abort();
    }
    if (fclose(out)) abort();
}
