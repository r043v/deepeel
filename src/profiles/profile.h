// profile.h: what a console profile file declares from.
#ifndef DP_PROFILE_H
#define DP_PROFILE_H

#include "../core/platforms.h"

// Exploration settings shared by several consoles: each value says why it is not the default.
#define X_FRAME_WAIT   { .visits = 50000 }       // a frame wait is thousands of iterations
#define X_LONG_WAIT    { .visits = 2000000 }     // frame waits and memory clears are long loops
#define X_GB           { .visits = 2000000, .path_steps = 1000, .total = 20000000 }   // short paths from many entries find 4 times more code
#define X_Z80          { .visits = 262144 }      // boot delay loops run 65535 x n iterations

#endif
