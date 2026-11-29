/*
 * Zhaoxu OS - installer side of the btrfs root filesystem.
 *
 * The image embedded in the initramfs is a real btrfs created by Fedora 45's
 * mkfs.btrfs (tools/btrfs-root.py), packed as its non-zero 4 KiB blocks.  This
 * file writes those blocks to the target partition and then raises
 * total_bytes and dev_item.total_bytes in every superblock mirror to the real
 * partition size - exactly the two fields `btrfs filesystem resize max`
 * updates when a device grows.  No ext4 writer is involved (rule 45).
 */
#include <block.h>
#include <btrfs_install.h>
#include <mem.h>
#include <string.h>
#include <vfs.h>

#define BTRFS_BLOB_PATH "/boot/limine/ROOT.BTRFS"
#define BTRFS_BLOCK 4096
#define BTRFS_BLOB_HEADER 32
#define BTRFS_BLOB_MAX (4u * 1024u * 1024u)
#define BTRFS_SUPER_SIZE 4096
#define BTRFS_SUPER_LBA0 65536ULL
#define BTRFS_SUPER_LBA1 (64ULL * 1024ULL * 1024ULL)
#define BTRFS_SUPER_LBA2 (256ULL * 1024ULL * 1024ULL * 1024ULL)
#define BTRFS_SUPER_LBA3 (1024ULL * 1024ULL * 1024ULL * 1024ULL)
/* Packed struct btrfs_super_block offsets (kernel-shared/uapi/btrfs_tree.h). */
#define BTRFS_SUPER_BYTENR 0x30
#define BTRFS_SUPER_MAGIC 0x40
#define BTRFS_SUPER_TOTAL 0x70
#define BTRFS_DEV_TOTAL 0xD1
#define BTRFS_SECTOR 512ULL

static char g_error[80];

static const u8 g_blob_magic[8] = {'Z', 'B', 'T', 'R', 'F', 'S', '1', 0};

static void set_error(const char *text)
{
    usize i = 0;
    for (; text[i] && i + 1 < sizeof(g_error); i++)
        g_error[i] = text[i];
    g_error[i] = 0;
}

const char *btrfs_install_last_error(void)
{
    return g_error;
}

static u32 get_le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}

static u64 get_le64(const u8 *p)
{
    return (u64)get_le32(p) | ((u64)get_le32(p + 4) << 32);
}

static void put_le32(u8 *p, u32 value)
{
    p[0] = (u8)(value & 0xFF);
    p[1] = (u8)((value >> 8) & 0xFF);
    p[2] = (u8)((value >> 16) & 0xFF);
    p[3] = (u8)((value >> 24) & 0xFF);
}

static void put_le64(u8 *p, u64 value)
{
    put_le32(p, (u32)value);
    put_le32(p + 4, (u32)(value >> 32));
}

/* CRC-32C (Castagnoli).  btrfs stores crc32c(~0, bytes 32..4096) with the
 * final complement, which is what this returns. */
static u32 crc32c(const u8 *data, usize length)
{
    u32 crc = 0xFFFFFFFFu;
    for (usize i = 0; i < length; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0x82F63B78u & (u32)(-(int)(crc & 1)));
    }
    return ~crc;
}

/* Stamp the new device size into one superblock and refresh its checksum. */
static void patch_super(u8 *super, u64 bytenr, u64 total_bytes)
{
    put_le64(super + BTRFS_SUPER_BYTENR, bytenr);
    put_le64(super + BTRFS_SUPER_TOTAL, total_bytes);
    put_le64(super + BTRFS_DEV_TOTAL, total_bytes);
    put_le32(super, crc32c(super + 32, BTRFS_SUPER_SIZE - 32));
}

/* Write one 4 KiB block of the seed image at its target location. */
static int write_block(int disk, u64 root_lba, u32 block_index,
                       const u8 *data)
{
    return block_disk_write(disk, root_lba + (u64)block_index * 8, 8, data);
}

/* The chunk tree carries its own DEV_ITEM copy of the device size.  Find it
 * in the chunk-root leaf by its device UUID and raise the same field, then
 * refresh the leaf checksum.  Single-device seeds map the system chunk
 * logical address 1:1, so the logical chunk_root is its physical offset. */
