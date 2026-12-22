/*
   deepeel desync capture harness for the snes9x 1.43 (rr fork) core.

   Replays an SMV movie headless and writes a DRP1 state stream (refpipe.h; `deepeel desync ingest` makes the DSY4) matching the
   m0boy SNES machine adapter domain order (see src/mach/snes_machine.c).
   Native 32-bit Linux build: the i386 ASM CPU core (required for movie sync,
   see Makefile.mingw) is 32-bit x86 assembly; no window, no Lua, no sound
   device, no wine. Per-frame dumps happen through S9xMovieFrameHook, at the
   same anchor as the historical Lua frameadvance capture.

   usage: snes9x-capture <rom> <movie|--boot> <out.dsy> <first_frame> <last_frame>
          [frame=freeze-path ...]
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "snes9x.h"
#include "memmap.h"
#include "apu.h"
#include "movie.h"
#include "disasm.h"
#include "snapshot.h"
#include "display.h"
#include "gfx.h"
#include "soundux.h"
#include "conffile.h"
#include "ppu.h"
#include "port.h"
#include "../../src/core/timing_trace.h"

extern void (*S9xMovieFrameHook)(uint32 frame);

static DpTimingTrace timing;
static bool boot;
static uint32 boot_frame;

static uint32 capture_frame_counter()
{
    return boot ? boot_frame : S9xMovieGetFrameCounter();
}
extern "C" {
int dp_ref_timing_enabled;

void dp_ref_io_timing(unsigned address, unsigned value, int write) {
    if (!dp_ref_timing_enabled) return;
    const uint32 frame = capture_frame_counter() + (CPU.V_Counter < PPU.ScreenHeight);
    dp_timing_write(&timing, frame, CPU.V_Counter, write ? "write" : "read",
                    CPU.Cycles, 0, address, -1, value, 0, 0, 0, APU.OutPorts, "");
}

void dp_ref_cpu_timing() {
    const uint32 frame = capture_frame_counter() + (CPU.V_Counter < PPU.ScreenHeight);
    if (frame < timing.first || frame > timing.last) return;
    char state[96];
    snprintf(state, sizeof state, "wait_counter=%u wait_marked=%d nmi=%d irq=%d",
             (unsigned)CPU.WaitCounter, CPU.WaitAddress != NULL,
             !!(CPU.Flags & NMI_FLAG), !!(CPU.Flags & IRQ_PENDING_FLAG));
    dp_timing_write(&timing, frame, CPU.V_Counter, "cpu", CPU.Cycles, 0,
                    Registers.PBPC & 0xffffff, *CPU.PC, Registers.A.W,
                    Registers.X.W, Registers.Y.W, Registers.S.W, APU.OutPorts, state);
}

void dp_ref_smp_timing() {
    if (!dp_ref_timing_enabled) return;
    const uint32 frame = capture_frame_counter() + (CPU.V_Counter < PPU.ScreenHeight);
    if (frame < timing.first || frame > timing.last) return;
    const unsigned enabled = !!APU.TimerEnabled[0] | (!!APU.TimerEnabled[1] << 1)
                             | (!!APU.TimerEnabled[2] << 2);
    char state[128];
    snprintf(state, sizeof state,
             "timer_stage=%u/%u/%u timer_output=%u/%u/%u timer_enable=%u wait_counter=%u",
             APU.Timer[0], APU.Timer[1], APU.Timer[2],
             IAPU.RAM[0xfd], IAPU.RAM[0xfe], IAPU.RAM[0xff], enabled, (unsigned)IAPU.WaitCounter);
    dp_timing_write(&timing, frame, CPU.V_Counter, "smp", CPU.Cycles, APU.Cycles,
                    (uint32)(IAPU.PC - IAPU.RAM), *IAPU.PC, APURegisters.YA.B.A,
                    APURegisters.X, APURegisters.YA.B.Y, APURegisters.S, APU.OutPorts, state);
}
}

static FILE* dsy;
// timer-hit dating (DEEPEEL_SNES_WIP_TRACE), written by apu.cpp's
// S9xUpdateAPUTimer: frame, V_Counter, timer — aligned with the m0boy core
FILE *wip_tracef;
// cumulative consumed S-CPU cycles (cpuexec.S keeps the deficit of the
// idle-skip out of this): the reference side of deepeel's "billed" domain.
extern "C" unsigned long long g_bill;
// per-scanline differential trace (DEEPEEL_REF_LINE_TRACE): vcounter,
// cumulative billed cycles, PC offset, PB — one record per HBLANK_END.
extern "C" void S9xTraceLineHook (void);
static uint32_t g_trace_last = 0;   // set from main() once args are parsed
static FILE* tracef;
void S9xTraceLineHook (void)
{
    if (!tracef)
    {
        const char* path = getenv("DEEPEEL_REF_LINE_TRACE");
        if (!path)
            return;
        tracef = fopen(path, "wb");
        if (!tracef)
            return;
    }
    if (g_trace_last && capture_frame_counter() > g_trace_last)
        return;   // bounded diagnosis trace
    // 5th word: one WRAM byte (DEEPEEL_SNES_WATCH_ADDR) sampled at the
    // same instant, for write dating (matches the m0boy line trace).
    static unsigned watch = ~0u;
    static int watch_init;
    if (!watch_init)
    {
        const char* w = getenv("DEEPEEL_SNES_WATCH_ADDR");
        if (w) watch = (unsigned) strtoul(w, 0, 0);
        watch_init = 1;
    }
    uint32_t rec[6] = {(uint32) CPU.V_Counter, (uint32) g_bill,
                       (uint32) ((uintptr_t) CPU.PCAtOpcodeStart & 0xFFFFu), Registers.PB,
                       watch < 0x20000u ? Memory.RAM[watch] : 0,
                       (uint32) (IAPU.PC - IAPU.RAM)};
    fwrite(rec, 4, 6, tracef);
}
static uint32_t last_written = 0;
static uint32_t g_first = 0, g_last = 0, g_stride = 1;
static char** g_checkpoints;
static int g_ncheckpoints;
static const char* g_frames_dir = NULL; // watch mode: one PPM per movie frame
static bool g_pace = FALSE;             // wait until the viewer ate the last image

static void fail (const char* message);
static void dump_frame (uint32 frame);

static void le(FILE* out, uint32 value, int count)
{
    for (int i = 0; i < count; i++)
    {
        uint8_t byte = value & 0xFF;
        fwrite(&byte, 1, 1, out);
        value >>= 8;
    }
}

static void write_domain(const char* name, const uint8_t* data, uint32 size)
{
    size_t len = strlen(name);
    fwrite(&len, 1, 1, dsy);
    fwrite(name, 1, len, dsy);
    le(dsy, size, 4);
    fwrite(data, 1, size, dsy);
}

static void write_domain_be16(const char* name, const uint16_t* data, uint32 count)
{
    size_t len = strlen(name);
    fwrite(&len, 1, 1, dsy);
    fwrite(name, 1, len, dsy);
    le(dsy, count * 2, 4);
    for (uint32 i = 0; i < count; i++)
        le(dsy, data[i], 2);
}

static void dump_frame(uint32 frame)
{
    le(dsy, frame, 4);
    const long size_at = ftell(dsy);   // DRP1 record: the byte size of what follows is patched in once the blocks are written
    le(dsy, 0, 4);
    le(dsy, 9, 2); // wram, vram, aram, oam, cgram, scpu_regs, vcounter, billed (+sram)
    write_domain("wram", Memory.RAM, 0x20000);
    write_domain("vram", Memory.VRAM, 0x10000);
    write_domain("aram", IAPU.RAM, 0x10000);
    write_domain("oam", PPU.OAMData, 544);
    write_domain_be16("cgram", PPU.CGDATA, 256);
    uint32 sram_size = (uint32)(Memory.SRAMMask + 1);
    if (sram_size > 0x20000)
        sram_size = 0x20000;
    if (sram_size)
        write_domain("sram", Memory.SRAM, sram_size);
    // Match snes_dump_dsy: pc, k, s, p, e, a, x, y, d, dbr.
    uint8_t cpu[16] = {
        (uint8)(Registers.PCw & 0xFF), (uint8)(Registers.PCw >> 8),
        Registers.PB,
        (uint8)(Registers.S.W & 0xFF), (uint8)(Registers.S.W >> 8),
        Registers.PL, Registers.PH,
        (uint8)(Registers.A.W & 0xFF), (uint8)(Registers.A.W >> 8),
        (uint8)(Registers.X.W & 0xFF), (uint8)(Registers.X.W >> 8),
        (uint8)(Registers.Y.W & 0xFF), (uint8)(Registers.Y.W >> 8),
        (uint8)(Registers.D.W & 0xFF), (uint8)(Registers.D.W >> 8),
        Registers.DB,
    };
    write_domain("scpu_regs", cpu, 16);
    uint8_t vc[2] = {(uint8)(CPU.V_Counter & 0xFF), (uint8)((CPU.V_Counter >> 8) & 0xFF)};
    write_domain("vcounter", vc, 2);
    // the cumulative consumed S-CPU cycles: the timing drift observable,
    // the reference side of the deepeel "billed" domain (snes_billed_total).
    uint32_t cyc = (uint32)g_bill;
    uint8_t bl[4] = {(uint8)cyc, (uint8)(cyc >> 8), (uint8)(cyc >> 16), (uint8)(cyc >> 24)};
    write_domain("billed", bl, 4);
    const long end_at = ftell(dsy);
    fseek(dsy, size_at, SEEK_SET); le(dsy, (uint32)(end_at - size_at - 4), 4); fseek(dsy, end_at, SEEK_SET);
    last_written = frame;
}

// Port callbacks the core expects (win32/unix ports provide these).

void S9xExit ()
{
    fflush(stdout);
    exit(1);
}

void S9xMessage (int /*type*/, int /*number*/, const char* message)
{
    fprintf(stdout, "%s\n", message);
    fflush(stdout);
}

