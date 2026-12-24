// builtin.c: the machines this tool can name things for.  A machine with nothing to decode only gives its work-RAM address.
#include "desync/decode.h"
#include <pthread.h>
extern const DpDsyDecoder dp_decoder_saturn, dp_decoder_neogeo;
static const DpDsyDecoder g_plain[] = {
    { .platform = "snes", .has_wram = 1, .wram_base = 0x7E0000, .mirror_size = 0x2000 },
    { .platform = "nes", .has_wram = 1, .mirror_base = 0x800, .mirror_size = 0x800 },
    { .platform = "md", .has_wram = 1, .wram_base = 0xFF0000 },
    { .platform = "sms", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "gg", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "sg", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "msx", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "gb", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "gbc", .has_wram = 1, .wram_base = 0xC000 },
    { .platform = "pce", .has_wram = 1, .wram_base = 0x2000 },
};
static void add_all(void) {
    dp_dsy_decoder_add(&dp_decoder_saturn);
    dp_dsy_decoder_add(&dp_decoder_neogeo);
    for (unsigned i = 0; i < sizeof g_plain / sizeof *g_plain; i++) dp_dsy_decoder_add(&g_plain[i]);
}
void dp_dsy_decoders_builtin(void) { static pthread_once_t once = PTHREAD_ONCE_INIT; pthread_once(&once, add_all); }
