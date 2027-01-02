// Initial DOS process machine: MZ/COM loader and the shared m0boy 16-bit CPU.
#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../core/dsy_capture.h"
#include "dsy4/domain_map.h"
#include "../core/coverage.h"
#include "../core/dirty.h"
#include "../core/keep.h"
#include "../core/dpmachine.h"
#include "ws.h"
#include "dos_le.h"
#include "dos_services.h"
#include "dos_memext.h"
#include "dos_console.h"

// Compile the interpreter against a DOS bus, without the WonderSwan devices.
#define ws_address dos_address
#define ws_can_wake dos_can_wake
#define ws_dma_run dos_dma_run
#define ws_in dos_in
#define ws_out dos_out
#define ws_peek dos_peek
#define ws_read dos_read
#define ws_rom_offset dos_rom_offset
#define ws_step dos_step
#define ws_step_with_video dos_step_with_video
#define ws_video_clock dos_video_clock
#define ws_write dos_write
static uint32_t dos_address(uint16_t seg, uint16_t off);
static bool dos_can_wake(const Ws *cpu);
static uint8_t dos_in(Ws *cpu, uint16_t port);
static void dos_out(Ws *cpu, uint16_t port, uint8_t value);
static uint8_t dos_peek(const Ws *cpu, uint32_t addr);
static uint8_t dos_read(const Ws *cpu, uint32_t addr);
static uint32_t dos_rom_offset(const Ws *cpu, uint32_t addr);
static void dos_video_clock(Ws *cpu, unsigned clocks, WsLineSink sink, void *ctx);
static void dos_write(Ws *cpu, uint32_t addr, uint8_t value);
#if WS_ENABLE_COLOR
static void dos_dma_run(Ws *cpu, WsLineSink sink, void *ctx);
#endif
#include "ws_cpu.c"

enum { DOS_RAM = 0x100000, DOS_END = 0xa000, DOS_PSP = 0x1000,
       DOS_FIRST_HANDLE = 5, DOS_FILE_HANDLES = 8, DOS_BLOCKS = 32 };
enum { DOS_FILE_PROGRAM = 1, DOS_FILE_EXTENDER };
#define DOS_CPU_STATE (sizeof(Ws) - offsetof(Ws, reg))

typedef struct {
    uint32_t offset;
    uint8_t file;
} DosHandle;

typedef struct {
    uint16_t segment, paragraphs;
} DosBlock;

typedef struct {
    DosHandle handles[DOS_FILE_HANDLES];
    DosBlock blocks[DOS_BLOCKS];
    uint16_t dta_segment, dta_offset;
    uint8_t stopped, has_extender, video_mode;
    char program[13];
    DosMemext memext;
    uint8_t ram[DOS_RAM];
    uint8_t overwritten[DOS_RAM / 8];
    uint32_t source[DOS_RAM];
} DosState;

typedef struct {
    Ws cpu;
    DosX86 x86;
    DosServices services;
    int hle;
    DosState state;
    const uint8_t *image;
    const char *program_path;
    size_t size;
    uint32_t file_base, load_base, load_size;
    int com;
    const DpObservers *obs;
    void *user;
    uint32_t stop_pc;
    unsigned stop_call;
    int stop_opcode;
    char stop_program[128];
    int alternate_loop;
    size_t extender_size;
    uint32_t pool_size;   // 0, or DOS_MEMEXT_POOL_SIZE: its bytes then their sources follow the extender
    int rep_by_iteration; // one step per REP iteration, as the translated host counts
    uint16_t dsy_flags;   // the masked flags word the capture records
    DpKeep *keep;         // the machine's own snapshots, opened at the first one
    int keep_tried;
    uint8_t extender[];
} Dos;

static size_t dos_instance(size_t extender) { return (sizeof(Dos) + extender + DP_DIRTY_PAGE - 1) / DP_DIRTY_PAGE * DP_DIRTY_PAGE; }
// the saved tail of the instance: the extender file, the EMS/XMS pool and the file offset of each pool byte
static size_t dos_tail(const Dos *d) { return d->extender_size + d->pool_size * (1 + sizeof(uint32_t)); }
static Dos *get_dos(const Ws *cpu) { return cpu->instruction_context; }
static uint32_t dos_address(uint16_t seg, uint16_t off) {
    return (((uint32_t)seg << 4) + off) & (DOS_RAM - 1);
}
static uint8_t dos_peek(const Ws *cpu, uint32_t a) {
    return get_dos(cpu)->state.ram[a & (DOS_RAM - 1)];
}
static uint8_t dos_read(const Ws *cpu, uint32_t a) {
    Dos *d = get_dos(cpu);
    a &= DOS_RAM - 1;
    uint8_t v = dos_peek(cpu, a);
    if (d->obs && d->obs->on_read) d->obs->on_read(d->user, a, v);
    return v;
}
static void dos_write(Ws *cpu, uint32_t a, uint8_t v) {
    Dos *d = get_dos(cpu);
    a &= DOS_RAM - 1;
    if (d->state.ram[a] != v) {
        d->state.overwritten[a / 8] |= 1u << (a % 8);
        d->state.source[a] = 0;
    }
    if (d->obs && d->obs->on_write) d->obs->on_write(d->user, a, v);
    d->state.ram[a] = v;
}
static uint32_t dos_rom_offset(const Ws *cpu, uint32_t a) {
    const Dos *d = get_dos(cpu);
    if (a - d->load_base >= d->load_size ||
        (d->state.overwritten[a / 8] & (1u << (a % 8)))) return UINT32_MAX;
    return d->file_base + a - d->load_base;
}
static uint8_t dos_in(Ws *cpu, uint16_t port) {
    Dos *d = get_dos(cpu);
    if (d->obs && d->obs->on_io) d->obs->on_io(d->user, port, 0xff, 0);
    return 0xff;
}
static void dos_out(Ws *cpu, uint16_t port, uint8_t value) {
    Dos *d = get_dos(cpu);
    if (d->obs && d->obs->on_io) d->obs->on_io(d->user, port, value, 1);
}
static void dos_video_clock(Ws *cpu, unsigned clocks, WsLineSink sink, void *ctx) {
    (void)cpu; (void)clocks; (void)sink; (void)ctx;
}
#if WS_ENABLE_COLOR
static void dos_dma_run(Ws *cpu, WsLineSink sink, void *ctx) {
    (void)cpu; (void)sink; (void)ctx;
}
#endif

static uint16_t le16(const uint8_t *p) { return p[0] | ((uint16_t)p[1] << 8); }
static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

