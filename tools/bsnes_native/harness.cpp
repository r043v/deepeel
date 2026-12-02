// Native bsnes v085 (lsnes patchset, "compatibility" profile) replay of an lsnes input log,
// without lsnes. Reference source for `deepeel desync`: DSY2 state capture plus a timing TSV
// in the same format as the m0boy side (CPU instructions, bus accesses down to the cycle).
//
// usage: harness ROM input.txt out.dsy FROM TO [options]
//   --domains wram,vram,aram,oam,cgram   captured domains (default: all five)
//   --timing FILE      timing TSV (frame line unit cpu_clock apu pc op a x y sp out0-3 state)
//   --from-t N --to-t M  frames traced in the TSV (default FROM..TO)
//   --watch A,B,..     also log read/write rows for these 24-bit bus addresses
//   --bus-all          log every CPU bus access (cycle level); rows "read"/"write"
//   --bus-only         with --watch/--bus-all: omit the per-instruction "cpu" rows
//   --line-trace FILE  per-scanline dma_counter / DRAM refresh trace of the core (L/R rows)
//   --save-state N:FILE  serialize the machine after frame N (repeatable)
//   --load-state N:FILE  resume from a state saved after frame N (the input log is skipped up to N)
//   --altpoll          cpu.alt_poll_timings
#include <snes/snes.hpp>
#include "ui-libsnes/libsnes.hpp"
#include <vector>
#include <string>
#include <set>
#include <map>
namespace SNES {
extern FILE* dp_trace_fp; extern unsigned dp_trace_frame;
extern void (*dp_bus_hook)(unsigned addr, unsigned data, bool write);
}

static bool g_buttons[12];
static bool g_video_done;
static FILE* g_scr; static unsigned g_scr_w, g_scr_h, g_scr_every = 1; static std::vector<uint32_t> g_scr_px;
static unsigned long g_cycles, g_target;
static int16_t input_state(bool port, unsigned device, unsigned index, unsigned id) {
    if(port || device != SNES_DEVICE_JOYPAD || index != 0 || id > 11) return 0;
    return g_buttons[id];
}
struct MyIface : SNES::Interface {
    nall::string path(SNES::Cartridge::Slot, const nall::string& hint) { return nall::string("/nonexistent/", hint); }
    void videoRefresh(const uint32_t* data, bool hires, bool interlace, bool overscan) {
        g_video_done = true;
        if(!g_scr) return;   // DEEPEEL_SCREEN_OUT: keep the picture as 0x00RRGGBB (the libsnes palette: luma 0-15 << 15, r << 10, g << 5, b), 9 front-porch lines skipped
        unsigned w = hires ? 512 : 256, h = (overscan ? 239 : 224) << (interlace ? 1 : 0), pitch = 1024 >> interlace;
        g_scr_w = w; g_scr_h = h; g_scr_px.resize((size_t)w * h);
        const uint32_t* d = data + 9 * 1024;
        for(unsigned y = 0; y < h; y++) for(unsigned x = 0; x < w; x++) {
            uint32_t v = d[y * pitch + x]; double l = ((v >> 15) & 15) / 15.0;
            unsigned r = (unsigned)(l * ((v >> 10) & 31) + 0.5), g = (unsigned)(l * ((v >> 5) & 31) + 0.5), b = (unsigned)(l * (v & 31) + 0.5);
            g_scr_px[y * w + x] = ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
        }
    }
    void audioSample(int16_t, int16_t) {}
    int16_t inputPoll(bool port, SNES::Input::Device device, unsigned index, unsigned id) {
        return input_state(port, (unsigned)device, index, id);
    }
    time_t currentTime() { return 1000000000; }
    time_t randomSeed() { return 1000000000; }
};
static MyIface g_iface;
static bool delay_fn() {
    if(g_cycles == g_target || g_video_done) return true;
    g_cycles++;
    return false;
}