void S9xInitDisplay (int, char**)
{
    // No window, but the renderer still writes to a screen buffer: allocate
    // what the unix video drivers allocate (gfx.h pitch is 1024 bytes).
    GFX.Pitch = IMAGE_WIDTH * 2;
    GFX.Screen = (uint8*) malloc(GFX.Pitch * IMAGE_HEIGHT);
    GFX.SubScreen = (uint8*) malloc(GFX.Pitch * IMAGE_HEIGHT);
    GFX.ZBuffer = (uint8*) malloc((GFX.Pitch >> 1) * IMAGE_HEIGHT);
    GFX.SubZBuffer = (uint8*) malloc((GFX.Pitch >> 1) * IMAGE_HEIGHT);
    if (!GFX.Screen || !GFX.SubScreen || !GFX.ZBuffer || !GFX.SubZBuffer)
        fail("out of memory for the screen buffer");
}

static void write_frame_image (uint32 frame);
static void write_screen_record (uint32 frame);
static bool boot_image_selected (uint32 frame);
static uint32 g_screen_frame;
static int g_screen_pending;

/* S9xEndScreenRefresh calls this after FLUSH_REDRAW has rendered the whole
 * visible frame (every line, including the top HDMA-flushed rows and the last
 * line).  S9xMovieFrameHook runs one scanline earlier at V_Counter == 224,
 * before RenderLine(223) and before that flush, so capturing there took a
 * mixed picture when scroll/color math changed per line. */
