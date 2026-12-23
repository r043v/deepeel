#include "dputil.h"
#include "zip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *du_zip_member(const char *zip, const char *name, size_t *len) {
    size_t n; uint8_t *z = du_read_file(zip, &n);
    if (!z) return NULL;
    if (!dp_zip_is(z, n)) { snprintf(du_err, sizeof du_err, "%s is not a zip archive", zip); free(z); return NULL; }
    char needle[256]; snprintf(needle, sizeof needle, "=%s", name);
    size_t out = 0; uint8_t *r = dp_zip_read(z, n, needle, &out, NULL);
    free(z);
    if (!r) { snprintf(du_err, sizeof du_err, "%s: no entry %s", zip, name); return NULL; }
    // dp_zip_read yields a NUL-terminated buffer only for stored entries: always hand out a terminated copy
    uint8_t *t = malloc(out + 1); memcpy(t, r, out); t[out] = 0; free(r);
    if (len) *len = out;
    return t;
}
