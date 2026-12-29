/* Stream the production HLE image to the guard without loading a real BIOS. */
#include "neogeo_bios_hle.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
    static const uint8_t blank[0x20000] = {0};
    NgRom stub = {blank, sizeof blank};
    NgRoms roms = {.p = stub, .bios = stub, .m = stub};
    NgMachine *m = ng_create(&roms);
    if (!m) return 1;
    int ok = ng_bios_hle_enable(m, ng_bios_variant("euro"));
    NgRoms after;
    ng_cart_roms(m, &after);
    NgRom image = after.bios;
    ok = ok && image.bytes && image.bytes != blank && image.size == sizeof blank
         && fwrite(image.bytes, 1, image.size, stdout) == image.size && !fflush(stdout);
    ng_destroy(m);
    return ok ? 0 : 1;
}
