// Headless Ymir run that writes the hardware access trace in the same 20-byte record format as the patched Yabause
// (YB_HWTRACE) and the deepeel core (DP_SATURN_HWTRACE): {frame, pc, addr, value, info = write | width << 8 | cpu << 16}.
// Needs the bus probe patch in ymir-core (sys/bus.hpp, g_busProbe).  Usage: ymir_hwtrace BIOS DISC.mds FRAMES OUT.hw [OUT.dsy]
#include <ymir/core/types.hpp>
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
#include <fstream>
#include <iterator>
#include <vector>

using namespace ymir;

static FILE *g_out;
static uint32 g_frame, g_pc, g_cpu;

struct PcTracer final : debug::ISH2Tracer {
    uint32 cpu;
    explicit PcTracer(uint32 c) : cpu(c) {}
    void ExecuteInstruction(uint32 pc, uint16, bool) override { g_pc = pc; g_cpu = cpu; }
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

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s BIOS DISC.mds FRAMES OUT.hw [OUT.dsy]\n", argv[0]); return 2; }
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<uint8> bios((std::istreambuf_iterator<char>(f)), {});
    if (bios.size() != sys::kIPLSize) { fprintf(stderr, "BIOS must be %zu bytes\n", (size_t)sys::kIPLSize); return 1; }
    static Saturn saturn;
    saturn.LoadIPL(std::span<uint8, sys::kIPLSize>(bios.data(), sys::kIPLSize));
    media::Disc disc{};
    if (!media::LoadDisc(argv[2], disc, false, [](media::MessageType, std::string m) { fprintf(stderr, "%s\n", m.c_str()); })) { fprintf(stderr, "disc load failed\n"); return 1; }
    saturn.LoadDisc(std::move(disc));
    saturn.configuration.rtc.mode = core::config::rtc::Mode::Virtual;
    saturn.Reset(true);
    saturn.SMPC.GetRTC().SetDateTime({1993, 12, 31, 5, 23, 59, 59});
    PcTracer master(0), slave(1);
    saturn.masterSH2.UseTracer(&master);
    saturn.slaveSH2.UseTracer(&slave);
    saturn.EnableDebugTracing(true);
    g_out = fopen(argv[4], "wb");
    sys::g_busProbe = probe;
    const int frames = atoi(argv[3]);
    DpDsyWriter out{};
    if (!g_out || (argc > 5 && !dp_dsy_open_ex(&out, argv[5], 0, dp_dsy_env_interval()))) {
        fprintf(stderr, "cannot open capture output\n");
        if (g_out) fclose(g_out);
        return 1;
    }
    const char *names[] = {"wram", "lram", "vram", "cram"};
    constexpr uint32 bases[] = {0x06000000, 0x00200000, 0x05e00000, 0x05f00000};
    constexpr uint32 sizes[] = {0x100000, 0x100000, 0x80000, 0x1000};
    std::array<std::vector<uint8>, 4> domains;
    const uint8 *data[4];
    if (out.f) {
        for (size_t j = 0; j < domains.size(); ++j) {
            domains[j].resize(sizes[j]);
            data[j] = domains[j].data();
        }
    }

    bool ok = true;
    for (int i = 0; ok && i < frames; i++) {
        g_frame = (uint32)i;
        saturn.RunFrame();
        if (!out.f) continue;
        for (size_t j = 0; j < domains.size(); ++j) {
            for (uint32 offset = 0; offset < sizes[j]; ++offset) {
                domains[j][offset] = saturn.mainBus.Peek<uint8>(bases[j] + offset);
            }
        }
        ok = dp_dsy_frame(&out, (uint32)i + 1, domains.size(), names, data, sizes);
    }
    if (out.f) dp_dsy_close(&out);
    fclose(g_out);
    return ok ? 0 : 1;
}
