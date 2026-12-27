#include "m0boy/gp32_aot.h"
#include <cstring>
#include <iostream>

int main(int argc, char **argv) {
    m0boy::Gp32AotOptions options;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--port")) options.port = true;
    m0boy::Gp32AotStats stats;
    std::string error;
    if (!m0boy::gp32_recompile("trace.code", "image.bin", "app.c", stats, error, options)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::cout << stats.arm << " ARM, " << stats.thumb << " Thumb\n";
}
