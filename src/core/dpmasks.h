// dpmasks.h: the first controller of a TAS movie as one byte per frame (bit0 Up 1 Down 2 Left 3 Right 4 B 5 A 6 Select
// 7 Start), the input format of the reference producers (bizhawk_dsy, lr_dsy).  Formats: BizHawk .bk2 (any core), FCEUX
// .fm2, Gens .gmv.  PC Engine II/I/Run map to B/A/Start; PCEHawk B2/B1 likewise; Genesis C and NeoPop Option ride Select.
#ifndef DP_MASKS_H
#define DP_MASKS_H
#include <stddef.h>
#include <stdint.h>
// returns a malloc'd array of *n masks, or NULL with du_err set
uint8_t *dp_movie_masks(const char *path, size_t *n);
// controller `port` (0 = first) of the movie; NULL with du_err set when the movie has no such pad or it never presses a button
uint8_t *dp_movie_masks_port(const char *path, int port, size_t *n);
#endif