static FILE* g_tsv; static unsigned g_tsv_from, g_tsv_to, g_frame;
static bool g_cpu_rows = true, g_bus_all;
static std::set<unsigned> g_watch;
static bool tracing() { return g_tsv && g_frame >= g_tsv_from && g_frame <= g_tsv_to; }
static bool trace_fn() {
    if(g_cpu_rows && tracing()) {
        const auto& r = SNES::cpu.regs;
        fprintf(g_tsv, "%u\t%u\tcpu\t%u\t-1\t%06x\t-1\t%x\t%x\t%x\t%x\t-\t-\t-\t-\t\n", g_frame,
                (unsigned)SNES::cpu.vcounter(), (unsigned)SNES::cpu.hcounter(), (unsigned)r.pc.d,
                (unsigned)r.a.w, (unsigned)r.x.w, (unsigned)r.y.w, (unsigned)r.s.w);
    }
    return false;
}
static void bus_fn(unsigned addr, unsigned data, bool write) {
    if(!tracing() || (!g_bus_all && !g_watch.count(addr & 0xffffff))) return;
    fprintf(g_tsv, "%u\t%u\t%s\t%u\t0\t%06x\t-1\t%x\t0\t0\t0\t-\t-\t-\t-\t\n", g_frame,
            (unsigned)SNES::cpu.vcounter(), write ? "write" : "read", (unsigned)SNES::cpu.hcounter(),
            addr & 0xffffff, data & 0xff);
}
static void run_frame_checked() {
again:
    snes_run();
    if(SNES::scheduler.exit_reason() == SNES::Scheduler::ExitReason::DebuggerEvent &&
       SNES::debugger.break_event == SNES::Debugger::BreakEvent::BreakpointHit) goto again;
}
static void put_domain(FILE* out, const char* name, unsigned id) {
    uint32_t size = snes_get_memory_size(id);
    uint8_t* data = snes_get_memory_data(id);
    uint8_t nl = (uint8_t)strlen(name);
    fwrite(&nl, 1, 1, out); fwrite(name, 1, nl, out); fwrite(&size, 4, 1, out); fwrite(data, 1, size, out);
}

