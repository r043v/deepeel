#include "p8_png.h"
#include <stdio.h>

int main(void)
{
    static unsigned char input[P8_PNG_LIMIT + 1], output[P8_PNG_BYTES];
    size_t n = fread(input, 1, sizeof input, stdin);
    if (ferror(stdin)) return 2;
    if (!p8_png_decode(input, n, output)) return 1;
    return fwrite(output, 1, sizeof output, stdout) == sizeof output ? 0 : 2;
}