static int load_process(Dos *d) {
    const uint8_t *f = d->image;
    Ws *cpu = &d->cpu;
    uint8_t *ram = d->state.ram, *psp = ram + (DOS_PSP << 4);
    unsigned seg = DOS_PSP + 0x10;
    unsigned end = DOS_END;
    cpu->instruction_context = d;
    cpu->ds = cpu->es = DOS_PSP;
    cpu->flags = 0x202;
    cpu->bizhawk_timing = true; // Execute a REP instruction as a single step.
    d->load_base = seg << 4;
    if (d->com) {
        if (!d->size || d->size > 0xff00) return 0;
        d->load_size = (uint32_t)d->size;
        cpu->cs = cpu->ss = DOS_PSP;
        cpu->ip = 0x100;
        cpu->reg[4] = 0xfffe;
    } else {
        if (d->size < 28 || memcmp(f, "MZ", 2)) return 0;
        unsigned pages = le16(f + 4), tail = le16(f + 2);
        unsigned reloc = le16(f + 6), table = le16(f + 24);
        unsigned header = 16u * le16(f + 8);
        if (!pages || tail > 511 || header < 28) return 0;
        unsigned mz_size = (pages - 1) * 512u + (tail ? tail : 512);
        if (mz_size > d->size || mz_size <= header ||
            table > header || reloc > (header - table) / 4) return 0;
        d->file_base = header;
        d->load_size = mz_size - header;
        unsigned first_free = seg + (d->load_size + 15) / 16;
        unsigned min = first_free + le16(f + 10);
        unsigned max = first_free + le16(f + 12);
        if (min > end || max < min) return 0;
        if (max < end) end = max;
        uint32_t cs = le16(f + 22);
        cpu->ip = le16(f + 20);
        if ((cs << 4) + cpu->ip >= d->load_size) return 0;
        cpu->cs = seg + cs;
        cpu->ss = seg + le16(f + 14);
        cpu->reg[4] = le16(f + 16);
        memcpy(ram + d->load_base, f + header, d->load_size);
        for (unsigned i = 0; i < reloc; ++i) {
            const uint8_t *entry = f + table + 4 * i;
            unsigned offset = (le16(entry + 2) << 4) + le16(entry);
            if (offset + 1 >= d->load_size) return 0;
            uint8_t *word = ram + d->load_base + offset;
            put16(word, le16(word) + seg);
        }
    }
    if (d->com) memcpy(ram + d->load_base, f, d->load_size);
    dos_services_timer_vectors(ram);
    dos_memext_start(&d->state.memext, ram, d->pool_size);
    d->state.blocks[0] = (DosBlock){ DOS_PSP, end - DOS_PSP };
    d->state.dta_segment = DOS_PSP;
    d->state.dta_offset = 0x80;
    d->state.video_mode = 3;
    psp[0] = 0xcd;
    psp[1] = 0x20;
    put16(psp + 2, end);
    // Empty environment with one executable path in the DOS 3+ trailer.
    put16(psp + 0x2c, DOS_PSP - 0x20);
    psp[0x81] = 0x0d; // empty command tail: length 0 at 80h, then the CR
    uint8_t *env = ram + ((DOS_PSP - 0x20) << 4);
    put16(env + 2, 1);
    memcpy(env + 4, "C:\\", 3);
    strcpy((char *)env + 7, d->state.program);
    return 1;
}

static int dos_read_path(Dos *d, char *path, size_t cap) {
    Ws *cpu = &d->cpu;
    for (size_t i = 0; i < cap; ++i) {
        path[i] = dos_read(cpu, dos_address(cpu->ds, cpu->reg[2] + i));
        if (!path[i]) return 1;
    }
    path[0] = 0;
    return 0;
}

static int dos_root_file(const Dos *d, const char *path) {
    if (!strncasecmp(path, "C:", 2)) path += 2;
    if (*path == '\\') ++path;
    if (!strncasecmp(path, ".\\", 2)) path += 2;
    if (!strcasecmp(path, d->state.program)) return DOS_FILE_PROGRAM;
    if (d->state.has_extender && !strcasecmp(path, "DOS4GW.EXE")) return DOS_FILE_EXTENDER;
    return 0;
}

static int dos_error(Ws *cpu, uint16_t code) {
    cpu->flags |= CF;
    cpu->reg[0] = code;
    return 1;
}

static int dos_open_file(Dos *d) {
    Ws *cpu = &d->cpu;
    char path[128];
    int file = dos_read_path(d, path, sizeof path) ? dos_root_file(d, path) : 0;
    if (!file) return dos_error(cpu, 2);
    if ((cpu->reg[0] & 7) != 0) return dos_error(cpu, 5);
    for (unsigned i = 0; i < DOS_FILE_HANDLES; ++i) {
        DosHandle *h = &d->state.handles[i];
        if (h->file) continue;
        *h = (DosHandle){ .file = file };
        cpu->reg[0] = i + DOS_FIRST_HANDLE;
        cpu->flags &= ~CF;
        return 1;
    }
    return dos_error(cpu, 4);
}

static int dos_handle_call(Dos *d) {
    Ws *cpu = &d->cpu;
    unsigned slot = (unsigned)cpu->reg[3] - DOS_FIRST_HANDLE;
    if (slot >= DOS_FILE_HANDLES || !d->state.handles[slot].file)
        return dos_error(cpu, 6);
    DosHandle *h = &d->state.handles[slot];
    int program = h->file == DOS_FILE_PROGRAM;
    size_t size = program ? d->size : d->extender_size;
    switch (cpu->reg[0] >> 8) {
        case 0x3e:
            *h = (DosHandle){0};
            break;
        case 0x3f: {
            unsigned count = cpu->reg[1];
            if (h->offset >= size) count = 0;
            else if (count > size - h->offset) count = (unsigned)(size - h->offset);
            const uint8_t *bytes = program ? d->image : d->extender;
            for (unsigned i = 0; i < count; ++i) {
                uint32_t address = dos_address(cpu->ds, cpu->reg[2] + i);
                uint32_t offset = h->offset + i;
                dos_write(cpu, address, bytes[offset]);
                if (program) {
                    if (d->obs && d->obs->on_rom) d->obs->on_rom(d->user, offset, DP_ROM_READ);
                    d->state.source[address] = offset + 1;
                }
            }
            h->offset += count;
            cpu->reg[0] = count;
            break;
        }
        case 0x44:
            if ((uint8_t)cpu->reg[0] != 0) return 0;
            cpu->reg[0] = cpu->reg[2] = 2; // Disk file on C:.
            break;
        case 0x42: {
            unsigned origin = (uint8_t)cpu->reg[0];
            if (origin > 2) return dos_error(cpu, 1);
            uint32_t raw = (uint32_t)cpu->reg[1] << 16 | cpu->reg[2];
            int64_t base = origin == 0 ? 0 : origin == 1 ? h->offset : (int64_t)size;
            int64_t target = base + (int32_t)raw;
            if (target < 0 || target > UINT32_MAX) return dos_error(cpu, 1);
            h->offset = (uint32_t)target;
            cpu->reg[0] = h->offset;
            cpu->reg[2] = h->offset >> 16;
            break;
        }
        default: return 0;
    }
    cpu->flags &= ~CF;
    return 1;
}

static unsigned dos_block_capacity(const DosState *state, unsigned segment) {
    unsigned end = DOS_END;
    for (unsigned i = 0; i < DOS_BLOCKS; ++i) {
        unsigned next = state->blocks[i].segment;
        if (next > segment && next <= end) end = next - 1; // Reserve the next MCB.
    }
    return end - segment;
}

