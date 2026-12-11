// Windows only: the desync reference pipe (a FIFO fed by an external emulator process) is not ported; the entry points report it.
#include "../core/refpipe.h"
#include <stdio.h>
int dp_desync_ingest(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "deepeel: desync reference pipes are not available on Windows\n"); return 1; }
DpRefOut *dp_refout_open(void) { return NULL; }
int dp_refout_frame(DpRefOut *o, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *lens,
                    const uint32_t *px, int w, int h) { (void)o; (void)frame; (void)n; (void)names; (void)data; (void)lens; (void)px; (void)w; (void)h; return 0; }
void dp_refout_close(DpRefOut *o) { (void)o; }
int dp_refout_wants_screen(void) { return 0; }
int dp_refout_supervise(const char *sub, int argc, char **argv, const char *out, long first, long last, const char *feed, int aligned) {
    (void)sub; (void)argc; (void)argv; (void)out; (void)first; (void)last; (void)feed; (void)aligned; return -1;
}
