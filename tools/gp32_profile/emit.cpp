#include "m0boy/gp32_aot.h"
#include <iostream>

int main() {
    m0boy::Gp32AotStats stats;
    std::string error;
    if (!m0boy::gp32_recompile("trace.code", "image.bin", "app.c", stats, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::cout << stats.arm << " ARM, " << stats.thumb << " Thumb\n";
}
