// decoder.c: the registry behind decode.h.
#include "desync/decode.h"
#include "dsy4/typemap.h"
#include <string.h>
static const DpDsyDecoder *g_dec[64];
static unsigned g_ndec;
void dp_dsy_decoder_add(const DpDsyDecoder *d) {
    if (!d || !d->platform) return;
    for (unsigned i = 0; i < g_ndec; i++) if (g_dec[i] == d) return;
    if (g_ndec == sizeof g_dec / sizeof *g_dec) { fprintf(stderr, "desync: too many decoders, %s dropped\n", d->platform); return; }
    g_dec[g_ndec++] = d;
    if (d->types) dp_types_register(d->platform, d->types);
}
const DpDsyDecoder *dp_dsy_decoder_at(unsigned i) { return i < g_ndec ? g_dec[i] : NULL; }
const DpDsyDecoder *dp_dsy_decoder_find(const char *platform) {
    for (unsigned i = 0; platform && i < g_ndec; i++) if (!strcmp(g_dec[i]->platform, platform)) return g_dec[i];
    return NULL;
}
