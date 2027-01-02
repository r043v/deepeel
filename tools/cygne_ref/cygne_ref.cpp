// cygne_ref: the WonderSwan core of one exact BizHawk release (Cygne, compiled from that release's git tag by build.sh)
// replaying a BK2 movie, with the movie's complete input log (rotation and second pad included) and its sync settings.
//
//   cygne_ref ROM MOVIE_DIR OUT.drp1 [--frames N] [--from-frame N] [--no-screen] [--shots DIR FRAMES]
//
// --shots DIR F1,F2,... writes those frames' screens as DIR/F.ppm (OUT may then be /dev/null with --from-frame past the end).
// MOVIE_DIR holds the extracted "Input Log.txt" and "SyncSettings.json".  OUT is a DRP1 stream (`deepeel desync ingest`);
// record N is the state after N movie frames, blocks "wram" (64 KiB), "sram" and "@screen".
// The core keeps its cycle counter private; the timing trace needs it.
#define private public
#include "system.h"
#undef private

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

using namespace MDFN_IEN_WSWAN;

// DEEPEEL_DSY_TIMING_TRACE: one `cpu` row per executed instruction, the layout `deepeel desync first --unit cpu` reads
// (frames from DEEPEEL_DSY_FROM on), so the first instruction that differs from the candidate's can be named.
static System *traced;
static FILE *trace_file;
static long trace_frame, trace_first;
// Clocks the previous frame's last instruction overran into this one: the core restarts its timestamp at 0.
static uint32 trace_overrun;

// DEEPEEL_DSY_TIMING_WATCH: "all", or the addresses whose CPU writes get a `write` row (pc column = address)
static bool watch_all;
static std::vector<uint32> watched;

static void write_hook(uint32 address) {
    address &= 0xfffff;
    if (trace_frame < trace_first) return;
    if (!watch_all && std::find(watched.begin(), watched.end(), address) == watched.end()) return;
    std::fprintf(trace_file, "%ld\t0\twrite\t0\t0\t%06x\t0\t%02x\t0\t0\t0\t0\t0\t0\t0\t-\n",
                 trace_frame, (unsigned)address, traced->memory.Read20(address));
}

static bool is_prefix(uint8 op) {
    return op == 0x26 || op == 0x2e || op == 0x36 || op == 0x3e || op == 0xf0 || op == 0xf2 || op == 0xf3;
}

static void exec_hook(uint32 address) {
    static uint32 prefixed = ~0u;   // the address that only continues a prefixed instruction
    const bool continuation = address == prefixed;
    prefixed = is_prefix(traced->memory.Read20(address)) ? address + 1 : ~0u;
    if (continuation || trace_frame < trace_first) return;
    // cpu_clock: CPU clocks since the frame began (the core resets it after every Advance)
    std::fprintf(trace_file, "%ld\t0\tcpu\t%u\t0\t%06x\t0\t0\t0\t0\t0\t0\t0\t0\t0\t-\n", trace_frame,
                 (unsigned)(traced->cpu.timestamp + trace_overrun), (unsigned)(address & 0xfffff));
}

static std::string slurp(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { std::perror(path.c_str()); std::exit(2); }
    std::string s;
    char buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
    std::fclose(f);
    return s;
}

// the raw text of "Name": value in the (flat) sync settings object
static std::string setting(const std::string &json, const char *name, const char *fallback) {
    const std::string key = std::string("\"") + name + "\":";
    size_t at = json.find(key);
    if (at == std::string::npos) return fallback;
    at += key.size();
    if (json[at] == '"') return json.substr(at + 1, json.find('"', at + 1) - at - 1);
    return json.substr(at, json.find_first_of(",}", at) - at);
}

