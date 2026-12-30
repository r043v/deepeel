#include <unistd.h>
#include <string.h>
#include "gp32_state.h"
#include "dsy4/evlog.h"
#include "dsy4/select.h"
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>

static void dump(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(data, 1, size, f) != size || fclose(f)) exit(1);
}

/* The LCD scans columns from bottom to top. Keep the raw media hash unchanged. */
static void capture_frame(const S3c2400 *s) {
    char path[64];
    snprintf(path, sizeof path, "frame-%08" PRIu64 ".ppm", (uint64_t)s->frames);
    FILE *f = fopen(path, "wb");
    if (!f || fprintf(f, "P6\n%u %u\n255\n", GP32_LCD_HEIGHT, GP32_LCD_WIDTH) < 0) exit(6);
    for (unsigned y = 0; y < GP32_LCD_WIDTH; ++y) {
        uint8_t row[3 * GP32_LCD_HEIGHT];
        for (unsigned x = 0; x < GP32_LCD_HEIGHT; ++x) {
            uint32_t pixel = s->pixels[x * GP32_LCD_WIDTH + GP32_LCD_WIDTH - 1 - y];
            row[3 * x] = pixel >> 16;
            row[3 * x + 1] = pixel >> 8;
            row[3 * x + 2] = pixel;
        }
        if (fwrite(row, 1, sizeof row, f) != sizeof row) exit(6);
    }
    if (fclose(f)) exit(6);
}

