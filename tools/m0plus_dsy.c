/* Reference capture of a Pokitto firmware on deepeel's machine, the side a
 * recompiled host's --capture is compared against with `deepeel desync`.
 *
 *   m0plus_dsy FIRMWARE.bin OUT.dsy --steps N [--capture-every N] */
#include "core/dpmachine.h"
#include "core/dsy_capture.h"
#include "lpc11u68.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    uint64_t steps = 0, every = 1;
    const char *in = NULL, *out = NULL;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = strtoull(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--capture-every") && i + 1 < argc) every = strtoull(argv[++i], 0, 0);
        else if (!in) in = argv[i];
        else out = argv[i];
    }
    if (!in || !out || !steps || !every) {
        fprintf(stderr, "usage: %s FIRMWARE.bin OUT.dsy --steps N [--capture-every N]\n", argv[0]);
        return 2;
    }
    static uint8_t image[256 * 1024];
    FILE *f = fopen(in, "rb");
    if (!f) { perror(in); return 2; }
    const size_t size = fread(image, 1, sizeof image, f);
    fclose(f);
    DpMachine *m = dp_machine_m0plus(1, image, size);
    if (!m) { fputs("cannot start the machine\n", stderr); return 1; }
    /* a linear run: the flash is writable through IAP, erased past the image, as
     * on the recompiled host.  The board is the first member of the machine. */
    static uint8_t flash[sizeof image];
    memset(flash, 0xff, sizeof flash);
    memcpy(flash, image, size);
    lpc11u68_flash((Lpc11u68 *)m->impl, flash, sizeof flash);
    DpDsyWriter w;
    if (!dp_dsy_open(&w, out)) { perror(out); return 2; }
    int ok = 1;
    for (uint64_t done = 1; ok && done <= steps; ++done) {
        if (!m->run(m)) break;
        if (done % every == 0) ok = dp_dsy_capture(&w, m, (uint32_t)(done / every));
    }
    dp_dsy_close(&w);
    m->close(m);
    return !ok;
}