static int dos_memory_call(Dos *d) {
    Ws *cpu = &d->cpu;
    unsigned request = cpu->reg[3];
    switch (cpu->reg[0] >> 8) {
        case 0x48: {
            unsigned largest = 0, selected = DOS_END;
            DosBlock *free_slot = NULL;
            for (unsigned i = 0; i < DOS_BLOCKS; ++i) {
                DosBlock *block = &d->state.blocks[i];
                if (!block->segment) {
                    if (!free_slot) free_slot = block;
                    continue;
                }
                unsigned start = block->segment + block->paragraphs + 1;
                if (start >= DOS_END) continue;
                unsigned cap = dos_block_capacity(&d->state, start - 1);
                if (!cap) continue;
                --cap;
                if (cap > largest) largest = cap;
                if (cap >= request && start < selected) selected = start;
            }
            if (!free_slot || selected == DOS_END) {
                cpu->reg[3] = free_slot ? largest : 0;
                return dos_error(cpu, 8);
            }
            *free_slot = (DosBlock){ selected, request };
            cpu->reg[0] = selected;
            break;
        }
        case 0x49:
        case 0x4a: {
            DosBlock *block = NULL;
            for (unsigned i = 0; i < DOS_BLOCKS; ++i)
                if (d->state.blocks[i].segment && d->state.blocks[i].segment == cpu->es)
                    block = &d->state.blocks[i];
            if (!block) return dos_error(cpu, 9);
            if ((cpu->reg[0] >> 8) == 0x49) {
                if (cpu->es == DOS_PSP) return dos_error(cpu, 9);
                *block = (DosBlock){0};
            } else {
                unsigned cap = dos_block_capacity(&d->state, block->segment);
                if (request > cap) {
                    cpu->reg[3] = cap;
                    return dos_error(cpu, 8);
                }
                block->paragraphs = request;
            }
            break;
        }
        default: return 0;
    }
    cpu->flags &= ~CF;
    return 1;
}

static int dos_fcb_character(uint8_t c) {
    return c > ' ' && !strchr("\"/\\[]:;|=,+<>.", c);
}

static uint8_t dos_parse_fcb(Dos *d, uint8_t options) {
    Ws *cpu = &d->cpu;
    uint16_t *si = &cpu->reg[6], di = cpu->reg[7];
    uint8_t c = dos_read(cpu, dos_address(cpu->ds, *si));
    if ((options & 1) && c && strchr(":.;,=+", c))
        c = dos_read(cpu, dos_address(cpu->ds, ++*si));
    for (unsigned i = 0; i <= UINT16_MAX && (c == ' ' || c == '\t'); ++i)
        c = dos_read(cpu, dos_address(cpu->ds, ++*si));
    int drive = 0;
    uint8_t status = 0;
    if (dos_fcb_character(c) && dos_peek(cpu, dos_address(cpu->ds, *si + 1)) == ':') {
        drive = toupper(c) - 'A' + 1;
        if (drive != 3) status = 0xff;
        *si += 2;
        c = dos_read(cpu, dos_address(cpu->ds, *si));
    }
    if (drive || !(options & 2)) dos_write(cpu, dos_address(cpu->es, di), drive);
    for (unsigned field = 0; field < 2; ++field) {
        unsigned width = field ? 3 : 8, cursor = 0;
        uint8_t name[8];
        memset(name, ' ', sizeof name);
        for (unsigned i = 0; i <= UINT16_MAX && dos_fcb_character(c); ++i) {
            if (c == '?') status |= 1;
            if (c == '*') {
                status |= 1;
                while (cursor < width) name[cursor++] = '?';
            } else if (cursor < width) name[cursor++] = toupper(c);
            c = dos_read(cpu, dos_address(cpu->ds, ++*si));
        }
        if (cursor || !(options & (4u << field))) {
            for (unsigned i = 0; i < width; ++i)
                dos_write(cpu, dos_address(cpu->es, di + 1 + field * 8 + i), name[i]);
        }
        if (!field && c == '.') c = dos_read(cpu, dos_address(cpu->ds, ++*si));
    }
    for (unsigned i = 12; i < 16; ++i) dos_write(cpu, dos_address(cpu->es, di + i), 0);
    return status;
}

// A block copy of the EMS/XMS module, between the RAM and the pool: each byte keeps where it came from.
static void dos_memext_move(void *context, uint32_t destination, uint32_t source, uint32_t size) {
    Dos *d = context;
    uint8_t *pool = d->extender + d->extender_size, *pool_sources = pool + d->pool_size;
    const int backwards = destination > source;
    for (uint32_t n = 0; n < size; n++) {
        const uint32_t i = backwards ? size - 1 - n : n, from = source + i, to = destination + i;
        uint8_t value;
        uint32_t origin;
        if (from < DOS_RAM) { value = dos_read(&d->cpu, from); origin = d->state.source[from]; }
        else {
            value = pool[from - DOS_MEMEXT_POOL];
            memcpy(&origin, pool_sources + 4 * (size_t)(from - DOS_MEMEXT_POOL), 4);
        }
        if (to < DOS_RAM) { dos_write(&d->cpu, to, value); d->state.source[to] = origin; }
        else {
            pool[to - DOS_MEMEXT_POOL] = value;
            memcpy(pool_sources + 4 * (size_t)(to - DOS_MEMEXT_POOL), &origin, 4);
        }
    }
}

static int dos_extended_memory(Dos *d, uint8_t vector) {
    Ws *cpu = &d->cpu;
    DosMemextRegs r = { cpu->reg[0], cpu->reg[3], cpu->reg[1], cpu->reg[2], cpu->reg[6], cpu->ds, cpu->es, cpu->cs };
    const DosMemextHost host = { d->state.ram, dos_memext_move, d };
    if (!dos_memext_interrupt(&d->state.memext, &host, vector, &r)) return 0;
    cpu->reg[0] = r.ax; cpu->reg[3] = r.bx; cpu->reg[2] = r.dx; cpu->es = r.es;
    return 1;
}

static uint8_t dos_console_read(void *context, uint32_t a) { return dos_read(context, a); }
static void dos_console_write(void *context, uint32_t a, uint8_t v) { dos_write(context, a, v); }

// INT 10h as the m0boy runtime serves it: set mode 3 or 13h (which clears the VGA window), get mode.
static int dos_video_service(Dos *d) {
    Ws *cpu = &d->cpu;
    const uint16_t ax = cpu->reg[0];
    if ((ax & 0xff7f) == 3) {
        d->state.video_mode = 3;
        const DosConsole screen = { dos_console_read, dos_console_write, cpu };
        if (!(ax & 0x80)) dos_console_clear(&screen);
    }
    else if ((ax & 0xff7f) == 0x13) {
        d->state.video_mode = 0x13;
        if (!(ax & 0x80))
            for (uint32_t i = 0; i < 64000; i++) dos_write(cpu, 0xa0000 + i, 0);
    } else if ((ax >> 8) == 0x0f) {
        cpu->reg[0] = (uint16_t)((d->state.video_mode == 0x13 ? 40 : 80) << 8 | d->state.video_mode);
        cpu->reg[3] &= 0x00ff;
    } else return 0;
    return 1;
}

