// dputil.h: the process and file helpers of libdesync, plus the one that needs deepeel's zip reader.
#ifndef DP_DPUTIL_H
#define DP_DPUTIL_H
#include "desync/util.h"
uint8_t *du_zip_member(const char *zip, const char *name, size_t *len);   // exact entry name; NULL when absent
#endif