static uint64_t digest(uint64_t hash, const void *data, size_t size) {
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

static void sample(void *context, int16_t left, int16_t right, unsigned rate) {
    uint64_t *audio = context;
    uint32_t values[] = { (uint16_t)left, (uint16_t)right, rate };
    ++audio[0];
    audio[1] = digest(audio[1], values, sizeof values);
}

#ifndef M0_GP32_AOT
typedef struct {
    uint64_t visits, taken, loads, stores;
    uint32_t address;
    bool varied;
} Site;

static void access_data(void *context, const Arm920tAccess *event) {
    Site *site = *(Site **)context;
    if (!site) return;
    if (event->kind == S3C2400_LOAD) {
        if (site->loads && site->address != event->virtual_address) site->varied = true;
        site->address = event->virtual_address;
        ++site->loads;
    } else if (event->kind == S3C2400_STORE) ++site->stores;
}
#endif

/* DEEPEEL_EVLOG=path: interrupt requests and entries for `deepeel desync evdiff`. */
static DpEvLog *events;

static void irq_event(const S3c2400 *s, uint64_t cycle, unsigned source, S3c2400IrqEvent event) {
    if (dp_evlog_wants(events, event, s->frames))
        dp_evlog_emit(events, s->frames, cycle, 0, event, s->cpu.r[15], source, 0, s->cpu.cpsr);
}

static void open_events(void) {
    static const DpEvKind kinds[] = {
        {"irq.raise", "source", NULL, "cpsr", "irq", DP_LV_INFO},
        {"irq.merge", "source", NULL, "cpsr", "irq", DP_LV_INFO},
        {"irq.serve", "source", NULL, "cpsr", "irq", DP_LV_INFO},
        {"frame.lcd", "buffer", NULL, NULL, "video", DP_LV_INFO},
        {"frame.pixels", "hash_hi", "hash_lo", NULL, "video", DP_LV_INFO},
        {"frame.audio", "hash_hi", "hash_lo", "samples", "audio", DP_LV_INFO},
    };
    events = dp_evlog_open("DEEPEEL_", "gp32", kinds, sizeof kinds / sizeof kinds[0]);
    if (events) s3c2400_irq_observer = irq_event;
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
    bool checkpoint = !strcmp(argv[3], "--checkpoint");
    Gp32Host host = {.hle = true, .exec_path = argv[1]};
    char *options[] = {"--smc", argv[2], "--readonly"};
    S3c2400 *s = calloc(1, sizeof(*s));
    uint8_t *bios = NULL;
    if (!s || (strcmp(argv[2], "-") && !gp32_host_options(&host, 3, options)) ||
        !gp32_host_boot(&host, s, &bios, (Arm920tConfig){0}, (S3c2400Hooks){0}, (S3c2400Video){0}))
        return 2;
    /* Bind checkpoints to the direct HLE boot image. Legacy BIOS states used 1. */
    uint64_t identity = digest(UINT64_C(14695981039346656037), s->ram, GP32_RAM_SIZE) | (UINT64_C(1) << 63);
    if (!checkpoint && !gp32_state_load(s, &host, identity, argv[3])) return 2;
    FILE *inputs = fopen(argv[4], "rb");
    char *tail;
    unsigned long end = strtoul(argv[5], &tail, 10);
    if (*tail || end > UINT32_MAX) return 3;
    if (!inputs || end <= s->frames || fseek(inputs, 2 * s->frames, SEEK_SET)) return 3;
    const char *interval = getenv("GP32_CAPTURE_EVERY");
    unsigned long every = interval ? strtoul(interval, &tail, 10) : 0;
    if (interval && (!every || every > UINT32_MAX || *tail || *interval == '-')) return 3;
    if (checkpoint) {
        uint64_t exceptions = 0;
        while (s->frames < end) {
            uint64_t frame = s->frames;
            int lo = fgetc(inputs), hi = fgetc(inputs);
            if (hi < 0) return 4;
            s3c2400_set_buttons(s, lo | hi << 8);
            if (!gp32_host_run(&host, s, 10000000, &exceptions) || s->frames != frame + 1)
                return 5;
            if (every && !(s->frames % every)) capture_frame(s);
        }
        if (fclose(inputs) || !gp32_state_save(s, &host, identity, "checkpoint.state")) return 6;
        return !gp32_host_close(&host, s);
    }
    uint64_t first = s->frames;
    uint64_t (*boundary)[20] = calloc(end - first, sizeof *boundary);
    if (!boundary) return 3;
    const uint64_t seed = UINT64_C(14695981039346656037);
    uint64_t audio[2] = {0, seed};
    FILE *media = NULL;
    if (getenv("GP32_VERIFY_MEDIA")) {
        media = fopen("media.tsv", "w");
        if (!media) return 3;
        s->audio = (S3c2400Audio){sample, audio};
    }
    uint64_t start = s->steps, skipped = s->skipped_steps, misses = s->interpreted_steps;
    uint64_t exceptions = 0;
#ifndef M0_GP32_AOT
    static unsigned char seen[GP32_RAM_SIZE];
    Site *sites = NULL, *current = NULL;
    if (getenv("GP32_PROFILE_LOOPS")) {
        sites = calloc(sizeof seen, sizeof *sites);
        if (!sites) return 6;
        s->cpu.config.access = access_data;
        s->cpu.config.context = &current;
    }
    FILE *image = fopen("image.bin", "wb");
    if (!image || fwrite(s->ram, GP32_RAM_SIZE, 1, image) != 1 || fclose(image)) return 6;
#endif
    open_events();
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
            if (offset < sizeof seen) seen[offset] |= (s->cpu.cpsr & 32) ? 2 : 1;
            if (sites) {
                unsigned mode = !!(s->cpu.cpsr & 32);
                current = offset < sizeof seen ? sites + (offset & ~1u) + mode : NULL;
                if (current) ++current->visits;
            }
            uint64_t prior = exceptions;
            if (s->steps - before >= 10000000 || !gp32_host_step(&host, s, &exceptions)) return 5;
            if (current && exceptions == prior && s->cpu.r[15] <= pc)
                ++current->taken;
        }
#endif
        if (s->frames != frame + 1 || s->skipped_steps != skipped) return 8;
        if (media) {
            uint64_t pixels = digest(seed, s->pixels, sizeof s->pixels);
            if (dp_evlog_wants(events, 4, frame + 1))
                dp_evlog_emit(events, frame + 1, s->cycles, 0, 4, s->cpu.r[15],
                              pixels >> 32, (uint32_t)pixels, 0);
            if (dp_evlog_wants(events, 5, frame + 1))
                dp_evlog_emit(events, frame + 1, s->cycles, 0, 5, s->cpu.r[15],
                              audio[1] >> 32, (uint32_t)audio[1], audio[0]);
            if (fprintf(media, "%" PRIu64 "\t%016" PRIx64 "\t%" PRIu64 "\t%016" PRIx64
                        "\t%016" PRIx64 "\t%d\n", frame + 1,
                        pixels, audio[0], audio[1],
                        digest(seed, s->eeprom, sizeof s->eeprom), s->smc.dirty) < 0) return 6;
            audio[0] = 0;
            audio[1] = seed;
        }
        if (every && !(s->frames % every)) capture_frame(s);
        if (dp_evlog_wants(events, 3, frame + 1)) /* the buffer shown at the end of the frame */
            dp_evlog_emit(events, frame + 1, s->cycles, 0, 3, s->cpu.r[15], s->lcd[5], 0, 0);
        uint64_t *row = boundary[frame - first];
        row[0] = s->steps - start;
        row[1] = s->cycles;
        row[2] = exceptions;
        row[3] = s->cpu.cpsr;
        for (unsigned i = 0; i < 16; ++i) row[4 + i] = s->cpu.r[i];
    }
    control("disable");
#ifdef GP32_PROFILE_RETURNS
    extern void gp32_report_returns(void);
    gp32_report_returns();
#endif
    s3c2400_irq_observer = NULL;
    dp_evlog_close(events);
    if (media) {
        if (fclose(media)) return 6;
        dump("eeprom", s->eeprom, sizeof s->eeprom);
        if (host.image_size) {
            uint64_t card = digest(seed, host.image, host.image_size);
            dump("card.hash", &card, sizeof card);
        }
    }
    dump("vblanks", boundary, (end - first) * sizeof *boundary);
    free(boundary);
#ifndef M0_GP32_AOT
    if (sites) {
        FILE *out = fopen("sites.tsv", "w");
        if (!out) return 6;
        for (unsigned i = 0; i < sizeof seen; ++i) {
            Site *v = sites + i;
            if (!v->visits) continue;
            unsigned pc = (i & ~1u) + 0x0c000000u;
            if (fprintf(out, "%08x %s %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64
                        " %08x %d\n", pc, i & 1 ? "thumb" : "arm", v->visits, v->taken,
                        v->loads, v->stores, v->address, v->varied) < 0) return 6;
        }
        if (fclose(out)) return 6;
        free(sites);
    }
    FILE *map = fopen("trace.code", "w");
    if (!map) return 6;
    fprintf(map, "base 0c000000\n");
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