static int dos_service(Dos *d, uint8_t vector) {
    Ws *cpu = &d->cpu;
    uint16_t *ax = &cpu->reg[0], *bx = &cpu->reg[3];
    if (vector == 0x20 || (vector == 0x21 && (*ax >> 8) == 0x4c)) {
        d->state.stopped = 1;
        return 1;
    }
    if (dos_extended_memory(d, vector)) return 1;
    if (vector == 0x10) return dos_video_service(d);
    if (vector != 0x21) return 0;
    const DosConsole screen = { dos_console_read, dos_console_write, cpu };
    uint32_t result = *ax;
    if (dos_console_call(&screen, d->state.video_mode == 3, *ax >> 8, *bx, cpu->reg[1],
                         dos_address(cpu->ds, cpu->reg[2]), (uint8_t)cpu->reg[2], &result)) {
        if (*ax >> 8 == 0x40) cpu->flags &= ~CF;
        *ax = (uint16_t)result;
        return 1;
    }
    switch (*ax >> 8) {
        case 0x19: *ax &= 0xff00; *ax |= 2; return 1; // current drive C:
        case 0x1a:
            d->state.dta_segment = cpu->ds;
            d->state.dta_offset = cpu->reg[2];
            return 1;
        case 0x29: {
            uint8_t result = dos_parse_fcb(d, (uint8_t)*ax);
            *ax = (*ax & 0xff00) | result;
            return 1;
        }
        case 0x2f:
            cpu->es = d->state.dta_segment;
            *bx = d->state.dta_offset;
            return 1;
        case 0x30: *ax = 5; *bx = 0xff00; cpu->reg[1] = 0; return 1;
        case 0x35: {
            unsigned off = (uint8_t)*ax * 4;
            *bx = dos_read(cpu, off) | ((uint16_t)dos_read(cpu, off + 1) << 8);
            cpu->es = dos_read(cpu, off + 2) | ((uint16_t)dos_read(cpu, off + 3) << 8);
            return 1;
        }
        case 0x25: {
            unsigned off = (uint8_t)*ax * 4;
            dos_write(cpu, off, cpu->reg[2]);
            dos_write(cpu, off + 1, cpu->reg[2] >> 8);
            dos_write(cpu, off + 2, cpu->ds);
            dos_write(cpu, off + 3, cpu->ds >> 8);
            return 1;
        }
        case 0x43: {
            if ((uint8_t)*ax != 0) return 0;
            char path[128];
            if (dos_read_path(d, path, sizeof path) && dos_root_file(d, path)) {
                cpu->flags &= ~CF;
                cpu->reg[1] = 0x20;
            } else {
                cpu->flags |= CF;
                *ax = 2;
            }
            return 1;
        }
        case 0x47: {
            unsigned drive = (uint8_t)cpu->reg[2];
            if (drive && drive != 3) {
                cpu->flags |= CF;
                *ax = 15;
            } else {
                dos_write(cpu, dos_address(cpu->ds, cpu->reg[6]), 0);
                cpu->flags &= ~CF;
                *ax = 0x0100;
            }
            return 1;
        }
        case 0x3d: return dos_open_file(d);
        case 0x3e: case 0x3f: case 0x42: case 0x44: return dos_handle_call(d);
        case 0x4b:
            dos_read_path(d, d->stop_program, sizeof d->stop_program);
            return 0;
        case 0x48: case 0x49: case 0x4a: return dos_memory_call(d);
        default: return 0;
    }
}

static uint32_t dos_pc(DpMachine *m) {
    const Dos *d = m->impl;
    return d->hle ? d->x86.eip : dos_address(d->cpu.cs, d->cpu.ip);
}
static void dos_set_pc(DpMachine *m, uint32_t pc) {
    Dos *d = m->impl;
    if (d->hle) { d->x86.eip = pc; return; }
    Ws *cpu = &d->cpu;
    pc &= DOS_RAM - 1;
    uint32_t offset = (pc - ((uint32_t)cpu->cs << 4)) & (DOS_RAM - 1);
    if (offset > UINT16_MAX) cpu->cs = (pc & 0xf0000) >> 4;
    cpu->ip = pc - ((uint32_t)cpu->cs << 4);
}
static uint8_t dos_fetch(DpMachine *m, uint32_t a) { return dos_peek(&((Dos *)m->impl)->cpu, a); }
static void dos_fetch_n(DpMachine *m, uint32_t a, uint8_t *out, unsigned n) {
    const Dos *d = m->impl;
    const Ws *cpu = &d->cpu;
    for (unsigned i = 0; i < n; ++i)
        out[i] = dos_fetch(m, !d->hle && a == dos_pc(m) ? dos_address(cpu->cs, cpu->ip + i) : a + i);
}
static int64_t dos_index(DpMachine *m, uint32_t a) {
    const Dos *d = m->impl;
    uint32_t off = d->hle ? (a < DOS_RAM ? d->state.source[a] - 1 : UINT32_MAX)
                          : dos_rom_offset(&d->cpu, a);
    return off == UINT32_MAX ? -1 : (int64_t)off;
}
static int64_t dos_ram_index(DpMachine *m, uint32_t a) { (void)m; return a < DOS_RAM ? (int64_t)a : -1; }
static uint32_t dos_ram_addr(DpMachine *m, uint32_t i) { (void)m; return i; }
static const uint8_t *dos_ram(DpMachine *m) { return ((Dos *)m->impl)->state.ram; }
static uint32_t dos_ram_source(DpMachine *m, uint32_t i) { return ((Dos *)m->impl)->state.source[i]; }
static void dos_ram_source_set(DpMachine *m, uint32_t i, uint32_t source) {
    ((Dos *)m->impl)->state.source[i] = source;
}

static uint64_t dos_hash(const void *data, size_t size, uint64_t h) {
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; ++i) h = (h ^ bytes[i]) * UINT64_C(1099511628211);
    return h;
}

static uint64_t dos_context(DpMachine *m) {
    Dos *d = m->impl;
    uint64_t h = dos_hash(d->cpu.reg, DOS_CPU_STATE, UINT64_C(14695981039346656037));
    if (d->hle) {
        DosX86 state = d->x86;
        state.ticks &= DOS_FRAME_STEPS - 1;
        h = dos_hash(&state, sizeof state, h);
        h = dos_hash(&d->services, sizeof d->services, h);
    }
    return dos_hash(&d->state, offsetof(DosState, ram), h);
}
static uint64_t dos_state_hash(DpMachine *m) {
    Dos *d = m->impl;
    const uint64_t h = dos_hash(d->state.ram, sizeof d->state - offsetof(DosState, ram), dos_context(m));
    return d->pool_size ? dos_hash(d->extender + d->extender_size, d->pool_size, h) : h;
}

