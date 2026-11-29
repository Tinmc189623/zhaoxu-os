/*
 * Zhaoxu OS - inert libblkid surface for the host mkfs.btrfs build.
 *
 * mkfs.btrfs formats the path it was given and never needs a blkid cache.
 * These entry points return "not found" so the Fedora objects link and the
 * device-scan code takes its no-cache path.
 */
#include <blkid/blkid.h>

#include <stddef.h>

int blkid_get_cache(blkid_cache *cache, const char *filename)
{
    (void)filename;
    if (cache)
        *cache = NULL;
    return -1;
}

void blkid_put_cache(blkid_cache cache)
{
    (void)cache;
}

int blkid_probe_all(blkid_cache cache)
{
    (void)cache;
    return -1;
}

blkid_dev_iterate blkid_dev_iterate_begin(blkid_cache cache)
{
    (void)cache;
    return NULL;
}

int blkid_dev_next(blkid_dev_iterate iter, blkid_dev *dev)
{
    (void)iter;
    (void)dev;
    return -1;
}

void blkid_dev_iterate_end(blkid_dev_iterate iter)
{
    (void)iter;
}

const char *blkid_dev_devname(blkid_dev dev)
{
    (void)dev;
    return NULL;
}

blkid_dev blkid_verify(blkid_cache cache, blkid_dev dev)
{
    (void)cache;
    (void)dev;
    return NULL;
}

int blkid_dev_set_search(blkid_dev_iterate iter, char *type, char *value)
{
    (void)iter;
    (void)type;
    (void)value;
    return -1;
}

struct blkid_struct_probe {
    int unused;
};

/* A non-NULL opaque probe makes btrfs_wipe_existing_sb take its
 * "nothing found" soft-error path instead of failing mkfs outright. */
static struct blkid_struct_probe g_dummy_probe;

blkid_probe blkid_new_probe(void)
{
    return &g_dummy_probe;
}

void blkid_free_probe(blkid_probe pr)
{
    (void)pr;
}

int blkid_probe_set_device(blkid_probe pr, int fd, off_t off, size_t size)
{
    (void)pr;
    (void)fd;
    (void)off;
    (void)size;
    return 0;
}

int blkid_probe_enable_partitions(blkid_probe pr, int flag)
{
    (void)pr;
    (void)flag;
    return -1;
}

int blkid_do_fullprobe(blkid_probe pr)
{
    (void)pr;
    return -1;
}

int blkid_probe_lookup_value(blkid_probe pr, const char *name,
                             const char **value, size_t *len)
{
    (void)pr;
    (void)name;
    (void)value;
    (void)len;
    return -1;
}

int blkid_probe_get_devno(blkid_probe pr)
{
    (void)pr;
    return -1;
}

off_t blkid_probe_get_size(blkid_probe pr)
{
    (void)pr;
    return -1;
}

blkid_probe blkid_new_probe_from_filename(const char *filename)
{
    (void)filename;
    return &g_dummy_probe;
}

int blkid_get_library_version(const char **version, const char **date)
{
    if (version)
        *version = "2.41.0";
    if (date)
        *date = "UNKNOWN";
    return 2;
}

int blkid_devno_to_wholedisk(dev_t devno, char *name, size_t len,
                             dev_t *diskdevno)
{
    (void)devno;
    if (name && len)
        name[0] = 0;
    if (diskdevno)
        *diskdevno = devno;
    return -1;
}
