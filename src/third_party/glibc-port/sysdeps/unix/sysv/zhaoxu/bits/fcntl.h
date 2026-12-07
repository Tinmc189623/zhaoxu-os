/* Zhaoxu fcntl bits: the generic BSD layout plus the *at() flags glibc's
   POSIX wrappers expect.  The kernel's own open flags live in
   user/userlib.h; these are the values glibc passes through. */
#ifndef _FCNTL_H
#error "Never use <bits/fcntl.h> directly; include <fcntl.h> instead."
#endif

#include_next <bits/fcntl.h>

#ifndef AT_FDCWD
#define AT_FDCWD              (-100)
#endif
#ifndef AT_SYMLINK_NOFOLLOW
#define AT_SYMLINK_NOFOLLOW   0x100
#endif
#ifndef AT_REMOVEDIR
#define AT_REMOVEDIR          0x200
#endif
#ifndef AT_SYMLINK_FOLLOW
#define AT_SYMLINK_FOLLOW     0x400
#endif
#ifndef AT_EACCESS
#define AT_EACCESS            0x200
#endif
#ifndef AT_NO_AUTOMOUNT
#define AT_NO_AUTOMOUNT       0x800
#endif
#ifndef AT_EMPTY_PATH
#define AT_EMPTY_PATH         0x1000
#endif
#ifndef AT_STATX_SYNC_TYPE
#define AT_STATX_SYNC_TYPE    0x6000
#define AT_STATX_SYNC_AS_STAT 0x0000
#define AT_STATX_FORCE_SYNC   0x2000
#define AT_STATX_DONT_SYNC    0x4000
#endif

/* openat2() resolution flags. */
#ifndef RESOLVE_NO_XDEV
#define RESOLVE_NO_XDEV       0x01
#define RESOLVE_NO_MAGICLINKS 0x02
#define RESOLVE_NO_SYMLINKS   0x04
#define RESOLVE_BENEATH       0x08
#define RESOLVE_IN_ROOT       0x10
#define RESOLVE_CACHED        0x20
#endif