static uint32_t dos_state_bytes(DpMachine *m) {
    const Dos *d = m->impl;
    return sizeof(DosState) + (d->hle ? sizeof d->x86 + sizeof d->services : DOS_CPU_STATE + dos_tail(d));
}
static void dos_save(DpMachine *m, uint8_t *buffer) {
    Dos *d = m->impl;
    memcpy(buffer, &d->state, sizeof d->state);
    if (d->hle) {
        memcpy(buffer + sizeof d->state, &d->x86, sizeof d->x86);
        memcpy(buffer + sizeof d->state + sizeof d->x86, &d->services, sizeof d->services);
        return;
    }
    memcpy(buffer + sizeof d->state, (uint8_t *)&d->cpu + offsetof(Ws, reg), DOS_CPU_STATE);
    memcpy(buffer + sizeof d->state + DOS_CPU_STATE, d->extender, dos_tail(d));
}
static void dos_load(DpMachine *m, const uint8_t *buffer) {
    Dos *d = m->impl;
    memcpy(&d->state, buffer, sizeof d->state);
    if (d->hle) {
        memcpy(&d->x86, buffer + sizeof d->state, sizeof d->x86);
        memcpy(&d->services, buffer + sizeof d->state + sizeof d->x86, sizeof d->services);
        return;
    }
    memcpy((uint8_t *)&d->cpu + offsetof(Ws, reg), buffer + sizeof d->state, DOS_CPU_STATE);
    memcpy(d->extender, buffer + sizeof d->state + DOS_CPU_STATE, dos_tail(d));
    d->alternate_loop = 0;
}
// DpMachine.keep, rewind, load_over, written_over: the saved state is parts of this instance.
static DpKeep *dos_keeper(DpMachine *m) {
    Dos *d = m->impl;
    if (!d->keep_tried) {
        d->keep_tried = 1;
        const size_t x = offsetof(Dos, x86), sv = offsetof(Dos, services), st = offsetof(Dos, state);
        const DpKeepPart hle[] = { { st, sizeof d->state }, { x, sizeof d->x86 }, { sv, sizeof d->services } };
        const DpKeepPart ws[] = { { st, sizeof d->state }, { offsetof(Dos, cpu) + offsetof(Ws, reg), DOS_CPU_STATE },
                                  { offsetof(Dos, extender), dos_tail(d) } };
        if (!getenv("DEEPEEL_DOS_FULL_COPIES")) d->keep = dp_keep_open(d, dos_instance(dos_tail(d)), d->hle ? hle : ws, 3);
    }
    return d->keep;
}
static const uint8_t *dos_keep(DpMachine *m, unsigned slot) {
    DpKeep *k = dos_keeper(m);
    return k ? dp_keep_save(k, slot) : NULL;
}
static void dos_rewind(DpMachine *m, unsigned slot) {
    Dos *d = m->impl;
    dp_keep_rewind(d->keep, slot);
    if (!d->hle) d->alternate_loop = 0;
}
static int dos_load_over(DpMachine *m, const uint8_t *base, const uint16_t *pages, uint32_t count, const uint8_t *data) {
    Dos *d = m->impl;
    if (!base) { if (d->keep) dp_keep_load_over(d->keep, NULL, NULL, 0, NULL); return 1; }
    DpKeep *k = dos_keeper(m);
    if (!k || !dp_keep_load_over(k, base, pages, count, data)) return 0;
    if (!d->hle) d->alternate_loop = 0;
    return 1;
}
static const uint8_t *dos_written_over(DpMachine *m, uint64_t *pages) {
    Dos *d = m->impl;
    return d->keep ? dp_keep_written_over(d->keep, pages) : NULL;
}
static void dos_observe(DpMachine *m, const DpObservers *obs, void *user) {
    Dos *d = m->impl;
    d->obs = obs;
    d->user = user;
}

static uint8_t dos_hle_read(void *context, uint32_t linear) {
    const Dos *d = context;
    return linear < DOS_RAM ? d->state.ram[linear] : 0;
}

static uint8_t dos_hle_data_read(void *context, uint32_t linear) {
    const Dos *d = context;
    uint8_t value = dos_hle_read(context, linear);
    if (linear < DOS_RAM && d->obs && d->obs->on_read) d->obs->on_read(d->user, linear, value);
    return value;
}

static void dos_hle_write(void *context, uint32_t linear, uint8_t value) {
    Dos *d = context;
    if (linear >= DOS_RAM) return;
    if (d->state.ram[linear] != value) d->state.source[linear] = 0;
    d->state.ram[linear] = value;
    if (d->obs && d->obs->on_write) d->obs->on_write(d->user, linear, value);
}

static void dos_hle_discard(void *context, uint32_t linear, uint8_t value) {
    (void)context; (void)linear; (void)value;
}

static int dos_hle_run(DpMachine *m) {
    Dos *d = m->impl;
    if (d->x86.halted || d->x86.eip >= DOS_RAM) return 0;
    uint32_t pc = d->x86.eip;
    uint8_t op = dos_hle_read(d, pc);
    d->stop_pc = pc;
    d->stop_opcode = -1;
    const DosX86Bus bus = {
        .read = dos_hle_data_read, .fetch = dos_hle_read, .write = dos_hle_write, .interrupt = dos_services_interrupt,
        .port = dos_services_port, .clock = dos_services_clock, .program_path = d->program_path, .context = d, .device = &d->services
    };
    if (dos_x86_execute(&d->x86, &bus, NULL) == DOS_X86_OK) {
        // Keep ordinary REP runs together under the explorer's visit budget.
        // Long or faulting instructions resume at the next iteration.
        // IRQ0 is taken where the native host takes it: after the instruction that reaches its time.
        dos_services_timer(&bus, &d->x86);
        for (unsigned i = 1; !d->rep_by_iteration && i < 65536 && d->x86.repeated; ++i) {
            if (dos_x86_execute(&d->x86, &bus, NULL) != DOS_X86_OK) break;
            dos_services_timer(&bus, &d->x86);
        }
        if (d->obs && d->obs->on_step) d->obs->on_step(d->user, pc, op, 0);
        return 1;
    }
    d->stop_opcode = op;
    return 0;
}

static int dos_run(DpMachine *m) {
    Dos *d = m->impl;
    Ws *cpu = &d->cpu;
    if (d->state.stopped || cpu->halted) return 0;
    uint32_t pc = dos_pc(m);
    uint8_t op = dos_peek(cpu, pc);
    d->stop_pc = pc;
    d->stop_call = 0;
    d->stop_opcode = -1;
    d->stop_program[0] = 0;
    if (d->obs && d->obs->on_step) d->obs->on_step(d->user, pc, op, 0);
    if (op == 0xcd) {
        uint8_t vector = dos_peek(cpu, dos_address(cpu->cs, cpu->ip + 1));
        if (!dos_service(d, vector)) {
            d->stop_call = ((unsigned)vector << 8 | (cpu->reg[0] >> 8)) + 1;
            return 0;
        }
        cpu->ip += 2;
        return 1;
    }
    uint16_t fall = cpu->ip + 2;
    uint16_t target = fall + (int8_t)dos_peek(cpu, dos_address(cpu->cs, cpu->ip + 1));
    WsStep result = dos_step(cpu);
    if (d->alternate_loop) {
        cpu->ip = cpu->ip == fall ? target : fall;
        d->alternate_loop = 0;
    }
    if (result == WS_STEP_UNSUPPORTED) d->stop_opcode = op;
    return result != WS_STEP_UNSUPPORTED;
}