static void sync_settings(const std::string &json, SyncSettings &s) {
    std::memset(&s, 0, sizeof s);
    std::tm t{};
    const std::string initial = setting(json, "InitialTime", "2010-01-01T00:00:00");
    if (std::sscanf(initial.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) < 3)
        std::exit(2);
    t.tm_year -= 1900; t.tm_mon -= 1;
    s.initialtime = (uint64)timegm(&t);
    const std::string birth = setting(json, "BirthDate", "1968-05-13");
    std::sscanf(birth.c_str(), "%u-%u-%u", &s.byear, &s.bmonth, &s.bday);
    s.color = setting(json, "Color", "true") == "true";
    s.userealtime = 0;   // BizHawk forces it off while a movie plays
    s.language = (uint32)std::atoi(setting(json, "Language", "0").c_str());
    s.sex = (uint32)std::atoi(setting(json, "Gender", "2").c_str());
    s.blood = (uint32)std::atoi(setting(json, "BloodType", "4").c_str());
    std::strncpy(s.name, setting(json, "Name", "Lady Ashelia").c_str(), 16);
}

// BizSwan.Buttons bits by column name of the log
static uint32 button_bit(const std::string &name) {
    static const char *const pad[11] = {"X1", "X2", "X3", "X4", "Y1", "Y2", "Y3", "Y4", "Start", "A", "B"};
    if (name == "Rotate") return 0x80000000u;
    if (name.size() < 4 || name[0] != 'P') return 0;
    for (unsigned i = 0; i < 11; i++)
        if (name.compare(3, std::string::npos, pad[i]) == 0) return (1u << i) << (name[1] == '2' ? 16 : 0);
    return 0;
}

// one button word per movie frame; "Power" is returned apart (it resets the machine)
static void input_log(const std::string &text, std::vector<uint32> &buttons, std::vector<bool> &power) {
    const size_t key = text.find("LogKey:");
    if (key == std::string::npos) { std::fprintf(stderr, "cygne_ref: no LogKey\n"); std::exit(2); }
    std::vector<std::string> names;
    std::string name;
    for (size_t i = key + 7; i < text.size() && text[i] != '\n'; i++) {
        if (text[i] == '#' || text[i] == '|') { if (!name.empty()) names.push_back(name); name.clear(); }
        else if (text[i] != '\r') name += text[i];
    }
    if (!name.empty()) names.push_back(name);
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        if (text[at] == '|') {
            uint32 word = 0;
            bool reset = false;
            size_t column = 0;
            for (size_t i = at; i < end; i++) {
                if (text[i] == '|' || text[i] == '\r') continue;
                if (column >= names.size()) { std::fprintf(stderr, "cygne_ref: extra column\n"); std::exit(2); }
                if (text[i] != '.') {
                    if (names[column] == "Power") reset = true;
                    else if (const uint32 bit = button_bit(names[column])) word |= bit;
                    else { std::fprintf(stderr, "cygne_ref: unknown button %s\n", names[column].c_str()); std::exit(2); }
                }
                column++;
            }
            buttons.push_back(word);
            power.push_back(reset);
        }
        at = end + 1;
    }
}

static void shot(const std::string &dir, long frame, const uint32 *surface) {
    const std::string path = dir + "/" + std::to_string(frame) + ".ppm";
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror(path.c_str()); std::exit(2); }
    std::fprintf(f, "P6\n224 144\n255\n");
    for (int i = 0; i < 224 * 144; i++) {
        std::fputc((surface[i] >> 16) & 255, f);
        std::fputc((surface[i] >> 8) & 255, f);
        std::fputc(surface[i] & 255, f);
    }
    std::fclose(f);
}

static void put32(std::string &o, uint32 v) { for (int i = 0; i < 4; i++) o += (char)(v >> (8 * i)); }
static void block(std::string &o, const char *name, const void *data, uint32 len) {
    o += (char)std::strlen(name); o += name; put32(o, len); o.append((const char *)data, len);
}

