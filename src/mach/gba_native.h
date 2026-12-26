// gba_native.h: the blocks compiled while a Game Boy Advance program runs (gba_native.cpp).
//
// The unit of compilation is the straight run the kernel does not look at. Every
// instruction has a step (one instruction, as gba_step runs it); an entry whose run has
// instructions gets a block running them. Nothing is interpreted again once compiled: a
// step in the common core is code just discovered, on its way to the compiler.
#ifndef DP_GBA_NATIVE_H
#define DP_GBA_NATIVE_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
// One compiled unit. It takes the bus and returns the steps it ran; 0: the processor
// sleeps and nothing wakes it; -n: n steps ran and the code in RAM no longer is the
// one the unit was compiled from.
typedef int (*GbaRun)(void *);
typedef struct GbaNative GbaNative;
typedef struct GbaNativeSite GbaNativeSite;

// What the machine reads of a site, shared by every machine of the cartridge.
typedef struct {
    GbaNativeSite *site;
    GbaRun step, block;    // the block is NULL when length is 0
    unsigned length;       // the steps of the block
    int entry, last;       // a run starts here; a run ends here (the kernel steps in there)
} GbaSite;

// `abi` tells the layout of the machine the blocks are compiled against.
GbaNative *gba_native_open(unsigned abi);
void gba_native_close(GbaNative *);

// The shared site of an instruction. 1: compiled (out is filled); 0: known to the
// compiler, not compiled yet; -1: unknown, or changed since: the machine asks for it.
int gba_native_site(GbaNative *, uint32_t tag, uint32_t word, GbaSite *out);
// A site known to the compiler: 1 once compiled (out is filled).
int gba_native_poll(GbaSite *out);
// Ask for the steps of `words`, a run whose first instruction is `tag` (pc | Thumb bit) and
// whose last is the one the kernel steps in at, and for the block of that entry.
void gba_native_request(GbaNative *, uint32_t tag, const uint32_t *words, unsigned n, int rom);
// The code at the site changed since its compilation: it will be asked for again.
void gba_native_stale(GbaNative *, GbaNativeSite *);
// Waits until every run asked for is compiled, or left to the core.
void gba_native_wait(GbaNative *, GbaNativeSite *);
void gba_native_settle(GbaNative *);

#ifdef __cplusplus
}
#endif
#endif