static int patch_chunk_total(int disk, u64 root_lba, const u8 *super,
                             u64 old_bytes, u64 new_bytes)
{
    u32 nodesize = get_le32(super + 0x94);
    if (nodesize < 4096 || nodesize > 65536)
        return 0;
    if (super[0xC4] != 0) /* only crc32c-format trees are patched here */
        return 0;
    u64 chunk_root = get_le64(super + 0x58);
    const u8 *uuid = super + 0x10B;
    u8 *node = kmalloc(nodesize);
    if (!node)
        return -1;
    int result = 0;
    for (u32 offset = 0; offset < nodesize; offset += 4096) {
        if (block_disk_read(disk, root_lba + chunk_root / BTRFS_SECTOR +
                                      offset / BTRFS_SECTOR,
                            8, node + offset) != 0) {
            result = -1;
            goto out;
        }
    }
    int patched = 0;
    for (u32 pos = 58; pos + 16 <= nodesize; pos++) {
        if (memcmp(node + pos, uuid, 16) != 0)
            continue;
        if (get_le64(node + pos - 58) != old_bytes)
            continue;
        put_le64(node + pos - 58, new_bytes);
        patched = 1;
        break;
    }
    if (patched) {
        put_le32(node, crc32c(node + 32, nodesize - 32));
        for (u32 offset = 0; offset < nodesize; offset += 4096) {
            if (block_disk_write(disk, root_lba + chunk_root / BTRFS_SECTOR +
                                           offset / BTRFS_SECTOR,
                                 8, node + offset) != 0) {
                result = -1;
                goto out;
            }
        }
    }
out:
    kfree(node);
    return result;
}

/* Read, stamp and write the primary superblock, then seed the later mirrors
 * that only exist after the partition grew. */
static int patch_mirrors(int disk, u64 root_lba, u64 root_bytes)
{
    static u8 super[BTRFS_SUPER_SIZE];
    u64 primary_lba = root_lba + BTRFS_SUPER_LBA0 / BTRFS_SECTOR;
    if (block_disk_read(disk, primary_lba, 8, super) != 0)
        return -4;
    if (memcmp(super + BTRFS_SUPER_MAGIC, "_BHRfS_M", 8) != 0) {
        set_error("embedded root image is not btrfs");
        return -5;
    }
    u64 template_bytes = get_le64(super + BTRFS_SUPER_TOTAL);
    if (patch_chunk_total(disk, root_lba, super, template_bytes,
                          root_bytes) != 0)
        return -4;
    patch_super(super, BTRFS_SUPER_LBA0, root_bytes);
    if (block_disk_write(disk, primary_lba, 8, super) != 0)
        return -4;

    static const u64 mirrors[] = {
        BTRFS_SUPER_LBA1, BTRFS_SUPER_LBA2, BTRFS_SUPER_LBA3
    };
    for (u32 i = 0; i < sizeof(mirrors) / sizeof(mirrors[0]); i++) {
        if (mirrors[i] + BTRFS_SUPER_SIZE > root_bytes)
            continue;
        patch_super(super, mirrors[i], root_bytes);
        u64 lba = root_lba + mirrors[i] / BTRFS_SECTOR;
        if (block_disk_write(disk, lba, 8, super) != 0)
            return -4;
    }
    return 0;
}

int btrfs_install_root(int disk, u64 root_lba, u32 root_sectors)
{
    u8 *blob = NULL;
    u64 blob_size = 0;
    int result = 0;

    if (vfs_read_all(BTRFS_BLOB_PATH, &blob, &blob_size) != 0 || !blob) {
        set_error("embedded btrfs image is missing");
        return -1;
    }
    if (blob_size < BTRFS_BLOB_HEADER || blob_size > BTRFS_BLOB_MAX) {
        set_error("embedded btrfs image has an invalid size");
        result = -1;
        goto out;
    }
    if (memcmp(blob, g_blob_magic, sizeof(g_blob_magic)) != 0) {
        set_error("embedded btrfs image has an invalid header");
        result = -2;
        goto out;
    }
    u32 block_size = get_le32(blob + 8);
    u32 block_count = get_le32(blob + 12);
    u32 present = get_le32(blob + 16);
    u64 template_bytes = get_le64(blob + 24);
    if (block_size != BTRFS_BLOCK || !present ||
        template_bytes != (u64)block_count * BTRFS_BLOCK ||
        BTRFS_BLOB_HEADER + (u64)present * 4 +
                (u64)present * BTRFS_BLOCK > blob_size) {
        set_error("embedded btrfs image is corrupt");
        result = -2;
        goto out;
    }
    /* btrfs stores a sector-aligned device size; partition ends are only
     * guaranteed to be 512-byte aligned. */
    u64 root_bytes = ((u64)root_sectors * BTRFS_SECTOR) & ~4095ULL;
    if (root_bytes < template_bytes) {
        set_error("root partition is smaller than the btrfs seed");
        result = -3;
        goto out;
    }

    const u8 *indexes = blob + BTRFS_BLOB_HEADER;
    const u8 *blocks = indexes + (usize)present * 4;
    for (u32 i = 0; i < present; i++) {
        u32 index = get_le32(indexes + (usize)i * 4);
        if (index >= block_count ||
            write_block(disk, root_lba, index,
                        blocks + (usize)i * BTRFS_BLOCK) != 0) {
            set_error("failed to write the btrfs root image");
            result = -4;
            goto out;
        }
    }

    result = patch_mirrors(disk, root_lba, root_bytes);
    if (result == -4)
        set_error("failed to update the btrfs superblock");
    if (result == 0 && block_disk_flush(disk) != 0) {
        set_error("failed to flush the btrfs root");
        result = -4;
    }

out:
    kfree(blob);
    return result;
}
