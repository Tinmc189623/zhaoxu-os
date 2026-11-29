/*
 * Zhaoxu OS - minimal libuuid surface for building Fedora's mkfs.btrfs on a
 * host that has no util-linux development package.  The implementation
 * (tools/btrfs-host/uuid.c) follows RFC 4122 version 4 generation.
 */
#ifndef ZHAOXU_BTRFS_HOST_UUID_H
#define ZHAOXU_BTRFS_HOST_UUID_H

#include <sys/types.h>

#ifndef _UUID_T
#define _UUID_T
typedef unsigned char uuid_t[16];
#endif

void uuid_clear(uuid_t uu);
int uuid_compare(const uuid_t a, const uuid_t b);
void uuid_copy(uuid_t dst, const uuid_t src);
void uuid_generate(uuid_t out);
void uuid_generate_time(uuid_t out);
int uuid_is_null(const uuid_t uu);
int uuid_parse(const char *in, uuid_t uu);
void uuid_unparse(const uuid_t uu, char *out);

#endif
