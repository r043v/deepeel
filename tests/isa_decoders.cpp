// deepeel's analysis decoders against m0boy's translation decoders (Z80, 6502): random byte strings, same length
// and, for a direct transfer, same destination.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include "m0boy/cpu/m6502/decoder.h"
#include "m0boy/cpu/z80/decoder.h"
extern "C" int isa_shim_flow(int m6502, const uint8_t *bytes, uint32_t pc, long *target);

struct Buffer : m0boy::ByteReader {
    uint8_t b[16];
    uint8_t read_banked(m0boy::BankId, uint16_t address) const override { return b[(address - 0x1000) & 15]; }
};

template <class Decoder>
static int compare(const char *name, int m6502, unsigned long rounds)
{
    Buffer memory;
    const Decoder decoder(memory);
    uint64_t x = 0x9e3779b97f4a7c15ull;
    auto next = [&] { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    std::map<unsigned, unsigned> lengths, targets;          // opcode (with its second byte after a prefix)
    unsigned long compared = 0, one_side = 0;
    for (unsigned long i = 0; i < rounds; ++i) {
        for (auto &v : memory.b) v = uint8_t(next());
        const uint8_t *b = memory.b;
        long target;
        const int alen = isa_shim_flow(m6502, b, 0x1000, &target);
        const auto m = decoder.decode(0x1000);
        const bool aok = alen > 0, mok = m.length != 0;
        if (!aok || !mok) { one_side += aok != mok; continue; }
        if (m.undocumented) continue;      // the translation side leaves them to the interpreter
        ++compared;
        const unsigned key = (b[0] == 0xcb || b[0] == 0xed || b[0] == 0xdd || b[0] == 0xfd) ? b[0] << 8 | b[1] : b[0];
        if (size_t(alen) != m.length) lengths.emplace(key, unsigned(alen) << 8 | unsigned(m.length));
        else if (m.target && target >= 0 && uint16_t(target) != *m.target)
            targets.emplace(key, 0);
    }
    printf("%s: compared=%lu decoded-by-one=%lu length-disagreements=%zu target-disagreements=%zu\n",
           name, compared, one_side, lengths.size(), targets.size());
    unsigned shown = 0;
    for (const auto &[key, v] : lengths) if (shown++ < 12) printf("  length %04x: analysis %u, translation %u\n", key, v >> 8, v & 255);
    for (const auto &[key, v] : targets) if (shown++ < 24) printf("  target %04x\n", key);
    return lengths.empty() && targets.empty() ? 0 : 1;
}

int main()
{
    int bad = compare<m0boy::cpu::z80::Decoder>("z80", 0, 2000000);
    bad |= compare<m0boy::cpu::m6502::Decoder>("m6502", 1, 1000000);
    return bad;
}
