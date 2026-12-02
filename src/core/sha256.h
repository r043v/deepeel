#ifndef DP_SHA256_H
#define DP_SHA256_H
#include <stddef.h>
#include <stdint.h>
// SHA-256 of a buffer, as 64 lowercase hex characters (+ NUL)
void dp_sha256_hex(const uint8_t *data, size_t len, char out[65]);
// SHA-256 of a file, streamed; 0 on error
int dp_sha256_file_hex(const char *path, char out[65]);
#endif