bool8 S9xDeinitUpdate (int, int)
{
    if (g_screen_pending) {
        g_screen_pending = 0;
        write_screen_record(g_screen_frame);
        if (g_frames_dir && (!boot || boot_image_selected(g_screen_frame)) &&
            (!getenv("DEEPEEL_REF_PNG_RANGE") ||
             (g_screen_frame >= g_first && g_screen_frame <= g_last))) {
            char previous[_MAX_PATH];
            sprintf(previous, "%s/frame-%u.png", g_frames_dir, g_screen_frame - 1);
            while (g_pace && g_screen_frame > 1 && access(previous, F_OK) == 0) {
                struct timespec pause = {0, 1000000};
                nanosleep(&pause, NULL);
            }
            write_frame_image(g_screen_frame);
        }
    }
    return TRUE;
}

bool8 S9xInitUpdate (void)
{
    return TRUE;
}

void S9xProcessEvents (bool8)
{
}

void S9xSetTitle (const char*)
{
}

void S9xSyncSpeed ()
{
}

void S9xInitInputDevices ()
{
}

bool8 S9xOpenSoundDevice (int, bool8, int)
{
    // Headless capture: the device is a bottomless sink. SoundSync timing is
    // driven by S9xGenerateSound inside the core, not by this device.
    return TRUE;
}

