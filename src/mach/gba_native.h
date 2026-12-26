#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
typedef struct GbaNative GbaNative;
typedef void (*GbaOp)(void *);
GbaNative *gba_native_open(void);
GbaOp gba_native_lookup(GbaNative *, uint32_t tagged_pc, uint32_t word);
void gba_native_close(GbaNative *);
#ifdef __cplusplus
}
#endif