int main(int argc, char **argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: cygne_ref ROM MOVIE_DIR OUT.drp1 [--frames N] [--from-frame N] [--no-screen] [--shots DIR F1,F2]\n"); return 2; }
    long frames = -1, from = 1;
    bool screen = true;
    std::string shot_dir;
    std::vector<long> shots;
    for (int i = 4; i < argc; i++) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::atol(argv[++i]);
        else if (!std::strcmp(argv[i], "--from-frame") && i + 1 < argc) from = std::atol(argv[++i]);
        else if (!std::strcmp(argv[i], "--no-screen")) screen = false;
        else if (!std::strcmp(argv[i], "--shots") && i + 2 < argc) {
            shot_dir = argv[++i];
            for (const char *p = argv[++i]; *p;) {
                char *e;
                shots.push_back(std::strtol(p, &e, 10));
                p = *e ? e + 1 : e;
            }
        } else { std::fprintf(stderr, "cygne_ref: unknown option %s\n", argv[i]); return 2; }
    }
    const std::string rom = slurp(argv[1]), dir = argv[2];
    SyncSettings ss;
    sync_settings(slurp(dir + "/SyncSettings.json"), ss);
    std::vector<uint32> buttons;
    std::vector<bool> power;
    input_log(slurp(dir + "/Input Log.txt"), buttons, power);
    if (frames < 0 || (size_t)frames > buttons.size()) frames = (long)buttons.size();

    System *s = new System();
    if (!s->Load((const uint8 *)rom.data(), (int)rom.size(), ss)) return 2;
    Settings settings{7};
    s->PutSettings(settings);
    if (const char *path = std::getenv("DEEPEEL_DSY_TIMING_TRACE")) {
        trace_file = std::fopen(path, "w");
        if (!trace_file) { std::perror(path); return 2; }
        std::fprintf(trace_file, "frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
        const char *first = std::getenv("DEEPEEL_DSY_FROM");
        trace_first = first ? std::atol(first) : 1;
        traced = s;
        s->cpu.ExecHook = exec_hook;
        if (const char *watch = std::getenv("DEEPEEL_DSY_TIMING_WATCH")) {
            watch_all = !std::strcmp(watch, "all");
            for (const char *p = watch; !watch_all && *p; ) {
                char *end;
                watched.push_back((uint32)std::strtoul(p, &end, 0));
                if (end == p) break;
                p = *end ? end + 1 : end;
            }
            if (*watch) s->cpu.WriteHook = write_hook;
        }
    }
    FILE *out = std::fopen(argv[3], "wb");
    if (!out) { std::perror(argv[3]); return 2; }
    std::fwrite("DRP1", 1, 4, out);
    static uint32 surface[224 * 144];
    static int16 sound[1 << 16];
    for (long f = 0; f < frames; f++) {
        if (power[f]) s->Reset();
        const bool record = f + 1 >= from;
        int samples = (int)(sizeof sound / sizeof *sound);
        trace_frame = f + 1;
        trace_overrun = s->cpu.ICount < 0 ? (uint32)-s->cpu.ICount : 0;
        bool wanted = false;
        for (const long n : shots) wanted |= n == f + 1;
        s->Advance(buttons[f], !((record && screen) || wanted), surface, sound, samples);
        // While the console is held vertically, Cygne writes a 144x224 picture (rotated left). Keep the LCD's
        // own 224x144 orientation, which is what m0boy draws.
        if (s->rotate && ((record && screen) || wanted)) {
            static uint32 upright[224 * 144];
            for (int y = 0; y < 144; y++)
                for (int x = 0; x < 224; x++) upright[y * 224 + x] = surface[(223 - x) * 144 + y];
            std::memcpy(surface, upright, sizeof surface);
        }
        if (wanted) shot(shot_dir, f + 1, surface);
        if (!record) continue;
        const char *name;
        int size;
        uint8 *data;
        std::string body(2, 0);
        unsigned count = 0;
        s->GetMemoryArea(0, name, size, data); block(body, "wram", data, (uint32)size); count++;
        s->GetMemoryArea(2, name, size, data);
        if (size) { block(body, "sram", data, (uint32)size); count++; }
        if (screen) {
            std::string px;
            px += (char)224; px += (char)0; px += (char)144; px += (char)0;
            px.append((const char *)surface, sizeof surface);
            block(body, "@screen", px.data(), (uint32)px.size()); count++;
        }
        body[0] = (char)count;
        std::string header;
        put32(header, (uint32)(f + 1));
        put32(header, (uint32)body.size());
        std::fwrite(header.data(), 1, header.size(), out);
        if (std::fwrite(body.data(), 1, body.size(), out) != body.size()) { std::perror(argv[3]); return 1; }
    }
    std::fclose(out);
    if (trace_file) std::fclose(trace_file);
    return 0;
}
