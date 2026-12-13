// Headless Ymir run that writes the hardware access trace in the same 20-byte record format as the patched Yabause
// (YB_HWTRACE) and the deepeel core (DP_SATURN_HWTRACE): {frame, pc, addr, value, info = write | width << 8 | cpu << 16}.
// Needs the bus probe patch in ymir-core (sys/bus.hpp, g_busProbe).  Usage: ymir_hwtrace BIOS DISC.mds FRAMES OUT.hw [OUT.dsy]
#include <ymir/core/types.hpp>
#include <ymir/debug/cdblock_tracer_base.hpp>
#include <ymir/debug/sh2_tracer_base.hpp>
#include <ymir/media/loader/loader.hpp>
#include <ymir/sys/bus.hpp>
#include <ymir/sys/saturn.hpp>

extern "C" {
#include "core/desync.h"
}

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <vector>

using namespace ymir;

static FILE *g_out;
static uint32 g_frame, g_pc, g_cpu;

// "irqlog" domain (master SH-2 interrupts), same layout as the deepeel core: {clock u32 (0 here), interrupted pc u32, vector u16,
// source u8, cpu u8, level u8}; ring of 256 right-aligned, header = total.  Compare with `desync log --domain irqlog --ignore-word 0
// --ignore-word 1 --ignore-word 5` (clock and source numbering differ between cores).
static uint8 g_irq[256][16];
static uint32 g_irq_total;
static uint32 g_count_pc = 0, g_count = 0;   // YMIR_COUNT_PC=HEX: executions of this PC per frame (master), printed on stderr
struct PcTracer final : debug::ISH2Tracer {
    uint32 cpu;
    uint32 handoff_pc = 0;
    std::function<void(uint32)> handoff;
    explicit PcTracer(uint32 c) : cpu(c) {}
    void ExecuteInstruction(uint32 pc, uint16, bool) override {
        g_pc = pc;
        g_cpu = cpu;
        if (g_count_pc && !cpu && (pc & 0x1fffffffu) == g_count_pc) g_count++;
        if (handoff_pc && (pc & 0x1fffffffu) == handoff_pc) {
            handoff_pc = 0;
            handoff(pc);
        }
    }
    void Interrupt(uint8 vec, uint8 level, sh2::InterruptSource, uint32 pc) override {
        if (cpu) return;
        uint8 *e = g_irq[g_irq_total++ & 255u];
        memset(e, 0, 16);
        for (int i = 0; i < 4; i++) e[4 + i] = (uint8)(pc >> (8 * i));
        e[8] = vec; e[12] = level;
    }
};
static void export_irq(uint8 *o) {
    const uint32 n = g_irq_total < 256 ? g_irq_total : 256;
    memset(o, 0, 4112);
    for (int i = 0; i < 4; i++) o[i] = (uint8)(g_irq_total >> (8 * i));
    for (uint32 k = 0; k < n; k++) memcpy(o + 16 + (256 - n + k) * 16, g_irq[(g_irq_total - n + k) & 255u], 16);
}

// "cdlog" domain, same layout as the Yabause patch and the deepeel core: {u32 total, HIRQ, mask, CR1..CR4}, then a ring of 32
// entries {command CR1..CR4, response CR1..CR4}.  Periodic status polls (00, 50, 51) are not logged, like the other two.
struct CdLogTracer final : debug::ICDBlockTracer {
    uint16 cmd[4] = {}, ring[256][8] = {};
    uint32 total = 0;
    void ProcessCommand(uint16 a, uint16 b, uint16 c, uint16 d) override { cmd[0] = a; cmd[1] = b; cmd[2] = c; cmd[3] = d; }
    void ProcessCommandResponse(uint16 a, uint16 b, uint16 c, uint16 d) override {
        const unsigned op = cmd[0] >> 8;
        if (getenv("YMIR_CD_ALL") && (g_frame % 100 == 0 || op != 0)) fprintf(stderr, "f%u %04x %04x %04x %04x -> %04x %04x %04x %04x\n", g_frame, cmd[0], cmd[1], cmd[2], cmd[3], a, b, c, d);
        if (op == 0x00 || op == 0x50 || op == 0x51) return;
        memmove(ring[0], ring[1], sizeof ring - sizeof ring[0]);
        for (int i = 0; i < 4; i++) ring[255][i] = cmd[i];
        ring[255][4] = a; ring[255][5] = b; ring[255][6] = c; ring[255][7] = d;
        total++;
    }
    void Export(Saturn &s, uint8 *o) const {
        memset(o, 0, 4112);
        for (int k = 0; k < 4; k++) o[k] = (uint8)(total >> (8 * k));
        const uint16 now[6] = {s.mainBus.Peek<uint16>(0x25890008), s.mainBus.Peek<uint16>(0x2589000C), s.mainBus.Peek<uint16>(0x25890018),
                               s.mainBus.Peek<uint16>(0x2589001C), s.mainBus.Peek<uint16>(0x25890020), s.mainBus.Peek<uint16>(0x25890024)};
        for (int k = 0; k < 6; k++) { o[4 + 2 * k] = (uint8)now[k]; o[5 + 2 * k] = (uint8)(now[k] >> 8); }
        for (int e = 0; e < 256; e++) for (int w = 0; w < 8; w++) { o[16 + e * 16 + w * 2] = (uint8)ring[e][w]; o[17 + e * 16 + w * 2] = (uint8)(ring[e][w] >> 8); }
    }
};

