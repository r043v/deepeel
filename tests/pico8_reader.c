/* Host-only F0 oracle. Reuse the converter's NUL handling and buffer layout. */
#include "p8c.c"

static int save(const char *name, const void *bytes, size_t size) {
    FILE *out = fopen(name, "wb");
    if (!out) return 0;
    size_t written = fwrite(bytes, 1, size, out);
    return fclose(out) == 0 && written == size;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    static uint8_t scratch[128 * 1024];
    static char source[128 * 1024];
    m_file_buffer = malloc(sizeof scratch);
    if (!m_file_buffer) return 2;
    const char *copy = escape_nuls(argv[1]);
    int status = parse_cart_file(copy ? copy : argv[1], cart, scratch, scratch, source, NULL);
    if (copy) remove(copy);
    fprintf(stderr, "parse_cart_file=%d\n", status);
    if (status) return 1;
    size_t length = strnlen(source, sizeof source);
    if (length == sizeof source || !save("cart.bin", cart, CART_BYTES) ||
        !save("source.lua", source, length)) return 2;
    return 0;
}
