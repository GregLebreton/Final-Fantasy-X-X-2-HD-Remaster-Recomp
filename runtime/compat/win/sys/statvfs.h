#ifndef FFX_SYS_STATVFS_H
#define FFX_SYS_STATVFS_H
struct statvfs { unsigned long f_bsize, f_frsize; unsigned long long f_blocks, f_bfree, f_bavail; };
int statvfs(const char *path, struct statvfs *out);
#endif
