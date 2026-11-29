/*
 * Zhaoxu OS - minimal libblkid surface for the host mkfs.btrfs build.
 *
 * mkfs.btrfs links the device-scan helpers but formats the file it is given
 * directly, so the probe entry points are inert here.  The functions exist
 * so the Fedora sources link unchanged (rule 39); callers treat a NULL probe
 * as "no cached metadata" and continue.
 */
#ifndef ZHAOXU_BTRFS_HOST_BLKID_H
#define ZHAOXU_BTRFS_HOST_BLKID_H

#include <sys/types.h>

typedef struct blkid_struct_cache *blkid_cache;
typedef struct blkid_struct_dev *blkid_dev;
typedef struct blkid_struct_dev_iterate *blkid_dev_iterate;
typedef struct blkid_struct_probe *blkid_probe;
typedef off_t blkid_loff_t;

int blkid_get_cache(blkid_cache *cache, const char *filename);
void blkid_put_cache(blkid_cache cache);
int blkid_probe_all(blkid_cache cache);
blkid_dev_iterate blkid_dev_iterate_begin(blkid_cache cache);
int blkid_dev_next(blkid_dev_iterate iter, blkid_dev *dev);
void blkid_dev_iterate_end(blkid_dev_iterate iter);
const char *blkid_dev_devname(blkid_dev dev);
blkid_dev blkid_verify(blkid_cache cache, blkid_dev dev);
int blkid_dev_set_search(blkid_dev_iterate iter, char *search_type,
                         char *search_value);
blkid_probe blkid_new_probe(void);
void blkid_free_probe(blkid_probe pr);
int blkid_probe_set_device(blkid_probe pr, int fd, off_t off, size_t size);
int blkid_probe_enable_partitions(blkid_probe pr, int flg);
int blkid_do_fullprobe(blkid_probe pr);
int blkid_probe_lookup_value(blkid_probe pr, const char *name,
                             const char **value, size_t *len);
int blkid_probe_get_devno(blkid_probe pr);
off_t blkid_probe_get_size(blkid_probe pr);
blkid_probe blkid_new_probe_from_filename(const char *filename);
int blkid_get_library_version(const char **version,
                              const char **date);
int blkid_devno_to_wholedisk(dev_t devno, char *diskname, size_t len,
                             dev_t *diskdevno);

#endif