const char* S9xGetDirectory (enum s9x_getdirtype)
{
    return ".";
}

const char* S9xGetFilename (const char* extension, enum s9x_getdirtype)
{
    static char filename [_MAX_PATH];
    strcpy(filename, "snes9x-capture");
    strcat(filename, extension);
    return filename;
}

const char* S9xGetFilenameInc (const char* extension, enum s9x_getdirtype dirtype)
{
    return S9xGetFilename(extension, dirtype);
}

bool8 S9xDoScreenshot (int, int)
{
    return FALSE;
}

void S9xAutoSave ()
{
}

// Symbols the win32 GUI normally provides; unused by the console capture.

const char* S9xBasename (const char* filename)
{
    const char* slash = strrchr(filename, '/');
    const char* back = strrchr(filename, '\\');
    if (back > slash)
        slash = back;
    return slash ? slash + 1 : filename;
}

bool8 S9xOpenSnapshotFile (const char* base, bool8 read_only, STREAM* file)
{
    char path [_MAX_PATH];
    strcpy(path, base);
    if (!strchr(S9xBasename(base), '.'))
        strcat(path, ".frz");
    *file = OPEN_STREAM(path, read_only ? "rb" : "wb");
    return *file ? TRUE : FALSE;
}

void S9xCloseSnapshotFile (STREAM file)
{
    CLOSE_STREAM(file);
}

bool8 S9xFreezePlatformDepends (const char*)
{
    return TRUE;
}

bool8 S9xUnfreezePlatformDepends (const char*)
{
    return TRUE;
}

extern "C" char* osd_GetPackDir ()
{
    return (char*) ".";
}

void Update_RAM_Search ()
{
}

void S9xExtraUsage ()
{
}

void S9xParseArg (char**, int&, int)
{
}

void S9xParsePortConfig (ConfigFile&, int)
{
}

// Lua hooks from luasav.h/s9xlua.h, dead without the Lua engine.
class LuaSaveData
{
public:
    ~LuaSaveData() { ClearRecords(); }
    void ExportRecords(void*) const;
    void ImportRecords(void*);
    void ClearRecords();
};

void LuaSaveData::ExportRecords (void*) const {}
void LuaSaveData::ImportRecords (void*) {}
void LuaSaveData::ClearRecords () {}
void CallRegisteredLuaLoadFunctions (int, const LuaSaveData&) {}
void CallRegisteredLuaSaveFunctions (int, LuaSaveData&) {}
void S9xLuaEnableGui (bool) {}
void S9xLuaClearGui () {}

void SetInfoDlgColor (unsigned char, unsigned char, unsigned char)
{
}

