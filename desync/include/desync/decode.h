// decode.h: what a machine adds to a comparison.  The comparator knows blocks of bytes and nothing else; a decoder names what a
// differing byte means on its machine.  dp_dsy_decoders_builtin (src/decode) registers the ones shipped here; a program embedding
// libdesync may add its own, or none.
#pragma once
#include "desync/desync.h"
#include "dsy4/reader.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DpDsyDecoder {
    const char *platform;   // the name given by --platform, a manifest or a capture's header
    // under a differing block of the divergence report (called for every decoder: match on the block's name and size)
    void (*block)(FILE *out, const DpDsyOptions *o, const DsyBlk *a, const DsyBlk *b);
    // one side's whole record at the divergence, and once when both sides have stood still for 8 frames (called for every decoder)
    void (*record)(FILE *out, const DsyRec *r, char side);
    // the "note" of `desync inspect --platform NAME`: known landmarks at the first divergence
    void (*note)(const DsyRec *a, const DsyRec *b, char *out, size_t cap);
    // bus address of offset 0 of the domain "wram" and of its mirror (`desync explain`); mirror_size 0 = none
    int has_wram; uint32_t wram_base, mirror_base, mirror_size;
    const char *types;      // typemap.h text: registers and their named bits
} DpDsyDecoder;
void dp_dsy_decoder_add(const DpDsyDecoder *d);   // `d` must stay valid; at most 64
const DpDsyDecoder *dp_dsy_decoder_at(unsigned i);   // NULL past the end
const DpDsyDecoder *dp_dsy_decoder_find(const char *platform);
int dp_dsy_ignored(const DpDsyOptions *o, const char *block, uint32_t offset);   // inside an --ignore range
void dp_dsy_decoders_builtin(void);   // idempotent
#ifdef __cplusplus
}
#endif
