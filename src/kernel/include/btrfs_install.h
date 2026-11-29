#ifndef ZHAOXU_BTRFS_INSTALL_H
#define ZHAOXU_BTRFS_INSTALL_H

#include <types.h>

/* Expand the embedded 128 MiB seed filesystem (ZHAOXUROOT, built by Fedora
 * 45's mkfs.btrfs) onto the target root partition and raise its recorded
 * device size to the whole partition.  Returns 0 on success. */
int btrfs_install_root(int disk, u64 root_lba, u32 root_sectors);

/* Human-readable reason for the last non-zero return. */
const char *btrfs_install_last_error(void);

#endif
