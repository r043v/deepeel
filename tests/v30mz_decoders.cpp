// The two V30MZ decoders must agree: deepeel's (analysis) and m0boy's (translation).  Random byte strings, with and
// without prefixes: same length, and for a direct transfer the same linear destination.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "m0boy/cpu/x86.h"
extern "C" {
#include "cpu/v30mz/v30mz.h"
}

int main(int argc, char **argv)
{
    const unsigned long rounds = argc > 1 ? std::strtoul(argv[1], nullptr, 0) : 4000000ul;
    static const uint8_t prefixes[] = {0x26, 0x2e, 0x36, 0x3e, 0xf0, 0xf2, 0xf3};
    uint64_t x = 0x9e3779b97f4a7c15ull;
    auto next = [&] { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    std::map<unsigned, unsigned long> lengths, targets;      // first case per opcode
    std::map<unsigned, unsigned> analysis_only, translation_only;
    unsigned long compared = 0, only_one = 0;
    for (unsigned long i = 0; i < rounds; ++i) {
        uint8_t b[16];
        for (auto &v : b) v = uint8_t(next());
        for (unsigned p = 0, n = next() % 8 < 2 ? unsigned(next() % 3) : 0; p < n; ++p) b[p] = prefixes[next() % 7];
        // the analysis walks a prefix as its own one-byte step: peel them before comparing the lengths
        DpV30Insn a;
        unsigned alen, skipped = 0;
        for (;;) {
            alen = dp_v30mz_decode(b + skipped, sizeof b - skipped, 0x1000 + skipped, &a);
            if (alen != 1 || skipped >= 8 || !std::memchr(prefixes, b[skipped], sizeof prefixes)) break;
            ++skipped;
        }
        m0boy::x86::Insn m;
        const bool ok = m0boy::x86::decode(b, sizeof b, 0, m) && m.valid;
        const bool aok = alen != 0 && a.cls != DP_V30_ILLEGAL;
        if (!aok && !ok) continue;
        if (aok != ok) {
            ++only_one;
            (aok ? analysis_only : translation_only)[b[skipped]]++;
            continue;
        }
        ++compared;
        if (a.len + skipped != m.len) lengths.emplace(a.op_byte, i);
        // direct transfers: jcc, loops, jmp/call rel
        const uint8_t op = a.op_byte;
        const bool relative = (op >= 0x70 && op <= 0x7f) || (op >= 0xe0 && op <= 0xe3) || op == 0xe8 || op == 0xe9 || op == 0xeb;
        if (relative && a.target != uint32_t(int32_t(0x1000 + m.len) + m.rel)) targets.emplace(op, i);
    }
    printf("compared=%lu decoded-by-one=%lu length-disagreements=%zu target-disagreements=%zu\n",
           compared, only_one, lengths.size(), targets.size());
    for (const auto &[op, at] : lengths) printf("  length op=%02x\n", op);
    for (const auto &[op, at] : targets) printf("  target op=%02x\n", op);
    for (const auto &[op, n] : analysis_only) printf("  analysis only %02x (%u)\n", op, n);
    for (const auto &[op, n] : translation_only) printf("  translation only %02x (%u)\n", op, n);
    return lengths.empty() && targets.empty() ? 0 : 1;
}
