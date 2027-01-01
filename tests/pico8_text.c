/* Standalone reader test, without the legacy compiler or library. */
#include <stdint.h>
#ifdef TEST_PNG
#include "p8_png.h"
#define read_cart p8_read_png
#else
#include "p8_text.h"
#define read_cart p8_read_text
#endif
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    static uint8_t cart[0x4300];
    static char source[128*1024];
    if (argc != 2) return 2;
    if (read_cart(argv[1], cart, source, sizeof source)) return 1;
    FILE *f = fopen("cart.bin", "wb");
    if (!f || fwrite(cart, 1, sizeof cart, f) != sizeof cart || fclose(f)) return 2;
    f = fopen("source.lua", "wb");
    if (!f || fputs(source, f) < 0 || fclose(f)) return 2;
    return 0;
}