static char g_sdd1_dir[1024];
static int sdd1_index_cmp (const void *a, const void *b)
{
    return (int)(*(const uint32 *) a - *(const uint32 *) b);
}
static bool8 sdd1_read_file (const char *path, uint8 **out, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return FALSE;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return FALSE; }
    long n = ftell(f);
    rewind(f);
    if (n <= 0) { fclose(f); return FALSE; }
    uint8 *buf = (uint8 *) malloc((size_t) n);
    if (!buf || fread(buf, 1, (size_t) n, f) != (size_t) n) { free(buf); fclose(f); return FALSE; }
    fclose(f);
    *out = buf; *len = (size_t) n;
    return TRUE;
}
void S9xLoadSDD1Data ()
{
    // Snes9x 1.43 has two S-DD1 paths: the pre-decompressed SDD1GFX.IDX/DAT
    // pack (the old format described in unix/unix.cpp) and the on-the-fly
    // SDD1_DECOMP stream.  The pack sits beside the ROM (or in
    // DEEPEEL_SDD1_PACK_DIR); prefer it, and fall back to the stream.
    Settings.SDD1Pack = FALSE;
    Memory.FreeSDD1Data();
    const char *dir = getenv("DEEPEEL_SDD1_PACK_DIR");
    if (!dir || !*dir) dir = g_sdd1_dir[0] ? g_sdd1_dir : ".";
    char pi[1200], pd[1200];
    const char *idx_names[] = { "sdd1gfx.idx", "SDD1GFX.IDX" };
    const char *dat_names[] = { "sdd1gfx.dat", "SDD1GFX.DAT" };
    uint8 *idx = NULL, *dat = NULL;
    size_t ilen = 0, dlen = 0;
    for (unsigned i = 0; i < 2 && !idx; i++) {
        snprintf(pi, sizeof pi, "%s/%s", dir, idx_names[i]);
        sdd1_read_file(pi, &idx, &ilen);
    }
    for (unsigned i = 0; i < 2 && !dat; i++) {
        snprintf(pd, sizeof pd, "%s/%s", dir, dat_names[i]);
        sdd1_read_file(pd, &dat, &dlen);
    }
    if (!idx || !dat) {
        free(idx); free(dat);
        Settings.SDD1Pack = TRUE;
        return;
    }
    Memory.SDD1Index = idx;
    Memory.SDD1Entries = (uint32) (ilen / 12);
    Memory.SDD1Data = dat;
    qsort(Memory.SDD1Index, Memory.SDD1Entries, 12, sdd1_index_cmp);
}

bool8 S9xLuaRerecordCountSkip ()
{
    return FALSE;
}

bool8 S9xReadMousePosition (int, int&, int&, uint32&)
{
    return FALSE;
}

bool8 S9xReadSuperScopePosition (int&, int&, uint32&)
{
    return FALSE;
}

uint32 S9xReadJoypad (int)
{
    // Movie playback latches the inputs itself.
    return 0;
}

void S9xAutoSaveSRAM ()
{
}

void S9xSetPalette ()
{
}

void S9xLuaGui (void*, int, int, int, int)
{
}

void CallRegisteredLuaFunctions (LuaCallID)
{
}

// Sound is mixed inside the core (S9xGenerateSound when SoundSync); the unix
// no-sound build ships the same empty generators.
extern "C" void S9xGenerateSound (void)
{
}

extern "C" void S9xGenerateFrameSound (void)
{
}

extern "C" void snes9x_clear_change_log (void)
{
}

char lua_spc_autosearch_filename [_MAX_PATH] = {0};

// Path helpers the DOS/Windows-era core expects; the unix port ships these
// too. Handles both separators.
static const char* last_slash (const char* path)
{
    const char* slash = strrchr(path, '/');
    const char* back = strrchr(path, '\\');
    if (back > slash)
        slash = back;
    return slash;
}

void _splitpath (const char* path, char* drive, char* dir, char* name, char* ext)
{
    if (drive)
        drive[0] = 0;
    if (dir)
        dir[0] = 0;
    if (name)
        name[0] = 0;
    if (ext)
        ext[0] = 0;
    const char* slash = last_slash(path);
    const char* dot = strrchr(path, '.');
    if (dot && dot < slash)
        dot = NULL;
    const char* base = slash ? slash + 1 : path;
    if (dir && slash)
    {
        size_t len = (size_t)(slash - path) + 1;
        if (len >= (size_t) _MAX_PATH)
            len = _MAX_PATH - 1;
        memcpy(dir, path, len);
        dir[len] = 0;
    }
    size_t stem = (dot ? (size_t)(dot - base) : strlen(base));
    if (name && stem >= (size_t) _MAX_PATH)
        stem = _MAX_PATH - 1;
    if (name)
    {
        memcpy(name, base, stem);
        name[stem] = 0;
    }
    if (ext && dot)
        strcpy(ext, dot);
}

