// dos_native_host: the native host of a DOS program, the last link of `deepeel PROGRAM.EXE` on DOS.
// It embeds deepeel's own DOS machine (real-mode MZ/COM, or the flat LE/DPVI loader), so the chain
// ROM -> native executable exists where m0boy has a DOS runtime but no x86 recompiler.
//   dos_native_host PROGRAM[.EXE|.COM] [--real] [--steps N] [--frames N] [--capture FILE.dsy [--capture-from STEP] [--capture-every N]]
// A flat LE program runs as LE; --real runs its MZ stub instead.
// --capture records the machine before each instruction (the reference side of `deepeel desync`).
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../src/core/dpmachine.h"
#include "../src/core/dsy_capture.h"
#include "dsy4/writer.h"

enum { DOS_FRAME_STEPS = 262144 };

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (*size = (size_t)ftell(f)) == 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    uint8_t *d = malloc(*size);
    if (d && fread(d, 1, *size, f) != *size) { free(d); d = NULL; }
    fclose(f);
    return d;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: dos_native_host PROGRAM[.EXE|.COM] [--real] [--steps N] [--frames N] [--capture FILE.dsy [--capture-from STEP] [--capture-every N]]\n");
        return 2;
    }
    const char *rom = argv[1];
    uint64_t steps = 100000000ull, capture_from = 0, capture_every = 1;
    const char *capture = NULL;
    int real = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = strtoull(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) steps = strtoull(argv[++i], NULL, 0) * DOS_FRAME_STEPS;
        else if (!strcmp(argv[i], "--real")) real = 1;
        else if (!strcmp(argv[i], "--capture") && i + 1 < argc) capture = argv[++i];
        else if (!strcmp(argv[i], "--capture-from") && i + 1 < argc) capture_from = strtoull(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--capture-every") && i + 1 < argc) capture_every = strtoull(argv[++i], NULL, 0);
        else { fprintf(stderr, "dos_native_host: unknown option %s\n", argv[i]); return 2; }
    }
    size_t size = 0;
    uint8_t *image = read_file(rom, &size);
    if (!image) { perror(rom); return 1; }
    const char *base = strrchr(rom, '/'); base = base ? base + 1 : rom;
    const char *dot = strrchr(base, '.');
    const int com = dot && !strcasecmp(dot, ".com");
    const int le = !real && dp_dos_is_le(image, size);   // checked first: an LE program carries an MZ stub
    DpMachine *m = le ? dp_machine_dos_hle(image, size, rom) : dp_machine_dos(image, size, com, base, NULL, 0);
    if (m) fprintf(stderr, "dos_native_host: mode: %s, interpreted\n", le ? "flat LE" : "real mode MZ/COM");
    if (!m) {
        fprintf(stderr, "dos_native_host: cannot load %s (MZ/COM real mode or flat LE)\n", rom);
        free(image);
        return 1;
    }
    dp_dos_count_iterations(m); // steps then line up with the translated host's in deepeel desync
    uint64_t ran = 0;
    if (!capture_every) capture_every = 1;
    DpDsyWriter writer;
    if (capture && !dp_dsy_open(&writer, capture)) { perror(capture); m->close(m); free(image); return 1; }
    int failed = 0;
    while (ran < steps && dp_dos_can_step(m)) {
        if (capture && ran >= capture_from && !(ran % capture_every) && !dp_dsy_capture(&writer, m, (uint32_t)ran + 1)) { failed = 1; break; }
        if (!m->run(m)) break;
        ran++;
    }
    if (capture) dp_dsy_close(&writer);
    if (failed) { fprintf(stderr, "dos_native_host: capture failed at step %llu\n", (unsigned long long)ran); m->close(m); free(image); return 1; }
    const int stopped = !dp_dos_can_step(m);
    if (!stopped) dp_dos_stop_report(m);
    printf("steps=%llu stopped=%d\n", (unsigned long long)ran, stopped);
    m->close(m);
    free(image);
    return stopped ? 0 : 1;
}
