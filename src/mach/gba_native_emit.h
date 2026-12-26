// gba_native_emit.h: the C of the modules compiled during the exploration (gba_native.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

// One straight run asked for by a machine: the instructions from an entry to the first one
// the kernel looks at, included.
struct GbaNativeUnit {
    uint32_t pc;          // entry address, without the Thumb bit
    bool thumb, rom;      // rom: cartridge or BIOS image, the words are never checked again
    std::vector<uint32_t> words;
};

// The source of one module. Each instruction gets its step (one instruction, as gba_step runs
// it); an entry whose run has more than one instruction gets a block running them without
// the kernel. dp_units() gives the steps and the blocks in the order of the units.
std::string gba_native_module(const std::vector<GbaNativeUnit> &units);