void _makepath (char* path, const char* drive, const char* dir, const char* name, const char* ext)
{
    (void) drive;
    strcpy(path, dir ? dir : "");
    strcat(path, name ? name : "");
    if (ext && ext[0] && (!name || !strchr(name, '.')))
        strcat(path, ext);
}

bool JustifierOffscreen ()
{
    return FALSE;
}

void JustifierButtons (uint32&)
{
}

void CallRegisteredLuaMemHook (unsigned int, int, unsigned int, LuaMemHookType)
{
}

// Called by S9xMovieUpdate right after each movie frame latch: the same
// anchor the Lua frameadvance/framecount capture used. The state is the end
// of the previous emulation frame with this frame's inputs just latched.
// Watch feed: PPM (PIL sniffs the content, the lsnes feed names files .png).
static void write_frame_image (uint32 frame)
{
    char path[_MAX_PATH];
    char temp[_MAX_PATH];
    sprintf(path, "%s/frame-%u.png", g_frames_dir, frame);
    // publish under a temporary name: the watch reader must never see a
    // half-written image (rename is atomic on the same directory)
    sprintf(temp, "%s/frame-%u.tmp", g_frames_dir, frame);
    FILE* out = fopen(temp, "wb");
    if (!out)
        fail("cannot write watch image");
    uint32 width = IPPU.RenderedScreenWidth;
    uint32 height = IPPU.RenderedScreenHeight;
    fprintf(out, "P6\n%u %u\n255\n", width, height);
    for (uint32 y = 0; y < height; y++)
    {
        const uint16* line = (const uint16*)(GFX.Screen + y * GFX.Pitch);
        for (uint32 x = 0; x < width; x++)
        {
            uint16 pixel = line[x];
            fputc(((pixel >> 11) & 0x1F) << 3, out);
            fputc(((pixel >> 5) & 0x3F) << 2, out);
            fputc((pixel & 0x1F) << 3, out);
        }
    }
    fclose(out);
    if (rename(temp, path) != 0)
        fail("cannot publish watch image");
}

static bool boot_image_selected(uint32 frame)
{
    if (frame < g_first || frame > g_last)
        return false;
    const char* list = getenv("DEEPEEL_DSY_IMAGE_FRAMES");
    if (!list)
        return frame == g_last || (frame - g_first) % g_stride == 0;
    while (*list) {
        char* end;
        if (strtoul(list, &end, 10) == frame)
            return true;
        if (*end != ',')
            break;
        list = end + 1;
    }
    return false;
}

// DEEPEEL_SCREEN_OUT=<file> (DEEPEEL_SCREEN_EVERY=n): the screen as a DSC1 stream (src/core/screencmp.h):
// "DSC1", then { u32 frame, u16 w, u16 h, w*h RGB565 little-endian } records, compared by `desync run`.
// Called at the movie latch, where GFX.Screen still holds the previous frame's picture: the record is
// labelled with the latched frame number, as the other drivers do (fceux_dsy.lua).
static void write_screen_record (uint32 frame)
{
    static FILE* scr = NULL;
    static bool opened = false;
    static unsigned every = 1;
    if (!opened)
    {
        opened = true;
        const char* path = getenv("DEEPEEL_SCREEN_OUT");
        if (!path)
            return;
        if (const char* e = getenv("DEEPEEL_SCREEN_EVERY"))
            every = (unsigned) strtoul(e, NULL, 10);
        if (!every)
            every = 1;
        scr = fopen(path, "wb");
        if (!scr)
            fail("cannot write DEEPEEL_SCREEN_OUT");
        fwrite("DSC1", 1, 4, scr);
    }
    if (!scr || frame % every)
        return;
    const uint32 width = IPPU.RenderedScreenWidth;
    const uint32 height = IPPU.RenderedScreenHeight;
    uint8 head[8] = { (uint8) frame, (uint8) (frame >> 8), (uint8) (frame >> 16), (uint8) (frame >> 24),
                      (uint8) width, (uint8) (width >> 8), (uint8) height, (uint8) (height >> 8) };
    fwrite(head, 1, 8, scr);
    for (uint32 y = 0; y < height; y++)
    {
        const uint16* line = (const uint16*) (GFX.Screen + y * GFX.Pitch);
        for (uint32 x = 0; x < width; x++)
        {
            const uint8 px[2] = { (uint8) line[x], (uint8) (line[x] >> 8) };
            fwrite(px, 1, 2, scr);
        }
    }
    fflush(scr);
}