int main(int argc, char** argv) {
    if(argc < 6) { fprintf(stderr, "usage: harness ROM input.txt out.dsy FROM TO [options]\n"); return 2; }
    unsigned from = atoi(argv[4]), to = atoi(argv[5]);
    g_tsv_from = from; g_tsv_to = to;
    if(const char* so = getenv("DEEPEEL_SCREEN_OUT")) if(*so && (g_scr = fopen(so, "wb"))) { fwrite("DSC1", 1, 4, g_scr); const char* e = getenv("DEEPEEL_SCREEN_EVERY"); if(e && atoi(e) > 0) g_scr_every = atoi(e); }
    std::vector<std::pair<std::string, unsigned>> domains;
    std::map<unsigned, std::string> saves; unsigned load_frame = 0; const char* load_file = 0;
    const char* timing = 0; const char* line_trace = 0; bool bus_only = false, altpoll = false;
    std::string dom = "wram,vram,aram,oam,cgram";
    for(int i = 6; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> const char* { if(i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", a.c_str()); exit(2); } return argv[++i]; };
        if(a == "--domains") dom = val();
        else if(a == "--timing") timing = val();
        else if(a == "--from-t") g_tsv_from = atoi(val());
        else if(a == "--to-t") g_tsv_to = atoi(val());
        else if(a == "--watch") { std::string l = val(); size_t p = 0; while(p < l.size()) { size_t e = l.find(',', p); if(e == std::string::npos) e = l.size(); g_watch.insert(strtoul(l.substr(p, e - p).c_str(), 0, 0)); p = e + 1; } }
        else if(a == "--bus-all") g_bus_all = true;
        else if(a == "--bus-only") bus_only = true;
        else if(a == "--line-trace") line_trace = val();
        else if(a == "--save-state" || a == "--load-state") {
            std::string v = val(); size_t c = v.find(':');
            if(c == std::string::npos) { fprintf(stderr, "%s wants N:FILE\n", a.c_str()); return 2; }
            unsigned n = atoi(v.c_str());
            if(a == "--save-state") saves[n] = v.substr(c + 1);
            else { load_frame = n; static std::string keep; keep = v.substr(c + 1); load_file = keep.c_str(); }
        }
        else if(a == "--altpoll") altpoll = true;
        else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    for(size_t p = 0; p < dom.size();) {
        size_t e = dom.find(',', p); if(e == std::string::npos) e = dom.size();
        std::string n = dom.substr(p, e - p); p = e + 1;
        unsigned id = n == "wram" ? SNES_MEMORY_WRAM : n == "aram" ? SNES_MEMORY_APURAM : n == "vram" ? SNES_MEMORY_VRAM :
                      n == "oam" ? SNES_MEMORY_OAM : n == "cgram" ? SNES_MEMORY_CGRAM : 0xffffffffu;
        if(id == 0xffffffffu) { fprintf(stderr, "unknown domain %s (scpu_regs is not exposed by libsnes)\n", n.c_str()); return 2; }
        domains.push_back({n, id});
    }
    g_cpu_rows = !bus_only;

    FILE* rf = fopen(argv[1], "rb"); if(!rf) { perror(argv[1]); return 2; }
    std::vector<uint8_t> rom; { uint8_t b[65536]; size_t n; while((n = fread(b, 1, sizeof b, rf)) > 0) rom.insert(rom.end(), b, b + n); fclose(rf); }
    if(rom.size() % 1024 == 512) rom.erase(rom.begin(), rom.begin() + 512);   // headerless copy

    SNES::interface = &g_iface;
    snes_init();
    SNES::config.random = false;                    // lsnes "radominit" = 0
    SNES::config.expansion_port = SNES::System::ExpansionPortDevice::None;
    SNES::config.cpu.alt_poll_timings = altpoll;
    snes_set_controller_port_device(false, SNES_DEVICE_JOYPAD);
    snes_set_controller_port_device(true, SNES_DEVICE_NONE);
    if(!snes_load_cartridge_normal(0, rom.data(), rom.size())) { fprintf(stderr, "load failed\n"); return 2; }

    FILE* out = fopen(argv[3], "wb"); if(!out) { perror(argv[3]); return 2; }
    fwrite("DSY2", 1, 4, out);
    FILE* inp = fopen(argv[2], "r"); if(!inp) { perror(argv[2]); return 2; }
    FILE* lfp = line_trace ? fopen(line_trace, "w") : 0;
    if(timing) {
        g_tsv = fopen(timing, "w"); if(!g_tsv) { perror(timing); return 2; }
        fprintf(g_tsv, "frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
        if(g_bus_all || !g_watch.empty()) SNES::dp_bus_hook = bus_fn;
    }
    char line[256];
    unsigned frame = 0;
    bool loaded = false;
    while(fgets(line, sizeof line, inp)) {
        if(line[0] == '.') continue;                // extra subframe: not modelled
        frame++;
        if(load_file && frame <= load_frame) {      // resume: skip the inputs the state already consumed
            if(frame < load_frame) continue;
            FILE* sf = fopen(load_file, "rb"); if(!sf) { perror(load_file); return 2; }
            std::vector<uint8_t> sb; { uint8_t b[65536]; size_t n; while((n = fread(b, 1, sizeof b, sf)) > 0) sb.insert(sb.end(), b, b + n); fclose(sf); }
            if(sb.size() != snes_serialize_size() || !snes_unserialize(sb.data(), (unsigned)sb.size())) { fprintf(stderr, "%s: not a state of this core\n", load_file); return 2; }
            loaded = true; continue;
        }
        if(frame > to) break;
        SNES::dp_trace_frame = frame; g_frame = frame;
        SNES::dp_trace_fp = lfp && frame >= g_tsv_from && frame <= g_tsv_to ? lfp : 0;
        bool reset = line[1] == 'R';
        unsigned hi = 0, lo = 0;
        sscanf(line + 2, "%u %u", &hi, &lo);
        const char* bar = strchr(line, '|');
        for(int i = 0; i < 12; i++) g_buttons[i] = bar && bar[1 + i] != '.';
        bool forced = false;
        if(reset) {
            unsigned long delay = 10000ul * hi + lo;
            if(delay > 0) {
                g_video_done = false; g_cycles = 0; g_target = delay;
                SNES::cpu.step_event = delay_fn;
                run_frame_checked();
                SNES::cpu.step_event = nall::function<bool()>();
                SNES::system.reset();
                forced = g_video_done;
            } else SNES::system.reset();
        }
        if(!forced) { SNES::cpu.step_event = g_tsv ? trace_fn : nall::function<bool()>(); run_frame_checked(); SNES::cpu.step_event = nall::function<bool()>(); }
        { auto it = saves.find(frame); if(it != saves.end()) {
            std::vector<uint8_t> sb(snes_serialize_size());
            FILE* sf = snes_serialize(sb.data(), (unsigned)sb.size()) ? fopen(it->second.c_str(), "wb") : 0;
            if(!sf) { fprintf(stderr, "cannot save state to %s\n", it->second.c_str()); return 2; }
            fwrite(sb.data(), 1, sb.size(), sf); fclose(sf);
        } }
        if(g_scr && frame >= from && frame % g_scr_every == 0 && !g_scr_px.empty()) {   // DSC1 record (src/core/screencmp.h): RGB565
            uint8_t hd[8] = { (uint8_t)frame, (uint8_t)(frame >> 8), (uint8_t)(frame >> 16), (uint8_t)(frame >> 24), (uint8_t)g_scr_w, (uint8_t)(g_scr_w >> 8), (uint8_t)g_scr_h, (uint8_t)(g_scr_h >> 8) };
            fwrite(hd, 1, 8, g_scr);
            for(uint32_t p : g_scr_px) { uint16_t v = (uint16_t)(((p >> 19) & 31) << 11 | ((p >> 10) & 63) << 5 | ((p >> 3) & 31)); fputc(v & 255, g_scr); fputc(v >> 8, g_scr); }
        }
        if(frame >= from) {
            uint32_t f = frame; uint16_t cnt = (uint16_t)domains.size();
            fwrite(&f, 4, 1, out); fwrite(&cnt, 2, 1, out);
            for(auto& d : domains) put_domain(out, d.first.c_str(), d.second);
        }
    }
    if(load_file && !loaded) { fprintf(stderr, "input log ends before frame %u\n", load_frame); return 2; }
    fclose(out); if(g_scr) fclose(g_scr);
    if(g_tsv) fclose(g_tsv);
    if(lfp) fclose(lfp);
    return 0;
}
