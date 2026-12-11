// Windows only: statvfs over GetDiskFreeSpaceEx (posix_win.c).
#ifndef DP_COMPAT_STATVFS_H
#define DP_COMPAT_STATVFS_H
struct statvfs { unsigned long long f_bavail, f_bfree, f_blocks, f_frsize, f_bsize; };
int statvfs(const char *path, struct statvfs *s);
#endif
