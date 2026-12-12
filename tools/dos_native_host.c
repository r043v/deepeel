// dos_native_host: the native host of a DOS program, the last link of `deepeel PROGRAM.EXE` on DOS.
// It embeds deepeel's own DOS machine (real-mode MZ/COM, or the flat LE/DPVI loader), so the chain
// ROM -> native executable exists where m0boy has a DOS runtime but no x86 recompiler.
//   dos_native_host PROGRAM[.EXE|.COM] [--steps N] [--frames N]
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../src/core/dpmachine.h"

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
        fprintf(stderr, "usage: dos_native_host PROGRAM[.EXE|.COM] [--steps N] [--frames N]\n");
        return 2;
    }
    const char *rom = argv[1];
    uint64_t steps = 100000000ull;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = strtoull(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) steps = strtoull(argv[++i], NULL, 0) * DOS_FRAME_STEPS;
        else { fprintf(stderr, "dos_native_host: unknown option %s\n", argv[i]); return 2; }
    }
    size_t size = 0;
    uint8_t *image = read_file(rom, &size);
    if (!image) { perror(rom); return 1; }
    const char *base = strrchr(rom, '/'); base = base ? base + 1 : rom;
    const char *dot = strrchr(base, '.');
    const int com = dot && !strcasecmp(dot, ".com");
    DpMachine *m = dp_machine_dos(image, size, com, base, NULL, 0);
    if (!m) m = dp_machine_dos_hle(image, size, rom);   // a flat LE/DPMI program, not real-mode MZ
    if (!m) {
        fprintf(stderr, "dos_native_host: cannot load %s (MZ/COM real mode or flat LE)\n", rom);
        free(image);
        return 1;
    }
    uint64_t ran = 0;
    while (ran < steps && dp_dos_can_step(m) && m->run(m)) ran++;
    const int stopped = !dp_dos_can_step(m);
    if (!stopped) dp_dos_stop_report(m);
    printf("steps=%llu stopped=%d\n", (unsigned long long)ran, stopped);
    m->close(m);
    free(image);
    return stopped ? 0 : 1;
}