// Timer IRQ fork: where the program replaced INT 08h or INT 1Ch and lets interrupts in, one state with
// IRQ0 taken.  The natural path gets no tick, so its run is unchanged.
int dp_dos_irq_alt(void *user, DpMachine *m, unsigned delay, uint8_t *save) {
    (void)user;
    Dos *d = m->impl;
    if (delay != 1 || d->hle || d->state.stopped || !(d->cpu.flags & 0x200) ||
        !dos_services_timer_hooked(d->state.ram)) return 0;
    m->save(m, save);
    DosState *state = (DosState *)save;
    Ws cpu = d->cpu;
    const uint16_t frame[3] = { cpu.flags, cpu.cs, cpu.ip };
    for (unsigned i = 0; i < 3; ++i) {
        cpu.reg[4] -= 2;
        for (unsigned k = 0; k < 2; ++k) {
            const uint32_t at = dos_address(cpu.ss, (uint16_t)(cpu.reg[4] + k));
            state->ram[at] = (uint8_t)(frame[i] >> 8 * k);
            state->overwritten[at / 8] |= 1u << (at % 8);
        }
    }
    cpu.flags &= (uint16_t)~0x300;   // IF and TF
    cpu.ip = le16(state->ram + 8 * 4);
    cpu.cs = le16(state->ram + 8 * 4 + 2);
    memcpy(save + sizeof d->state, (uint8_t *)&cpu + offsetof(Ws, reg), DOS_CPU_STATE);
    return 1;
}

static int dos_length(uint8_t op) { return dp_isa_v30mz()->length(op); }

static int dos_flow(const uint8_t *bytes, uint32_t pc, DpFlowInfo *flow) {
    int len = dp_isa_v30mz()->flow(bytes, pc, flow);
    // LOOP mutates CX on both sides. Let the generic kernel run the alternate
    // instruction on a restored state instead of only adjusting the PC.
    if (bytes[0] >= 0xe0 && bytes[0] <= 0xe3) flow->target = -1;
    // DOS software interrupts are synchronous services in this profile.
    if (bytes[0] == 0xcd) {
        flow->kind = DP_FLOW_SEQ;
        flow->call = flow->rst = 0;
    }
    return len;
}
static int dos_alternate(DpMachine *m, int cond) {
    Dos *d = m->impl;
    (void)cond;
    unsigned op = dos_fetch(m, dos_pc(m));
    return (d->alternate_loop = op >= 0xe0 && op <= 0xe3);
}
// A2: the picture is the VGA mode-13h plane (320x200 at A0000) through the BIOS default palette (the DAC ports are
// not modelled, so a program palette is a stated limit); 0 when the plane is untouched (text mode / no graphics)
static uint32_t dos_default_color(unsigned i) {
    static const uint8_t ega[16][3] = {{0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
                                       {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}};
    if (i < 16) return (uint32_t)ega[i][0] << 16 | (uint32_t)ega[i][1] << 8 | ega[i][2];
    if (i < 32) { uint32_t g = (i - 16) * 17; return g << 16 | g << 8 | g; }
    unsigned c = i - 32, r = c / 36 % 6, g = c / 6 % 6, b = c % 6;
    return (r * 51u) << 16 | (g * 51u) << 8 | b * 51u;
}
static int dos_render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h) {
    const Dos *d = m->impl;
    if (cap < 320u * 200u) return 0;
    const uint8_t *vram = d->state.ram + 0xA0000;
    int any = 0;
    for (unsigned i = 0; i < 320u * 200u && !any; i++) any = vram[i] != 0;
    if (!any) return 0;
    for (unsigned i = 0; i < 320u * 200u; i++) argb[i] = 0xFF000000u | dos_default_color(vram[i]);
    *w = 320; *h = 200;
    return 1;
}

// the VGA window and its DAC, the FM chip of the sound cards and the speaker
static uint8_t dos_data_dest(DpMachine *m, uint32_t a) {
    (void)m;
    return a >= 0xA0000u && a < 0xC0000u ? DP_DEST_VRAM : DP_DEST_NONE;
}
static uint8_t dos_port_dest(DpMachine *m, uint32_t port) {
    (void)m;
    if (port == 0x3C9u) return DP_DEST_CRAM;
    if ((port >= 0x388u && port <= 0x38Bu) || port == 0x42u) return DP_DEST_MUSIC;
    return DP_DEST_NONE;
}
static void dos_close(DpMachine *m) { dp_keep_close(((Dos *)m->impl)->keep); dp_dm_free(m->dmap); free(m->impl); free(m); }
static DpMachine *dos_clone(DpMachine *m, unsigned worker) {
    Dos *d = m->impl;
    (void)worker;
    if (d->hle) return dp_machine_dos_hle(d->image, d->size, d->program_path);
    return dp_machine_dos(d->image, d->size, d->com, d->state.program, d->extender, d->extender_size);
}

static int dos_dm_pre(void *c) { Dos *d = c; d->dsy_flags = d->cpu.flags & 0x0fd7; return 1; }
// Capture declaration: the CPU registers, packed little-endian by the map.
static struct DpDomainMap *dos_declare(Dos *d) {
    DpDomainMap *map = dp_dm_new();
    if (!map) return NULL;
    DpDm *z = dp_dm_domain(map, "cpu");
    if (d->hle) {   // the flat 32-bit program: its registers, then the same RAM domain
        const DosX86 *x = &d->x86;
        dp_dm_array(z, "reg", x->reg, sizeof x->reg[0], 8);
        dp_dm_field(z, "eip", &x->eip, sizeof x->eip, 4); dp_dm_field(z, "eflags", &x->eflags, sizeof x->eflags, 4);
        static const char *const sel[6] = { "es", "cs", "ss", "ds", "fs", "gs" };
        for (unsigned i = 0; i < 6; i++) dp_dm_field(z, sel[i], &x->seg[i].selector, 2, 2);
        dp_dm_bytes(dp_dm_domain(map, "ram"), "ram", d->state.ram, DOS_RAM);
        return map;
    }
    const Ws *c = &d->cpu;
    dp_dm_pre(z, dos_dm_pre, d);
    dp_dm_strided(z, "reg", c->reg, sizeof c->reg[0], 2, 8, sizeof c->reg[0]);
    dp_dm_field(z, "ip", &c->ip, sizeof c->ip, 2); dp_dm_field(z, "cs", &c->cs, sizeof c->cs, 2); dp_dm_field(z, "ds", &c->ds, sizeof c->ds, 2);
    dp_dm_field(z, "es", &c->es, sizeof c->es, 2); dp_dm_field(z, "ss", &c->ss, sizeof c->ss, 2); dp_dm_field(z, "flags", &d->dsy_flags, sizeof d->dsy_flags, 2);
    dp_dm_bytes(dp_dm_domain(map, "ram"), "ram", d->state.ram, DOS_RAM);
    return map;
}

