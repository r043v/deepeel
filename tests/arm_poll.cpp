#include "patterns.h"
#undef NDEBUG
#include <cassert>
#include <initializer_list>

using namespace m0boy::armv4t;

// The first instruction of each loop has already loaded a stable sample into R0.
static bool invariant(std::initializer_list<uint32_t> words, bool thumb = false)
{
    LocalAlu local;
    local.regs[0] = "sample";
    PollInputs inputs;
    inputs.load(0x100, 7, 0, 4);        // the analyser wants the whole loop: the watched read,
    uint32_t pc = 0x100 + (thumb ? 2 : 4);
    for (auto word : words) {
        Armv4tArm op;
        assert(LocalAlu::decode(thumb, word, op));
        inputs.observe(pc, op);
        local.emit(op, pc);
        pc += thumb ? 2 : 4;
    }
    inputs.branch(pc, 0x100);           // and the way back
    return inputs.invariant();
}

int main()
{
    assert(invariant({0xe1a01940, 0xe1520001})); // ASR sample, CMP
    assert(invariant({0x3001, 0x2800}, true));  // ADDS R0,#1, CMP
    assert(!invariant({0x3101, 0x2900}, true)); // R1 accumulates
    assert(!invariant({0xe1a02001, 0xe1a01000, 0xe3520000})); // read before write
    assert(!invariant({0xe0a01000, 0xe3510000})); // ADC
    assert(!invariant({0xe1a01060, 0xe3510000})); // RRX
    assert(!invariant({0x11a01000, 0xe3510000})); // MOVNE
    assert(!invariant({0xe1b01000})); // MOVS preserves incoming flags
}