// Same register regions as deepeel's hw_region (physical addresses).
static bool region(uint32 a) {
    return (a >= 0x00100000u && a < 0x00180000u) || (a >= 0x01000000u && a < 0x02000000u) || (a >= 0x05800000u && a < 0x05900000u) ||
           (a >= 0x05b00000u && a < 0x05c00000u) || (a >= 0x05d00000u && a < 0x05d00020u) || (a >= 0x05f80000u && a < 0x05fc0000u) ||
           (a >= 0x05fe0000u && a < 0x05ff0000u);
}

static void probe(int write, uint32 addr, unsigned width, uint32 value) {
    if (!region(addr)) return;
    const uint32 rec[5] = {g_frame, g_pc, addr, value, (uint32)write | width << 8 | g_cpu << 16};
    fwrite(rec, 4, 5, g_out);
}

// Pad input: YMIR_PAD=FILE holds 2 bytes per frame (little endian), deepeel's Saturn pad mask:
// 1 Up, 2 Down, 4 Left, 8 Right, 0x10 A, 0x20 B, 0x40 C, 0x80 Start, 0x100 X, 0x200 Y, 0x400 Z, 0x800 L, 0x1000 R.
static uint16_t g_pad_mask = 0;
static void pad_report(ymir::peripheral::PeripheralReport &r, void *) {
    if (r.type != ymir::peripheral::PeripheralType::ControlPad) return;
    using B = ymir::peripheral::Button;
    static const struct { uint16_t bit; B button; } map[] = {
        {1, B::Up}, {2, B::Down}, {4, B::Left}, {8, B::Right}, {0x10, B::A}, {0x20, B::B}, {0x40, B::C},
        {0x80, B::Start}, {0x100, B::X}, {0x200, B::Y}, {0x400, B::Z}, {0x800, B::L}, {0x1000, B::R} };
    uint16_t released = static_cast<uint16_t>(B::All);   // 1 = released, 0 = pressed
    for (const auto &m : map) if (g_pad_mask & m.bit) released &= static_cast<uint16_t>(~static_cast<uint16_t>(m.button));
    r.report.controlPad.buttons = static_cast<B>(released);
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s BIOS DISC.mds FRAMES OUT.hw [OUT.dsy]\n", argv[0]); return 2; }
    uint32 handoff_pc = 0;
    if (const char *arg = getenv("YMIR_HANDOFF_PC")) {
        char *end;
        const unsigned long pc = strtoul(arg, &end, 16);
        if (argc < 6 || end == arg || *end || !pc || pc > 0x1fffffffu) {
            fprintf(stderr, "YMIR_HANDOFF_PC requires a physical hexadecimal PC and OUT.dsy\n");
            return 2;
        }
        handoff_pc = static_cast<uint32>(pc);
    }
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<uint8> bios((std::istreambuf_iterator<char>(f)), {});
    if (bios.size() != sys::kIPLSize) { fprintf(stderr, "BIOS must be %zu bytes\n", (size_t)sys::kIPLSize); return 1; }
    static Saturn saturn;
    saturn.LoadIPL(std::span<uint8, sys::kIPLSize>(bios.data(), sys::kIPLSize));
    media::Disc disc{};
    if (!media::LoadDisc(argv[2], disc, false, [](media::MessageType, std::string m) { fprintf(stderr, "%s\n", m.c_str()); })) { fprintf(stderr, "disc load failed\n"); return 1; }
    saturn.configuration.rtc.mode = core::config::rtc::Mode::Virtual;
    {   // a fresh SMPC has no saved settings: the BIOS would wait in its language / clock screen
        smpc::PersistentSMPCData settings{};
        settings.STE = true;
        saturn.SMPC.LoadPersistentData(settings);
    }
    saturn.Reset(true);
    saturn.LoadDisc(std::move(disc));
    if (const char *area = getenv("YMIR_AREA")) {
        char *end = nullptr;
        const long value = strtol(area, &end, 0);
        if (end == area || *end || value < 1 || value > 15) return 2;
        saturn.SMPC.SetAreaCode(static_cast<uint8>(value));
    }
    FILE *pad_file = getenv("YMIR_PAD") ? fopen(getenv("YMIR_PAD"), "rb") : nullptr;
    if (getenv("YMIR_PAD") && !pad_file) { perror(getenv("YMIR_PAD")); return 1; }
    auto &port = saturn.SMPC.GetPeripheralPort1();
    port.SetPeripheralReportCallback(ymir::peripheral::CBPeripheralReport{nullptr, pad_report});
    port.ConnectControlPad();   // after the reset: the drive reports the new disc to the BIOS like a closed tray
    saturn.SMPC.GetRTC().SetDateTime({1993, 12, 31, 5, 23, 59, 59});
    fprintf(stderr, "tray open: %d\n", (int)saturn.IsTrayOpen());
    // Video-only runs skip the expensive bus trace.
    if (const char *first = getenv("YMIR_PPM_FROM")) {
        const int start = atoi(first), frames = atoi(argv[3]);
        const char *stride = getenv("YMIR_PPM_STEP");
        const int step = stride ? atoi(stride) : 1;
        if (step < 1) return 2;
        if (start < 0 || start >= frames || argc != 5 || handoff_pc) return 2;
        struct Capture {
            int first;
            int step;
            bool failed;
            std::vector<uint8> rgb;
        };
        static Capture capture{start, step, false, {}};
        saturn.VDP.SetSoftwareRenderCallback({nullptr, [](uint32 *fb, uint32 w, uint32 h, void *) {
            if (g_frame < (uint32)capture.first || capture.failed) return;
            if ((g_frame - capture.first) % capture.step) return;
            char path[40];
            snprintf(path, sizeof(path), "ym%04u.ppm", g_frame);
            FILE *file = fopen(path, "wb");
            if (!file) { perror(path); capture.failed = true; return; }
            capture.rgb.resize(3 * w * h);
            for (size_t i = 0; i < w * h; ++i) {
                for (unsigned c = 0; c < 3; ++c)
                    capture.rgb[3*i+c] = (uint8)(fb[i] >> (8*c));
            }
            capture.failed = fprintf(file, "P6\n%u %u\n255\n", w, h) < 0 ||
                fwrite(capture.rgb.data(), 1, capture.rgb.size(), file) != capture.rgb.size();
            if (fclose(file)) capture.failed = true;
        }});
        const bool vdp2log = getenv("YMIR_VDP2LOG") != nullptr;   // per-frame TVMD/BGON/CHCTLA words, big-endian words at 05f80000
        for (int i = 0; i < frames && !capture.failed; ++i) {
            g_frame = (uint32)i;
            uint8 b[2];
            g_pad_mask = pad_file && fread(b, 1, 2, pad_file) == 2 ? b[0] | b[1] << 8 : 0;
            saturn.RunFrame();
            if (vdp2log) {
                const auto word = [&](uint32 addr) {
                    return (uint32)saturn.mainBus.Peek<uint8>(addr) << 8 | saturn.mainBus.Peek<uint8>(addr + 1);
                };
                fprintf(stderr, "vdp2 frame=%u tvmd=%04x bgon=%04x chctla=%04x bmpna=%04x\n",
                        (unsigned)(i + 1), (unsigned)word(0x05f80000u), (unsigned)word(0x05f80020u),
                        (unsigned)word(0x05f80028u), (unsigned)word(0x05f80030u));
            }
            if (const char *dump = getenv("YMIR_CRAM_DUMP")) {
                const char *from = getenv("YMIR_CRAM_FROM"), *to = getenv("YMIR_CRAM_TO");
                const int lo = from ? atoi(from) : 0, hi = to ? atoi(to) : 0x7fffffff;
                if (i + 1 >= lo && i + 1 <= hi) {
                    char path[4096];
                    snprintf(path, sizeof path, "%s%04u.bin", dump, (unsigned)(i + 1));
                    FILE *cram = fopen(path, "wb");
                    if (cram) {
                        for (uint32 off = 0; off < 0x1000u; ++off) fputc((int)saturn.mainBus.Peek<uint8>(0x05f00000u + off), cram);
                        fclose(cram);
                    }
                }
            }
            if (const char *dump = getenv("YMIR_VRAM_DUMP")) {
                const char *from = getenv("YMIR_CRAM_FROM"), *to = getenv("YMIR_CRAM_TO");
                const int lo = from ? atoi(from) : 0, hi = to ? atoi(to) : 0x7fffffff;
                if (i + 1 >= lo && i + 1 <= hi) {
                    char path[4096];
                    snprintf(path, sizeof path, "%s%04u.bin", dump, (unsigned)(i + 1));
                    FILE *vram = fopen(path, "wb");
                    if (vram) {
                        for (uint32 off = 0; off < 0x80000u; ++off) fputc((int)saturn.mainBus.Peek<uint8>(0x05e00000u + off), vram);
                        fclose(vram);
                    }
                }
            }
        }
        if (pad_file) fclose(pad_file);
        return capture.failed ? 1 : 0;
    }
    if (const char *c = getenv("YMIR_COUNT_PC")) g_count_pc = (uint32)strtoul(c, nullptr, 16);
    PcTracer master(0), slave(1);
    saturn.masterSH2.UseTracer(&master);
    saturn.slaveSH2.UseTracer(&slave);
    CdLogTracer cdlog;
    saturn.CDBlock.UseTracer(&cdlog);
    saturn.EnableDebugTracing(true);
    g_out = fopen(argv[4], "wb");
    sys::g_busProbe = probe;
    const int frames = atoi(argv[3]);
    DpDsyWriter out{};
    if (!g_out || (argc > 5 && !dp_dsy_open_ex(&out, argv[5], handoff_pc != 0,
                                               handoff_pc ? 30 : dp_dsy_env_interval()))) {
        fprintf(stderr, "cannot open capture output\n");
        if (g_out) fclose(g_out);
        return 1;
    }
    const char *names[] = {"wram", "lram", "vram", "cram", "cdlog", "irqlog", "sound", "scsp", "vdp1reg", "vdp2reg", "vdp1", "sh2", "sh2s"};
    constexpr uint32 bases[] = {0x06000000, 0x00200000, 0x05e00000, 0x05f00000, 0, 0, 0x05a00000, 0x05b00000, 0x05d00000, 0x05f80000, 0x05c00000, 0, 0};
    constexpr uint32 sizes[] = {0x100000, 0x100000, 0x80000, 0x1000, 4112, 4112, 0x80000, 0x1000, 0x20, 0x200, 0x80000, 0x60, 0x60};
    constexpr size_t NDOM = 13;
    std::array<std::vector<uint8>, NDOM> domains;
    const uint8 *data[NDOM];
    if (out.f) {
        for (size_t j = 0; j < domains.size(); ++j) {
            domains[j].resize(sizes[j]);
            data[j] = domains[j].data();
        }
    }

    const auto capture = [&](uint32 frame, uint32 master_pc) {
        for (size_t j = 0; j < NDOM; ++j) {
            if (j == 4 || j == 5 || j >= 11) continue;
            for (uint32 offset = 0; offset < sizes[j]; ++offset) {
                domains[j][offset] = saturn.mainBus.Peek<uint8>(bases[j] + offset);
            }
        }
        cdlog.Export(saturn, domains[4].data());
        export_irq(domains[5].data());
        for (int k = 0; k < 2; k++) {   // master and slave registers, big endian words: r0-r15 pc pr sr gbr vbr mach macl (the core's layout)
            auto &p = (k ? saturn.slaveSH2 : saturn.masterSH2).GetProbe();
            uint32 w[24] = {};
            for (int r = 0; r < 16; r++) w[r] = p.R(r);
            w[16] = p.PC(); w[17] = p.PR(); w[18] = p.SR().u32; w[19] = p.GBR(); w[20] = p.VBR(); w[21] = p.MAC().H; w[22] = p.MAC().L;
            if (k == 0 && master_pc) w[16] = master_pc;
            uint8 *o = domains[11 + k].data();
            for (int i = 0; i < 24; i++) for (int b = 0; b < 4; b++) o[i * 4 + b] = (uint8)(w[i] >> (24 - 8 * b));
        }
        return dp_dsy_frame(&out, frame, domains.size(), names, data, sizes) != 0;
    };
    bool ok = true, reached = false;
    master.handoff_pc = handoff_pc;
    master.handoff = [&](uint32 pc) {
        reached = true;
        ok = capture(1, pc);
        fprintf(stderr, "Ymir handoff PC=%08x frame=%u\n", pc, g_frame);
    };
    const bool after = getenv("YMIR_AFTER") != nullptr;   // keep capturing a frame after the hand-off snapshot (frame 2, 3, ...)
    int after_n = 1;
    for (int i = 0; ok && (!reached || after) && i < frames; i++) {
        g_frame = (uint32)i;
        if (pad_file) { uint8_t b[2] = {0, 0}; g_pad_mask = fread(b, 1, 2, pad_file) == 2 ? (uint16_t)(b[0] | b[1] << 8) : 0; }
        saturn.RunFrame();
        if (g_count_pc) { fprintf(stderr, "pccount %d %u\n", i + 1, g_count); g_count = 0; }
        if (out.f && !handoff_pc) ok = capture((uint32)i + 1, 0);
        else if (out.f && after && reached) ok = capture((uint32)++after_n, 0);
    }
    if (handoff_pc && !reached) {
        fprintf(stderr, "Ymir did not reach handoff PC=%08x\n", handoff_pc);
        ok = false;
    }
    if (out.f) dp_dsy_close(&out);
    fclose(g_out);
    return ok ? 0 : 1;
}
