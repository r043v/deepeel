// gba_native_check.c: the code compiled during a run against the core, instruction for instruction.
//
// A random program runs twice from one state: on a machine that compiles what it meets, and on
// one left to the core. After every step of the kernel the two hold the same state and have run
// as many instructions. The machine runs the program once beforehand, without comparison, so that
// the compiler has compiled what it meets when the two runs are compared. Some programs run from
// the cartridge, some from IWRAM and EWRAM, which they may rewrite as they run. By default the straight runs run as blocks, which have to run then.
//
//   gba_native_check [seeds=10] [steps=3000]       DP_GBA_CHECK_TRACE=1: each step
#include "../core/dpmachine.h"
#include "gba_bus.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const DpIsa *isa;
static int trace;

static uint32_t next(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

// An instruction the processor does not know, which would call the firmware: the run would end.
static int undefined_word(int thumb, uint32_t word) {
    if (thumb) {
        const unsigned list = word >> 9 & 127;                // PUSH, POP: an empty list holds every register
        return (word >> 8) >= 0xbe || (word >> 9 & 127) == 117 || (word >> 9 & 7) == 7 ||
               ((list == 90 || list == 94) && !(word & 255));
    }
    const unsigned kind = word >> 25 & 7, low = word >> 4 & 15;
    if (kind >= 6) return 1;                                    // no coprocessor in the console
    if (kind == 3) return low != 9 && low != 11 && low != 13 && low != 15;
    if (kind == 0) return low != 0 && low != 9 && low != 13;
    return 0;
}

// An instruction whose target is in a register, or a transfer that loads the program counter:
// the program would leave the image the test wrote.
static int escaping(int thumb, uint32_t word) {
    if (!thumb) {
        const unsigned kind = word >> 25 & 7;
        if (kind <= 3) return (word >> 12 & 15) == 15;
        if (kind == 4) return (word >> 15 & 1) || ((word >> 16 & 15) == 15 && (word >> 21 & 1));
        return 0;
    }
    if ((word & 0xff00) == 0x4700) return 1;                    // BX
    if ((word >> 8 & 0xfc) == 0x44) return (word >> 8 & 3) == 3 || (word & 0x87) == 0x87;   // BX, a high register operation that writes r15
    return (word >> 9 & 127) == 94 && (word & 0x100);            // POP with the program counter
}

// One instruction of the given set at `at`, in an image of `size` bytes. Four out of five are ones
// the kernel does not look at.
static uint32_t instruction(uint32_t *rng, int thumb, uint32_t at, size_t size) {
    for (unsigned tries = 0; tries < 1000; tries++) {
        uint32_t word = next(rng);
        if (thumb) {
            word &= 0xffffu;
            if (word >= 0xf000u || (word >> 8) == 0xdf) continue;   // calls are written in pairs below; a software interrupt may never end
            if (undefined_word(1, word) || escaping(1, word)) continue;
            if (word >> 12 == 0xd && (word >> 8 & 15) < 14) {       // B<cond>: an 8-bit offset
                int32_t off = (int32_t)(next(rng) % 129u) - 64, lo = -((int32_t)at + 4) / 2, hi = (int32_t)(size - at - 4) / 2 - 2;
                word = (word & 0xff00u) | ((uint32_t)(off < lo ? lo : off > hi ? hi : off) & 0xffu);
            } else if (word >> 11 == 0x1c) {                         // B: an 11-bit offset
                int32_t off = (int32_t)(next(rng) % 513u) - 256, lo = -((int32_t)at + 4) / 2, hi = (int32_t)(size - at - 4) / 2 - 2;
                word = 0xe000u | ((uint32_t)(off < lo ? lo : off > hi ? hi : off) & 0x7ffu);
            }
        } else {
            if (next(rng) % 100 < 85) word = (word & 0x0fffffffu) | 0xe0000000u;
            if ((word >> 28) == 15 || undefined_word(0, word) || escaping(0, word)) continue;
            if ((word >> 25 & 7) == 5) {                            // B, BL: a 24-bit offset
                int32_t off = (int32_t)(next(rng) % 513u) - 256, lo = -((int32_t)at + 8) / 4, hi = (int32_t)(size - at - 8) / 4 - 4;
                word = (word & 0xfe000000u) | ((uint32_t)(off < lo ? lo : off > hi ? hi : off) & 0xffffffu);
            }
        }
        uint8_t bytes[10];
        for (unsigned i = 0; i < sizeof bytes; i++)
            bytes[i] = i < (thumb ? 2u : 4u) ? (uint8_t)(word >> (8 * i)) : (uint8_t)next(rng);
        DpFlowInfo f;
        isa->flow(bytes, at | (thumb ? DP_ARM_THUMB : 0), &f);
        if (f.kind != DP_FLOW_SEQ && next(rng) % 100 < 80) continue;
        return word;
    }
    return thumb ? 0x1c10u : 0xe1a00000u;   // ADDS r0, r0, r1; MOV r0, r0
}

static uint8_t *program(uint32_t *rng, int thumb, size_t size) {
    uint8_t *image = calloc(size, 1);
    if (!image) exit(2);
    size_t at = 0;
    while (at + 4 <= size) {
        if (thumb && at + 4 <= size && next(rng) % 100 < 6) {   // BL: two halves, four kilobytes ahead at most
            image[at] = 0x00; image[at + 1] = 0xf0;
            const uint16_t low = (uint16_t)(0xf800u | next(rng) % 256u);
            image[at + 2] = (uint8_t)low; image[at + 3] = (uint8_t)(low >> 8);
            at += 4;
            continue;
        }
        uint32_t word = instruction(rng, thumb, (uint32_t)at, size);
        if (!thumb) {
            for (unsigned i = 0; i < 4; i++) image[at + i] = (uint8_t)(word >> (8 * i));
            at += 4;
        } else {
            image[at] = (uint8_t)word;
            image[at + 1] = (uint8_t)(word >> 8);
            at += 2;
        }
    }
    if (size > 0xc4) image[0xc3] = 0;   // the cartridge is read as one
    return image;
}

static void put32(uint8_t *image, size_t at, uint32_t word) {
    for (unsigned i = 0; i < 4; i++) image[at + i] = (uint8_t)(word >> (8 * i));
}

// The processor and the devices, not the pointers a machine holds.
static uint8_t *state_a;   // the last image of the machine that compiles

static int same(DpMachine *a, DpMachine *b, int whole, unsigned *where) {
    static uint8_t *sb;
    static size_t cap;
    const size_t bytes = a->state_bytes(a);
    if (bytes > cap) {
        free(state_a);
        free(sb);
        state_a = malloc(bytes);
        sb = malloc(bytes);
        cap = bytes;
    }
    if (!state_a || !sb) exit(2);
    a->save(a, state_a);
    b->save(b, sb);
    const uint8_t *sa = state_a;
    const size_t cuts[][2] = {{0, offsetof(GbaBus, bios)}, {offsetof(GbaBus, rom_size), offsetof(GbaBus, audio.out)}};
    for (unsigned c = 0; c < 2; c++)
        for (size_t i = cuts[c][0]; i < cuts[c][1]; i++)
            if (sa[i] != sb[i]) { *where = (unsigned)i; return 0; }
    if (whole) {
        DpDomain da[8], db[8];
        unsigned na = a->domains(a, da, 8), nb = b->domains(b, db, 8), n = na < nb ? na : nb;
        for (unsigned d = 0; d < n; d++)
            if (memcmp(da[d].data, db[d].data, da[d].len)) { *where = 0x10000u + d; return 0; }
    }
    return 1;
}

// What the machine says when it closes.
static const char *closing(DpMachine *m) {
    static char out[8192];
    out[0] = 0;
    int fds[2];
    if (pipe(fds)) { m->close(m); return out; }
    fflush(stderr);
    const int saved = dup(2);
    dup2(fds[1], 2);
    m->close(m);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    close(fds[1]);
    size_t got = 0;
    ssize_t n;
    while (got < sizeof out - 1 && (n = read(fds[0], out + got, sizeof out - 1 - got)) > 0) got += (size_t)n;
    out[got] = 0;
    close(fds[0]);
    return out;
}

static unsigned long long number(const char *text, const char *field) {
    const char *at = strstr(text, field);
    return at ? strtoull(at + strlen(field), NULL, 10) : 0;
}

static void show(DpMachine *m, unsigned step, unsigned ran, const uint8_t *state) {
    const GbaBus *b = (const GbaBus *)state;
    uint8_t code[8] = {0};
    m->fetch_n(m, b->cpu.r[15], code, sizeof code);
    fprintf(stderr, "  %u: ran %u, pc %08x: %08x %08x; cpsr %08x, now %u, halted %u, hle_lost %u, ie %04x pending %04x ime %u\n",
            step, ran, b->cpu.r[15], (uint32_t)code[0] | (uint32_t)code[1] << 8 | (uint32_t)code[2] << 16 | (uint32_t)code[3] << 24,
            (uint32_t)code[4] | (uint32_t)code[5] << 8 | (uint32_t)code[6] << 16 | (uint32_t)code[7] << 24,
            b->cpu.cpsr, b->now, b->halted, b->hle_lost, b->ie, b->pending, b->ime);
}

int main(int argc, char **argv) {
    const unsigned seeds = argc > 1 ? (unsigned)strtoul(argv[1], NULL, 0) : 10;
    const unsigned steps = argc > 2 ? (unsigned)strtoul(argv[2], NULL, 0) : 3000;
    setenv("DP_GBA_ASK_AFTER", "1", 0);   // the test loops are short
    isa = dp_isa_arm920t();
    trace = getenv("DP_GBA_CHECK_TRACE") != NULL;
    unsigned long long blocks = 0, core = 0, total = 0, rewritten = 0;
    int failed = 0;
    for (unsigned seed = 0; seed < seeds + 3 && !failed; seed++) {
        uint32_t rng = seed * 7919u + 17u;
        // The cartridge is read in ARM; the two RAMs start where the program is put, in either set.
        const int place = seed % 3;
        const int thumb = place ? seed % 2 : (seed % 4) == 3;
        const size_t size = place == 1 ? 0x8000 : 0x10000;
        uint8_t *image = program(&rng, thumb, size);
        if (place == 0 && thumb) {   // ARM at the entry of the cartridge, a call into the program just behind
            put32(image, 0, 0xe28f0005u);
            put32(image, 4, 0xe12fff10u);
        }
        // Repeated entries guarantee that each memory runs actual blocks, even
        // when a random program exits before a second visit.
        if (seed >= seeds) {
            unsigned off = !place && thumb ? 12 : 0;
            if (thumb) {
                const uint16_t ops[] = {0x3001, 0x4141, 0x4182, 0x43c3, 0x438b, 0xa904, 0x460a, 0xe7f7};
                for (unsigned j = 0; j < sizeof ops / sizeof *ops; j++) {
                    image[off++] = (uint8_t)ops[j];
                    image[off++] = ops[j] >> 8;
                }
            } else {
                for (unsigned j = 0; j < 16; j++) put32(image, 4 * j, 0xe2800001u);
                put32(image, 64, 0xeaffffeeu);
            }
        }
        char path[] = "/tmp/deepeel-gba-check-XXXXXX";
        const int fd = mkstemp(path);
        if (fd < 0 || write(fd, image, size) != (ssize_t)size) return 2;
        close(fd);
        DpMachine *pair[2] = {NULL, NULL};
        DpGbaOptions options = {.rom_path = path};
        unsetenv("DP_GBA_NO_NATIVE");
        pair[0] = dp_machine_gba(&options);
        setenv("DP_GBA_NO_NATIVE", "1", 1);
        pair[1] = dp_machine_gba(&options);
        unlink(path);
        if (!pair[0] || !pair[1]) { fprintf(stderr, "gba_native_check: no machine\n"); return 2; }
        for (unsigned k = 0; k < 2; k++) {
            DpMachine *m = pair[k];
            if (place) {
                const uint32_t base = place == 1 ? 0x03000000u : 0x02000000u;
                for (size_t i = 0; i < size; i++) m->poke(m, base + (uint32_t)i, image[i]);
                m->set_pc(m, base | (thumb ? DP_ARM_THUMB : 0));
            }
            // The handler the firmware calls on an interrupt: SUBS pc, lr, #4, in ARM.
            const uint8_t handler[8] = {0x04, 0xf0, 0x5e, 0xe2, 0xf4, 0x7f, 0x00, 0x03};
            for (unsigned i = 0; i < 8; i++) m->poke(m, 0x03007ff4u + i, handler[i]);
            m->set_input(m, 0);
        }
        const size_t bytes = pair[0]->state_bytes(pair[0]);
        uint8_t *first[2] = {malloc(bytes), malloc(bytes)};
        if (!first[0] || !first[1]) return 2;
        for (unsigned k = 0; k < 2; k++) pair[k]->save(pair[k], first[k]);
        // The machine meets the program once: the compiler compiles what it met.
        unsigned step;
        for (step = 0; step < steps; step++) if (!pair[0]->run(pair[0])) break;
        if (pair[0]->settle) pair[0]->settle(pair[0]);
        for (unsigned k = 0; k < 2; k++) pair[k]->load(pair[k], first[k]);
        for (step = 0; step < steps; step++) {
            const int live = pair[0]->run(pair[0]);
            const unsigned ran = pair[0]->ran ? pair[0]->ran : 1;
            unsigned reference = 0;
            while (reference < ran && pair[1]->run(pair[1])) reference += pair[1]->ran ? pair[1]->ran : 1;
            unsigned where = 0;
            if ((!live != !reference) || !same(pair[0], pair[1], step % 64 == 0, &where)) {
                fprintf(stderr, "gba_native_check: seed %u (%s in %s), step %u: the machines differ%s (offset %x)\n"
                                "  compiled: pc %08x, ran %u; core: pc %08x, ran %u\n",
                        seed, thumb ? "Thumb" : "ARM", place == 0 ? "the cartridge" : place == 1 ? "IWRAM" : "EWRAM", step,
                        where >= 0x10000 ? " in memory" : "", where, pair[0]->pc(pair[0]), live ? ran : 0,
                        pair[1]->pc(pair[1]), reference);
                failed = 1;
                break;
            }
            if (trace) show(pair[0], step, ran, state_a);
            if (!live) break;
        }
        total += step;
        const char *said = closing(pair[0]);
        pair[1]->close(pair[1]);
        free(first[0]);
        free(first[1]);
        free(image);
        if (seed >= seeds && steps >= 64 && !getenv("DP_GBA_SINGLE_STEP") && !number(said, "blocks=")) {
            fprintf(stderr, "gba_native_check: loop %u did not run a block\n", seed);
            failed = 1;
        }
        if (number(said, "failed=")) {
            fprintf(stderr, "gba_native_check: compiler failure on seed %u\n", seed);
            failed = 1;
        }
        blocks += number(said, "blocks=");
        core += number(said, "core=");
        rewritten += number(said, "rewritten=");
        if (trace) {
            fputs(said, stderr);
            fprintf(stderr, "gba_native_check: seed %u: %u steps, %llu blocks, %llu in the core\n", seed, step,
                    number(said, "blocks="), number(said, "core="));
        }
    }
    fprintf(stderr, "gba_native_check: %u seeds, %llu steps, %llu blocks, %llu steps in the core, %llu rewritten\n",
            seeds + 3, total, blocks, core, rewritten);
    if (!failed && !getenv("DP_GBA_SINGLE_STEP") && !blocks) fprintf(stderr, "gba_native_check: no block ran\n");
    return failed || (!getenv("DP_GBA_SINGLE_STEP") && !blocks) ? 1 : 0;
}
