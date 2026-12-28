/* Storage for the globals MdFull expects (md_full.h declares them const;
 * defined here, in a unit that does not include that header). */
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include "mdmach.h"

uint8_t md_rom[DP_MD_ROM_MAX];
uint32_t md_rom_size;

/* md_rom is shared by every worker thread: a worker attaching its machine must not rewrite
 * (zero, then copy) the bytes the others are executing.  The same ROM is loaded once. */
static pthread_mutex_t rom_lock = PTHREAD_MUTEX_INITIALIZER;
void dp_mdrom_set(const uint8_t *rom, size_t size) {
    pthread_mutex_lock(&rom_lock);
    if (md_rom_size != (uint32_t)size || memcmp(md_rom, rom, size) != 0) {
        /* clear only what the previous ROM left past this one: the rest of the array stays untouched pages */
        if (md_rom_size > size) memset(md_rom + size, 0, md_rom_size - size);
        memcpy(md_rom, rom, size);
        md_rom_size = (uint32_t)size;
    }
    pthread_mutex_unlock(&rom_lock);
}

uint32_t dp_mdrom_peek32(uint32_t a) {
    if (md_rom_size < 4u || a > md_rom_size - 4u) return 0;
    return (uint32_t)md_rom[a] << 24 | (uint32_t)md_rom[a + 1] << 16 |
           (uint32_t)md_rom[a + 2] << 8 | md_rom[a + 3];
}

/* The native (generated-code) stepper is not built here: deepeel always runs
 * the interpreter so every instruction passes the trace hooks. */
struct MdFull;
void md_full_step_native(struct MdFull *m);
void md_full_step_interp(struct MdFull *m);
void md_full_step_native(struct MdFull *m) { md_full_step_interp(m); }
