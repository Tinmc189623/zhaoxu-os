/* Minimal Linux UAPI integer types for the Zhaoxu glibc port.
 *
 * bits/sched.h needs __u32/__u64 for struct sched_attr; pulling the real
 * kernel header chain would drag in asm/posix_types.h and the host's
 * architecture headers, so the port provides the primitives directly. */
#ifndef _LINUX_TYPES_H
#define _LINUX_TYPES_H 1

typedef unsigned char __u8;
typedef unsigned short __u16;
typedef unsigned int __u32;
typedef unsigned long long __u64;
typedef signed char __s8;
typedef signed short __s16;
typedef signed int __s32;
typedef signed long long __s64;

typedef __u16 __le16;
typedef __u16 __be16;
typedef __u32 __le32;
typedef __u32 __be32;
typedef __u64 __le64;
typedef __u64 __be64;

typedef __u32 __kernel_dev_t;

#endif
