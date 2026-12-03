// compat.h: `deepeel compat` (emulator compatibility matrix tooling).
#ifndef DP_COMPAT_H
#define DP_COMPAT_H
int dp_compat_table(const char *root);
int dp_compat_audit(const char *doc, const char *dest);
int dp_compat_compare(int argc, char **argv);
int dp_compat_command(int argc, char **argv);
#endif
