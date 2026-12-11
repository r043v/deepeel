// Windows only (src/compat is on the include path of the mingw build alone): dlfcn over LoadLibrary.
#ifndef DP_COMPAT_DLFCN_H
#define DP_COMPAT_DLFCN_H
#include <stdio.h>
#include <windows.h>
#define RTLD_NOW 0
#define RTLD_LAZY 0
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 0
static inline void *dlopen(const char *p, int f) { (void)f; return (void *)LoadLibraryA(p); }
static inline void *dlsym(void *h, const char *n) { return (void *)GetProcAddress((HMODULE)h, n); }
static inline int dlclose(void *h) { return FreeLibrary((HMODULE)h) ? 0 : 1; }
static inline const char *dlerror(void) { static char b[128]; snprintf(b, sizeof b, "Windows error %lu", (unsigned long)GetLastError()); return b; }
#endif
