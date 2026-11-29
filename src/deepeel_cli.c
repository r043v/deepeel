#include "deepeel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 3 || strcmp(argv[1], "desync") || strcmp(argv[2], "run"))
        return deepeel_main(argc, argv);
    char **command = calloc((size_t)argc + 2, sizeof *command);
    if (!command) return 2;
    command[0] = "python3";
    command[1] = DP_DESYNC_RUN;
    command[2] = "--deepeel";
    command[3] = argv[0];
    for (int i = 3; i < argc; i++) command[i + 1] = argv[i];
    execvp(command[0], command);
    perror("deepeel desync run");
    free(command);
    return 2;
}