typedef struct { const uint8_t *bytes; uint32_t pc; } DosHleLookahead;

static uint8_t dos_hle_lookahead(void *context, uint32_t address) {
    const DosHleLookahead *code = context;
    uint32_t i = address - code->pc;
    return i < 10 ? code->bytes[i] : 0;
}

static int dos_hle_length(uint8_t opcode) { (void)opcode; return 1; }

static int dos_hle_flow(const uint8_t *bytes, uint32_t pc, DpFlowInfo *flow) {
    DosX86 cpu;
    dos_x86_init_flat(&cpu, pc, 0);
    DosHleLookahead code = { bytes, pc };
    const DosX86Bus bus = { .read = dos_hle_lookahead, .write = dos_hle_discard, .context = &code };
    unsigned length = 0;
    dos_x86_execute(&cpu, &bus, &length);
    if (!length || length > 10) return 0;
    *flow = (DpFlowInfo){ .kind = DP_FLOW_SEQ, .fall = 1, .target = -1,
        .cond = -1, .length = length, .pair = DP_REG_PAIR_NONE };
    unsigned prefix = 0;
    while (prefix + 1 < length) {
        uint8_t op = bytes[prefix];
        if (op != 0x26 && op != 0x2e && op != 0x36 && op != 0x3e &&
            op != 0x64 && op != 0x65 && op != 0x66 && op != 0x67 && op != 0xf2 && op != 0xf3) break;
        ++prefix;
    }
    unsigned op = bytes[prefix];
    unsigned immediate = prefix + 1;
    bool direct_transfer = false;
    if ((op >= 0x70 && op <= 0x7f) || (op >= 0xe0 && op <= 0xe3) ||
        (op == 0x0f && immediate < length && (bytes[immediate] & 0xf0) == 0x80)) {
        flow->kind = DP_FLOW_COND;
        flow->cond = bytes[op == 0x0f ? immediate++ : prefix] & 15;
        direct_transfer = true;
    } else if (op == 0xe8 || op == 0xe9 || op == 0xeb) {
        flow->call = flow->fall = op == 0xe8;
        flow->kind = flow->call ? DP_FLOW_CALL : DP_FLOW_JUMP;
        direct_transfer = true;
    } else if (op == 0xff && immediate < length) {
        unsigned group = (bytes[immediate] >> 3) & 7;
        if (group == 2 || group == 4) {
            flow->kind = group == 2 ? DP_FLOW_CALL : DP_FLOW_INDIRECT;
            flow->call = flow->fall = group == 2;
            if (bytes[immediate] >= 0xc0) flow->pair = bytes[immediate] & 7;
        }
    } else if (op == 0xc2 || op == 0xc3 || op == 0xcf || op == 0xea || op == 0xf4) {
        flow->kind = op == 0xea ? DP_FLOW_INDIRECT : op == 0xf4 ? DP_FLOW_SEQ : DP_FLOW_RET;
        flow->fall = 0;
        flow->halt = op == 0xf4;
    } else if (op == 0xcd) {
        /* A DOS service call may return, but the static closure cannot know
         * the function number: stop there instead of walking the data after
         * it.  Natural execution still covers whatever follows. */
        flow->kind = DP_FLOW_SEQ;
        flow->fall = 0;
        flow->halt = 1;
    }
    if (direct_transfer) {
        unsigned width = length - immediate;
        if (width != 1 && width != 2 && width != 4) return 0;
        uint32_t delta = 0;
        for (unsigned i = 0; i < width; ++i) delta |= (uint32_t)bytes[immediate + i] << (8 * i);
        uint32_t sign = 1u << (8 * width - 1);
        uint32_t target = pc + length + ((delta ^ sign) - sign);
        flow->target = width == 2 ? target & 0xffffu : target;
    }
    return length;
}

static size_t dos_hle_static_roots(const uint8_t *rom, size_t n, uint32_t base, uint32_t *out, size_t max) {
    (void)base;
    if (!rom || n < 64 || max == 0 || rom[0] != 'M' || rom[1] != 'Z') return 0;
    uint32_t header = (uint32_t)rom[60] | (uint32_t)rom[61] << 8 | (uint32_t)rom[62] << 16 | (uint32_t)rom[63] << 24;
    if ((uint64_t)header + 0x84 > n || memcmp(rom + header, "LE\0\0", 4)) return 0;
    const uint8_t *h = rom + header;
    uint32_t objects = (uint32_t)h[0x44] | (uint32_t)h[0x45] << 8 | (uint32_t)h[0x46] << 16 | (uint32_t)h[0x47] << 24;
    uint32_t code = (uint32_t)h[0x18] | (uint32_t)h[0x19] << 8 | (uint32_t)h[0x1a] << 16 | (uint32_t)h[0x1b] << 24;
    uint32_t ip = (uint32_t)h[0x1c] | (uint32_t)h[0x1d] << 8 | (uint32_t)h[0x1e] << 16 | (uint32_t)h[0x1f] << 24;
    uint32_t objoff = (uint32_t)h[0x40] | (uint32_t)h[0x41] << 8 | (uint32_t)h[0x42] << 16 | (uint32_t)h[0x43] << 24;
    uint64_t obj = (uint64_t)header + objoff;
    if (!objects || !code || code > objects || obj + 24ull * code > n) return 0;
    const uint8_t *co = rom + obj + 24u * (code - 1);
    uint32_t cbase = (uint32_t)co[4] | (uint32_t)co[5] << 8 | (uint32_t)co[6] << 16 | (uint32_t)co[7] << 24;
    uint32_t clen = (uint32_t)co[0] | (uint32_t)co[1] << 8 | (uint32_t)co[2] << 16 | (uint32_t)co[3] << 24;
    if (ip >= clen || cbase > UINT32_MAX - ip) return 0;
    out[0] = cbase + ip;
    return 1;
}

// The signature of a known DOS packer (UPX, LZEXE, PKLITE, EXEPACK): what such a program calls is not in its file.
static int dos_is_packed(const uint8_t *image, size_t size) {
    if (size >= 34 && (!memcmp(image + 28, "LZ09", 4) || !memcmp(image + 28, "LZ91", 4) ||
                       !memcmp(image + 30, "PKLITE", 6))) return 1;
    for (size_t i = 0; i + 4 <= size; i++)
        if (!memcmp(image + i, "UPX!", 4) ||
            (i + 26 <= size && !memcmp(image + i, "Packed file is corrupt", 22))) return 1;
    return 0;
}

