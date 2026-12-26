#include <unistd.h>
#include <string.h>
#include "gp32_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>

static void dump(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(data, 1, size, f) != size || fclose(f)) exit(1);
}

static void control(const char *command) {
    if (!getenv("GP32_PERF")) return;
    static FILE *ctl, *ack;
    if (!ctl) {
        ctl = fopen("control", "w");
        ack = fopen("ack", "r");
    }
    char line[16];
    if (!ctl || !ack || fprintf(ctl, "%s\n", command) < 0 || fflush(ctl) ||
        read(fileno(ack), line, sizeof line) < 3 || strncmp(line, "ack", 3)) exit(7);
}

int main(int argc, char **argv) {
    if (argc != 6) return 1;
    Gp32Host host = {0};
    char *options[] = {"--smc", argv[2], "--readonly"};
    S3c2400 *s = calloc(1, sizeof(*s));
    uint8_t *bios = malloc(GP32_BIOS_SIZE);
    FILE *f = fopen(argv[1], "rb");
    if (!s || !bios || !f || fread(bios, 1, GP32_BIOS_SIZE, f) != GP32_BIOS_SIZE ||
        fclose(f) || !gp32_host_options(&host, 3, options) ||
        !gp32_host_boot(&host, s, &bios, (Arm920tConfig){0}, (S3c2400Hooks){0}, (S3c2400Video){0}) ||
        !gp32_state_load(s, &host, 1, argv[3])) return 2;
    FILE *inputs = fopen(argv[4], "rb");
    char *tail;
    unsigned long end = strtoul(argv[5], &tail, 10);
    if (*tail || end > UINT32_MAX) return 3;
    if (!inputs || end <= s->frames || fseek(inputs, 2 * s->frames, SEEK_SET)) return 3;
    uint64_t first = s->frames;
    uint64_t (*boundary)[20] = calloc(end - first, sizeof *boundary);
    if (!boundary) return 3;
    uint64_t start = s->steps, skipped = s->skipped_steps, misses = s->interpreted_steps;
    uint64_t exceptions = 0;
#ifndef M0_GP32_AOT
    /* The coverage map relocates the firmware tail to address zero. */
    static unsigned char seen[GP32_RAM_SIZE + GP32_BIOS_SIZE];
    FILE *image = fopen("image.bin", "wb");
    if (!image || fwrite(s->ram, GP32_RAM_SIZE, 1, image) != 1 ||
        fwrite(bios, GP32_BIOS_SIZE, 1, image) != 1 || fclose(image)) return 6;
#endif
    control("enable");
    while (s->frames < end) {
        int lo = fgetc(inputs), hi = fgetc(inputs);
        if (hi < 0) return 4;
        s3c2400_set_buttons(s, lo | hi << 8);
        uint64_t frame = s->frames;

#ifdef M0_GP32_AOT
        if (!gp32_host_run(&host, s, 10000000, &exceptions) || frame == s->frames) return 5;
#else
        uint64_t before = s->steps;
        while (s->frames == frame) {
            uint32_t pc = s->cpu.r[15];
            uint32_t offset = pc - 0x0c000000u;
            if (pc < GP32_BIOS_SIZE) offset = GP32_RAM_SIZE + pc;
            else if (offset >= GP32_RAM_SIZE) offset = UINT32_MAX;
            if (offset < sizeof seen) seen[offset] |= (s->cpu.cpsr & 32) ? 2 : 1;
            if (s->steps - before >= 10000000 || !gp32_host_step(&host, s, &exceptions)) return 5;
        }
#endif
        if (s->frames != frame + 1 || s->skipped_steps != skipped) return 8;
        uint64_t *row = boundary[frame - first];
        row[0] = s->steps - start;
        row[1] = s->cycles;
        row[2] = exceptions;
        row[3] = s->cpu.cpsr;
        for (unsigned i = 0; i < 16; ++i) row[4 + i] = s->cpu.r[i];
    }
    control("disable");
    dump("vblanks", boundary, (end - first) * sizeof *boundary);
    free(boundary);
#ifndef M0_GP32_AOT
    FILE *map = fopen("trace.code", "w");
    if (!map) return 6;
    fprintf(map, "base 0c000000\nbios %x 00000000\n", GP32_RAM_SIZE);
    for (unsigned i = 0; i < sizeof seen; ++i) {
        if (seen[i] & 1) fprintf(map, "%x 4 natural arm\n", i);
        if (seen[i] & 2) fprintf(map, "%x 2 natural thumb\n", i);
    }
    if (fclose(map)) return 6;
#endif
    dump("regs", s->cpu.r, sizeof s->cpu.r);
    dump("cpsr", &s->cpu.cpsr, sizeof s->cpu.cpsr);
    dump("sdram", s->ram, GP32_RAM_SIZE);
    dump("pixels", s->pixels, GP32_LCD_WIDTH * GP32_LCD_HEIGHT * sizeof(*s->pixels));
    printf("executed=%" PRIu64 " fallback=%" PRIu64 " exceptions=%" PRIu64 "\n",
           s->steps - start, s->interpreted_steps - misses, exceptions);
    fclose(inputs);
    return !gp32_host_close(&host, s);
}
