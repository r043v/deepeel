#include "deepeel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 3 || strcmp(argv[1], "desync")) return deepeel_main(argc, argv);
    struct stat path;
    int inspect = argc == 4 && !strcmp(argv[2], "inspect")
        && !stat(argv[3], &path) && S_ISDIR(path.st_mode);
    if (!inspect && strcmp(argv[2], "run")) return deepeel_main(argc, argv);
    char **command = calloc((size_t)argc + 3, sizeof *command);
    if (!command) return 2;
    command[0] = "python3";
    command[1] = DP_DESYNC_RUN;
    command[2] = "--deepeel";
    command[3] = argv[0];
    if (inspect) {
        command[4] = "--inspect-session";
        command[5] = argv[3];
    } else {
        for (int i = 3; i < argc; i++) command[i + 1] = argv[i];
    }
    execvp(command[0], command);
    perror("deepeel desync");
    free(command);
    return 2;
}
