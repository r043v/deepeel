// Windows only: the recompiler (m0boy's m0recomp_build) runs compilers and CMake through fork/exec; this build explores and
// reports, it does not build recompiled programs.
#include "m0boy/build.h"
#include <stdio.h>
int m0recomp_build(const M0BuildRequest *request, M0BuildResult *result) {
    (void)request; (void)result;
    fprintf(stderr, "deepeel: building a recompiled program is not available in the Windows build\n");
    return 1;
}
int m0recomp_inspect(const M0BuildRequest *request, M0BuildInfo *info) {
    (void)request; (void)info;
    return 1;
}