static void movie_frame_hook (uint32 frame)
{
    if (boot) frame = ++boot_frame;
    g_screen_frame = frame;
    g_screen_pending = 1;
    if (frame < g_first || frame > g_last)
        return;
    if (frame == g_last || (frame - g_first) % g_stride == 0) dump_frame(frame);
    for (int i = 0; i < g_ncheckpoints; i++)
    {
        char* arg = g_checkpoints[i];
        char* equals = strchr(arg, '=');
        if (equals && (uint32) atoi(arg) == frame)
        {
            *equals = 0;
            STREAM out = OPEN_STREAM(equals + 1, "wb");
            if (!out)
                fail("cannot write native state");
            S9xFreezeToStream(out);
            CLOSE_STREAM(out);
            *equals = '=';
        }
    }
}

static void fail (const char* message)
{
    fprintf(stderr, "snes9x-capture: %s\n", message);
    fflush(stderr);
    exit(1);
}

int main (int argc, char** argv)
{
    if (argc < 6)
        fail("usage: snes9x-capture <rom> <movie|--boot> <out.dsy> <first> <last> [frame=freeze]...");

    const char* rom_path = argv[1];
    {
        snprintf(g_sdd1_dir, sizeof g_sdd1_dir, "%s", rom_path);
        char *slash = strrchr(g_sdd1_dir, '/');
        if (slash) *slash = 0; else snprintf(g_sdd1_dir, sizeof g_sdd1_dir, ".");
    }
    const char* movie_path = argv[2];
    boot = !strcmp(movie_path, "--boot");
    const char* dsy_path = argv[3];
    g_first = (uint32) atoi(argv[4]);
    g_last = (uint32) atoi(argv[5]);
    g_checkpoints = argv + 6;
    g_trace_last = g_last;
    if (const char* stride = getenv("DEEPEEL_DSY_STRIDE"))
        g_stride = (uint32_t)strtoul(stride, NULL, 10);
    if (!g_stride) fail("capture stride must be positive");
    dp_timing_init(&timing);
    dp_ref_timing_enabled = timing.file != NULL;
    {
        // per-op CPU trace for boot diagnosis (DEEPEEL_REF_CPU_TRACE)
        const char *ct = getenv ("DEEPEEL_REF_CPU_TRACE");
        if (ct) S9xTraceLogStream = fopen (ct, "w");
    }
    {
        // timer-hit dating, aligned with the m0boy core's DEEPEEL_SNES_WIP_TRACE
        extern FILE *wip_tracef;
        const char *wt = getenv ("DEEPEEL_SNES_WIP_TRACE");
        if (wt) wip_tracef = fopen (wt, "wb");
    }
    g_ncheckpoints = argc - 6;
    for (int i = 6; i < argc; i++)
    {
        if (!strncmp(argv[i], "--frames-dir=", 13))
        {
            g_frames_dir = argv[i] + 13;
            g_checkpoints = argv + i + 1;
            g_ncheckpoints = argc - i - 1;
        }
        else if (!strcmp(argv[i], "--pace"))
            g_pace = TRUE;
    }

    // Mirror the win32 port defaults (wconfig.cpp InitDefaults) that the
    // published Snes9x 1.43 v9 TAS ran with; GUI-only fields omitted.
    memset(&Settings, 0, sizeof(Settings));
    Settings.SoundSync = FALSE;
    Settings.InterpolatedSound = TRUE;
    Settings.SoundEnvelopeHeightReading = TRUE;
    Settings.DisableSoundEcho = FALSE;
    Settings.DisableMasterVolume = FALSE;
    Settings.Mute = TRUE;
    Settings.SoundSkipMethod = 0;
    Settings.SoundPlaybackRate = 6; // 32000 Hz, win32 default
    Settings.SixteenBitSound = TRUE;
    Settings.Stereo = TRUE;
    Settings.AltSampleDecode = FALSE;
    Settings.ReverseStereo = FALSE;
    Settings.SoundBufferSize = 4;
    Settings.DisableSampleCaching = TRUE;
    Settings.InitFastROMSetting = TRUE;
    Settings.CyclesPercentage = 100;
    Settings.Shutdown = TRUE;
    Settings.ShutdownMaster = TRUE;
    Settings.NextAPUEnabled = Settings.APUEnabled = TRUE;
    Settings.PAL = FALSE;
    Settings.FrameTimePAL = 20000;
    Settings.FrameTimeNTSC = 16667;
    Settings.FrameTime = Settings.FrameTimeNTSC;
    Settings.H_Max = SNES_CYCLES_PER_SCANLINE;
    Settings.HBlankStart = (256 * Settings.H_Max) / SNES_HCOUNTER_MAX;
    Settings.SkipFrames = AUTO_FRAMERATE;
    Settings.MouseMaster = FALSE;
    Settings.SuperScopeMaster = FALSE;
    Settings.MultiPlayer5Master = FALSE;
    Settings.JoystickEnabled = FALSE;
    Settings.Transparency = TRUE;
    Settings.SupportHiRes = TRUE;
    Settings.AutoSaveDelay = 15;
    Settings.ApplyCheats = TRUE;
    Settings.TurboMode = FALSE;
    Settings.AutoMaxSkipFrames = 1;
    Settings.SampleCatchup = FALSE;
    Settings.UpAndDown = FALSE;

    if (!Memory.Init() || !S9xInitAPU())
        fail("out of memory");
    // Allocates GFX.Screen/SubScreen/ZBuffer: the renderer writes there even
    // headless (S9xUpdateScreen clears the screen each frame).
    S9xInitDisplay(0, NULL);
#ifdef GFX_MULTI_FORMAT
    // Same as the unix port: pick the pixel format that fills in
    // GFX.BuildPixel (BUILD_PIXEL goes through this pointer).
    S9xSetRenderPixelFormat (RGB565);
#endif
    S9xInitSound(Settings.SoundPlaybackRate, Settings.Stereo,
                 Settings.SoundBufferSize);
    S9xSetSoundMute(TRUE);

    if (!Memory.LoadROM((char*) rom_path))
        fail("cannot load ROM");

    if (!boot)
    {
        struct MovieInfo info;
        if (S9xMovieGetInfo(movie_path, &info) != SUCCESS)
            fail("cannot read movie");
        // Same negotiation as WinMoviePlay: honour the movie's sync flags.
        uint8 sync_flags = info.SyncFlags;
        if (sync_flags & MOVIE_SYNC_DATA_EXISTS)
        {
            if (Settings.SoundSync)
                sync_flags |= MOVIE_SYNC_SYNCSOUND;
            else
                sync_flags &= ~MOVIE_SYNC_SYNCSOUND;
        }
        if (S9xMovieOpen(movie_path, TRUE, sync_flags, info.SyncFlags2) != SUCCESS)
            fail("cannot open movie");
    }
    // Tile caches and the reduced buffers; without it only the backdrop is
    // drawn (the movie's embedded savestate is not enough to set these up).
    if (!S9xGraphicsInit())
        fail("cannot init graphics");

    dsy = fopen(dsy_path, "wb");
    if (!dsy)
        fail("cannot write capture file");
    fwrite("DRP1", 1, 4, dsy);

    S9xMovieFrameHook = movie_frame_hook;
    // Watch mode (--frames-dir) replays the whole film; dumps stop at g_last.
    while (last_written < g_last || (!boot && g_frames_dir && !S9xMovieFinished()))
        S9xMainLoop();
    if (fclose(dsy) != 0)
        fail("capture write failed");
    return 0;
}
