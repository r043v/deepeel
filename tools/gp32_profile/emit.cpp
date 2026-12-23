#include "m0boy/gp32_aot.h"
#include <iostream>

int main(int argc, char **argv) {
    m0boy::Gp32AotOptions options;
    if (argc == 2 && std::string(argv[1]) == "--local-alu")
        options.local_alu = true;
    else if (argc != 1)
        return 2;
    m0boy::Gp32AotStats stats;
    std::string error;
    if (!m0boy::gp32_recompile("trace.code", "ram.bin", "app.c", stats, error, options)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::cout << stats.arm << " ARM, " << stats.thumb << " Thumb\n";
}