// A program that asks for expanded or extended memory names the EMS device, calls INT 67h or asks INT 2Fh 4300h.
static int dos_wants_memext(const uint8_t *image, size_t size) {
    if (dos_is_packed(image, size)) return 1;
    for (size_t i = 0; i + 1 < size; i++)
        if ((image[i] == 0xcd && image[i + 1] == 0x67) ||
            (i + 5 <= size && !memcmp(image + i, "\xb8\x00\x43\xcd\x2f", 5)) ||
            (i + 8 <= size && !memcmp(image + i, "EMMXXXX0", 8))) return 1;
    return 0;
}

static DpMachine *dos_machine(const uint8_t *image, size_t size, int com, const char *name,
                              const uint8_t *extender, size_t extender_size, int hle) {
    // The branch decoder is shared. DOS owns its segment and service semantics.
    static const DpIsa isa = { .name = "x86-real", .ptr_width = 2, .length = dos_length, .flow = dos_flow };
    static const DpIsa isa32 = { .name = "x86-flat32", .ptr_width = 4, .length = dos_hle_length, .flow = dos_hle_flow,
                                 .static_roots = dos_hle_static_roots };
    if (size >= UINT32_MAX || extender_size > DOS_RAM) return NULL;
    DpMachine *m = calloc(1, sizeof *m);
    const uint32_t pool_size = !hle && dos_wants_memext(image, size) ? DOS_MEMEXT_POOL_SIZE : 0;
    const size_t tail = extender_size + pool_size * (1 + sizeof(uint32_t));
    Dos *d = aligned_alloc(DP_DIRTY_PAGE, dos_instance(tail));   // whole pages: their writes are tracked
    if (d) memset(d, 0, dos_instance(tail));
    if (!m || !d) { free(m); free(d); return NULL; }
    d->image = image;
    d->stop_opcode = -1;
    d->size = size;
    d->com = com;
    d->extender_size = extender_size;
    d->pool_size = pool_size;
    d->state.has_extender = extender_size != 0;
    if (extender_size) memcpy(d->extender, extender, extender_size);
    if (hle) {
        d->program_path = name;
        const char *base = strrchr(name, '/');
        if (base) name = base + 1;
    }
    if (!*name || strlen(name) >= sizeof d->state.program) name = com ? "APP.COM" : "APP.EXE";
    for (size_t i = 0; name[i]; ++i) d->state.program[i] = toupper((unsigned char)name[i]);
    m->impl = d;
    d->hle = hle;
    if (hle) {
        DosLeEntry le;
        memset(d->state.source, 0xff, sizeof d->state.source);
        if (dos_le_load(image, size, d->state.ram, d->state.source, DOS_RAM, &le) != DOS_LE_OK) {
            dos_close(m);
            return NULL;
        }
        for (size_t i = 0; i < DOS_RAM; ++i) ++d->state.source[i];
        if (!dos_services_start(&d->services, &d->x86, d->state.ram, DOS_RAM, &le, d->program_path)) {
            free(d);
            free(m);
            return NULL;
        }
        d->cpu.instruction_context = d;
        const DosX86Bus clock = { .device = &d->services };
        dos_services_timer(&clock, &d->x86); // the first period starts here, as in the native host
    } else if (!load_process(d)) { dos_close(m); return NULL; }
    m->name = hle ? "dos-hle" : "dos";
    m->isa = hle ? &isa32 : &isa;
    m->ram_size = m->ram_view_len = DOS_RAM;
    m->ram_index = dos_ram_index;
    m->ram_addr = dos_ram_addr;
    m->ram_view = dos_ram;
    m->ram_source = dos_ram_source;
    m->ram_source_set = dos_ram_source_set;
    m->state_hash = dos_state_hash;
    m->ctx_reg_hash = dos_context;
    m->state_bytes = dos_state_bytes;
    m->save = dos_save;
    m->load = dos_load;
    m->keep = dos_keep;
    m->rewind = dos_rewind;
    m->load_over = dos_load_over;
    m->written_over = dos_written_over;
    m->rom_index = dos_index;
    m->fetch = dos_fetch;
    m->fetch_n = dos_fetch_n;
    m->pc = dos_pc;
    m->set_pc = dos_set_pc;
    m->run = hle ? dos_hle_run : dos_run;
    m->invert_condition = hle ? NULL : dos_alternate;
    m->observe = dos_observe;
    m->data_dest = dos_data_dest;
    m->port_dest = dos_port_dest;
    if (hle) { m->linear = 1; m->code_base = 0; }
    m->dmap = dos_declare(d);
    m->clone = dos_clone;
    m->render = dos_render;
    m->close = dos_close;
    return m;
}

DpMachine *dp_machine_dos(const uint8_t *image, size_t size, int com, const char *name,
                          const uint8_t *extender, size_t extender_size) {
    return dos_machine(image, size, com, name, extender, extender_size, 0);
}

DpMachine *dp_machine_dos_hle(const uint8_t *image, size_t size, const char *name) {
    return dos_machine(image, size, 0, name, NULL, 0, 1);
}

void dp_dos_stop_report(DpMachine *m) {
    const Dos *d = m->impl;
    if (d->stop_call) {
        unsigned call = d->stop_call - 1;
        fprintf(stderr, "deepeel: dos: unsupported INT %02X AH=%02X at %05X",
                call >> 8, call & 255, d->stop_pc);
        if (d->stop_program[0]) fprintf(stderr, " (%.127s)", d->stop_program);
        fputc('\n', stderr);
    } else if (d->stop_opcode >= 0)
        fprintf(stderr, "deepeel: dos: unsupported opcode %02X at %05X\n", d->stop_opcode, d->stop_pc);
}

void dp_dos_count_iterations(DpMachine *m) {
    Dos *d = m->impl;
    d->rep_by_iteration = 1;
    if (!d->hle) d->cpu.bizhawk_timing = false;
}

int dp_dos_can_step(DpMachine *m) {
    Dos *d = m->impl;
    if (!d->hle) return !d->state.stopped && !d->cpu.halted;
    if (d->x86.halted || d->x86.eip >= DOS_RAM) return 0;
    // The common explorer marks bytes before executing them. Validate the
    // partial interpreter's instruction on a copy before admitting coverage.
    DosX86 probe = d->x86;
    DosServices services = d->services;
    const DosX86Bus bus = {
        .read = dos_hle_read, .write = dos_hle_discard, .interrupt = dos_services_interrupt,
        .port = dos_services_port, .clock = dos_services_clock, .program_path = d->program_path, .context = d, .device = &services
    };
    if (dos_x86_execute(&probe, &bus, NULL) == DOS_X86_OK) return 1;
    d->stop_pc = d->x86.eip;
    d->stop_opcode = dos_hle_read(d, d->x86.eip);
    return 0;
}

int dp_dos_is_le(const uint8_t *image, size_t size) {
    uint8_t *ram = calloc(DOS_RAM, 1);
    DosLeEntry entry;
    int le = ram && dos_le_load(image, size, ram, NULL, DOS_RAM, &entry) == DOS_LE_OK;
    free(ram);
    return le;
}
