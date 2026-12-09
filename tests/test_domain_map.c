// test_domain_map: the declared-state map assembles what a machine declares (widths, byte orders, merged runs, scratch hooks, variable
// length, absent domains) and names the fields back.
#include "../src/core/domain_map.h"
#include "../src/core/dpmachine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "test_domain_map: FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static struct { uint32_t a, b; uint16_t w[4]; uint64_t big; uint8_t mem[16]; } S;
static int refreshed, show = 1;
static struct { uint8_t lo; uint32_t rel; } scratch;
static uint8_t rows[64]; static const void *rows_p = rows; static size_t rows_n;
static int refresh(void *c) { (void)c; refreshed++; scratch.lo = (uint8_t)(S.big & 0xa1); scratch.rel = (uint32_t)(S.big - 5); return 1; }
static int wanted_not_mem(const char *n) { return strcmp(n, "mem"); }

static size_t fill_cb(void *c, uint8_t *dst, size_t len) { (void)c; dst[0] = 0x7e; return len < 2 ? len : 2; }
static const char *view_data = "xyz"; static size_t view_len = 3;
static const void *view_cb(void *c, size_t *len) { (void)c; *len = view_len; return view_data; }

int main(void) {
    for (unsigned i = 0; i < 16; i++) S.mem[i] = (uint8_t)(0x40 + i);
    S.a = 0x11223344; S.b = 0x55667788; S.big = 0x0102030405060700ull;
    for (unsigned i = 0; i < 4; i++) S.w[i] = (uint16_t)(0xa000 + i);
    DpDomainMap *m = dp_dm_new();
    DpDm *z;
    // 1) one raw run: exposed in place
    dp_dm_bytes(dp_dm_domain(m, "mem"), "mem", S.mem, sizeof S.mem);
    // 2) adjacent members merge; a narrowed member keeps its low bytes; a big-endian field is swapped; derived values come from a scratch
    z = dp_dm_domain(m, "regs");
    dp_dm_pre(z, refresh, NULL);
    dp_dm_field(z, "a", &S.a, 4, 4); dp_dm_field(z, "b", &S.b, 4, 4);
    dp_dm_field(z, "w0_narrow", &S.w[0], 2, 1);
    dp_dm_array(z, "w", S.w, 2, 4);
    dp_dm_order(z, 1); dp_dm_field(z, "be", &S.a, 4, 4); dp_dm_order(z, 0);
    dp_dm_field(z, "lo", &scratch.lo, 1, 1); dp_dm_field(z, "rel", &scratch.rel, 4, 4);
    dp_dm_pad(z, 2);
    // 3) variable length last; absent when empty
    z = dp_dm_domain(m, "rows");
    dp_dm_bytes_var(z, "rows", &rows_p, &rows_n);
    // 4) a flag gates a domain
    z = dp_dm_domain(m, "image");
    dp_dm_when(z, &show);
    dp_dm_bytes(z, "px", S.mem, 4);

    DpDomain out[8];
    unsigned n = dp_dm_domains(m, out, 8, NULL);
    CHECK(n == 3);                                                       // mem, regs, image (rows is empty)
    CHECK(!strcmp(out[0].name, "mem") && out[0].data == S.mem && out[0].len == 16);   // in place, no copy
    CHECK(!strcmp(out[1].name, "regs") && out[1].len == 4 + 4 + 1 + 8 + 4 + 1 + 4 + 2);
    const uint8_t *r = out[1].data;
    CHECK(r[0] == 0x44 && r[3] == 0x11 && r[4] == 0x88);                // little-endian
    CHECK(r[8] == 0x00);                                                // narrowed: low byte of 0xa000
    CHECK(r[9] == 0x00 && r[10] == 0xa0 && r[11] == 0x01 && r[12] == 0xa0);   // w[0], w[1]
    CHECK(r[17] == 0x11 && r[20] == 0x44);                              // big-endian copy of a (offset 9+8)
    CHECK(r[21] == (S.big & 0xa1) && r[22] == (uint8_t)(S.big - 5));   // derived through the scratch
    CHECK(r[26] == 0 && r[27] == 0);                                    // pad
    CHECK(refreshed == 1);
    // variable length appears once non-empty; the flag removes a domain; `wanted` skips one before assembling it
    memcpy(rows, "abcdef", 6); rows_n = 6; show = 0;
    n = dp_dm_domains(m, out, 8, wanted_not_mem);
    CHECK(n == 2 && !strcmp(out[0].name, "regs") && !strcmp(out[1].name, "rows") && out[1].len == 6 && !memcmp(out[1].data, "abcdef", 6));
    CHECK(refreshed == 2);
    // names
    FILE *f = tmpfile();
    CHECK(f && dp_dm_describe(m, f));
    rewind(f);
    char path[] = "/tmp/dm_names_XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    FILE *g = fdopen(fd, "w");
    char line[256];
    while (fgets(line, sizeof line, f)) fputs(line, g);
    fclose(g); fclose(f);
    DpDmNames *nm = dp_dm_names_load(path);
    unlink(path);
    CHECK(nm);
    uint32_t fo = 0;
    const char *nme = dp_dm_names_at(nm, "regs", 6, &fo);
    CHECK(nme && !strcmp(nme, "b") && fo == 4);
    CHECK(!strcmp(dp_dm_names_at(nm, "regs", 14, &fo), "w") && fo == 9);
    CHECK(!dp_dm_names_at(nm, "regs", 200, NULL));
    dp_dm_names_free(nm);
    dp_dm_free(m);
    // callbacks: a field the machine writes into deepeel's buffer, then a run it points at (in place when alone)
    DpDomainMap *d = dp_dm_new();
    z = dp_dm_domain(d, "dyn");
    dp_dm_fill(z, "f", 4, fill_cb, NULL);
    dp_dm_view(z, "v", view_cb, NULL);
    dp_dm_view(dp_dm_domain(d, "alone"), "v", view_cb, NULL);
    n = dp_dm_domains(d, out, 8, NULL);
    CHECK(n == 2 && out[0].len == 7 && out[0].data[0] == 0x7e && out[0].data[2] == 0 && !memcmp(out[0].data + 4, "xyz", 3));
    CHECK(out[1].data == (const uint8_t *)view_data && out[1].len == 3);
    view_len = 0;
    CHECK(dp_dm_domains(d, out, 8, NULL) == 1);   // the empty view is absent, the fill with nothing behind it still records its 4 bytes
    dp_dm_free(d);
    puts("test_domain_map: ok");
    return 0;
}
