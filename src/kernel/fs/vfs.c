/*
 * Zhaoxu OS - virtual file system core.
 *
 * The VFS is a mount table plus a small path-based filesystem interface.  It
 * deliberately stays smaller than a Unix inode/dentry cache: the kernel is a
 * microkernel and the storage-heavy work lives in Ring 3.  Every mounted
 * filesystem receives a path relative to its mount point, so a filesystem
 * never needs to know where it was mounted.
 *
 * Open files keep the resolved filesystem pointer and relative path, which
 * lets reads stream through the filesystem's read callback instead of
 * preloading whole files.  The mount table is fixed-size; mounts are created
 * at boot and by the storage probe, never from an untrusted context.
 */
#include <kprintf.h>
#include <mem.h>
#include <ramfs.h>
#include <string.h>
#include <types.h>
#include <vfs.h>

#include "../proc/process_internal.h"

/* Rule 51: the BSD layer owns VFS.  The personality registers a provider
 * once its vnode layer is up; while the pointer is NULL the core serves the
 * live root. */
static const struct zx_vfs_provider *g_provider;

int vfs_set_provider(const struct zx_vfs_provider *provider)
{
    g_provider = provider;
    return 0;
}

const char *vfs_provider_name(void)
{
    return g_provider ? g_provider->name : "yuanshuo";
}

extern int mntfs_mount_data(void);
extern const char *mntfs_type(void);
extern const char *mntfs_label(void);

struct vfs_mount {
    int used;
    char path[VFS_PATH_MAX];
    char type[24];
    const struct vfs_fs_ops *ops;
    void *private;
};

static struct vfs_mount g_mounts[VFS_MAX_MOUNTS];
static char g_data_type[24];
static char g_data_label[32];

/* Collapse repeated slashes and drop a trailing slash.  Component names are
 * kept literal; a ".." component simply fails lookup in the filesystem rather
 * than being able to escape a mount point. */
static int normalize_path(const char *path, char *out, usize capacity)
{
    if (!path || path[0] != '/' || capacity < 2)
        return -1;
    usize used = 1;
    int last_slash = 1;
    out[0] = '/';

    for (usize i = 1; path[i]; i++) {
        char c = path[i];
        if (c == '/') {
            if (!last_slash) {
                if (used + 1 >= capacity)
                    return -1;
                out[used++] = '/';
                last_slash = 1;
            }
            continue;
        }
        if (used + 1 >= capacity)
            return -1;
        out[used++] = c;
        last_slash = 0;
    }

    while (used > 1 && out[used - 1] == '/')
        used--;
    out[used] = 0;
    return 0;
}

static int path_is_mnt(const char *path)
{
    if (!path || strncmp(path, "/mnt", 4) != 0)
        return 0;
    return path[4] == 0 || path[4] == '/';
}

static int mnt_mount_present(void)
{
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (g_mounts[i].used && strcmp(g_mounts[i].path, "/mnt") == 0)
            return 1;
    }
    return 0;
}

/* Find the longest mount whose path is a component prefix of `path`.  The
 * relative path is copied into `rel` so it remains valid after return.
 * With no storage volume, /mnt is the embedded mirror under /data. */
static const struct vfs_mount *resolve_path(const char *path, char *rel,
                                            usize capacity)
{
    char fallback[VFS_PATH_MAX];
    const char *source = path;
    if (!mnt_mount_present() && path_is_mnt(path)) {
        int written = ksnprintf(fallback, sizeof(fallback), "/data%s",
                                path + 4);
        if (written <= 0 || (usize)written >= sizeof(fallback))
            return NULL;
        source = fallback;
    }

    char normalized[VFS_PATH_MAX];
    if (normalize_path(source, normalized, sizeof(normalized)) != 0)
        return NULL;

    const struct vfs_mount *best = NULL;
    usize best_length = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].used)
            continue;
        usize length = strlen(g_mounts[i].path);
        if (length < best_length)
            continue;
        if (strncmp(normalized, g_mounts[i].path, length) != 0)
            continue;
        if (length > 1 && normalized[length] != 0 &&
            normalized[length] != '/')
            continue;
        best = &g_mounts[i];
        best_length = length;
    }
    if (!best)
        return NULL;

    const char *tail = normalized + best_length;
    while (*tail == '/')
        tail++;
    usize length = strlen(tail);
    if (length + 1 > capacity)
        return NULL;
    memcpy(rel, tail, length + 1);
    return best;
}

int vfs_mount(const char *path, const char *type,
              const struct vfs_fs_ops *ops, void *private)
{
    char normalized[VFS_PATH_MAX];
    if (!ops || !type || !type[0])
        return -1;
    if (normalize_path(path, normalized, sizeof(normalized)) != 0)
        return -1;

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (g_mounts[i].used &&
            strcmp(g_mounts[i].path, normalized) == 0)
            return -1;
    }

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (g_mounts[i].used)
            continue;
        memset(&g_mounts[i], 0, sizeof(g_mounts[i]));
        g_mounts[i].used = 1;
        strncpy(g_mounts[i].path, normalized,
                sizeof(g_mounts[i].path) - 1);
        strncpy(g_mounts[i].type, type, sizeof(g_mounts[i].type) - 1);
        g_mounts[i].ops = ops;
        g_mounts[i].private = private;
        return 0;
    }
    return -1;
}

int vfs_umount(const char *path)
{
    char normalized[VFS_PATH_MAX];
    if (normalize_path(path, normalized, sizeof(normalized)) != 0)
        return -1;
    if (strcmp(normalized, "/") == 0)
        return -1;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].used ||
            strcmp(g_mounts[i].path, normalized) != 0)
            continue;
        memset(&g_mounts[i], 0, sizeof(g_mounts[i]));
        return 0;
    }
    return -1;
}

int vfs_mount_count(void)
{
    int count = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++)
        if (g_mounts[i].used)
            count++;
    return count;
}

static struct vfs_mount *mount_nth(int index)
{
    int seen = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].used)
            continue;
        if (seen++ == index)
            return &g_mounts[i];
    }
    return NULL;
}

const char *vfs_mount_path(int index)
{
    struct vfs_mount *mount = mount_nth(index);
    return mount ? mount->path : NULL;
}

const char *vfs_mount_type(int index)
{
    struct vfs_mount *mount = mount_nth(index);
    return mount ? mount->type : NULL;
}

int vfs_mounts_text(char *buffer, usize capacity)
{
    if (!buffer || !capacity)
        return -1;
    usize used = 0;
    int count = vfs_mount_count();
    for (int i = 0; i < count && used + 1 < capacity; i++) {
        const char *path = vfs_mount_path(i);
        const char *type = vfs_mount_type(i);
        int written = ksnprintf(buffer + used, capacity - used,
                                "%s %s %s 0 0\n", type, type, path);
        if (written <= 0)
            break;
        if ((usize)written >= capacity - used) {
            used = capacity - 1;
            break;
        }
        used += (usize)written;
    }
    if (used < capacity)
        buffer[used] = 0;
    return (int)used;
}

/* Publish the runtime copy of os-release.  Unix systems create
 * /run/os-release from the early boot path; there is no userspace PID 1 yet,
 * so the core copies it once /run is a tmpfs. */
static void publish_run_os_release(void)
{
    static u8 copy[1024];
    u64 size = 0;

    if (vfs_read_into("/etc/os-release", copy, sizeof(copy), &size) == 0 &&
        size > 0 && vfs_write_file("/run/os-release", copy, size) == 0)
        kprintf("[vfs ] /run/os-release published (%llu bytes)\n", size);
    else
        kprintf("[vfs ] /run/os-release unavailable\n");
}

int vfs_init(void)
{
    memset(g_mounts, 0, sizeof(g_mounts));
    /* Open-file tables live in each process and start zeroed there. */
    g_data_type[0] = 0;
    g_data_label[0] = 0;

    if (ramfs_init() != 0)
        return -1;
    if (rootfs_mount() != 0)
        return -1;

    tmpfs_mount("/tmp", "tmpfs");
    tmpfs_mount("/run", "tmpfs");
    publish_run_os_release();
    ramfs_mount_at("/ram", "ramfs");
    procfs_mount();
    sysfs_mount();
    debugfs_mount();
    efivarfs_mount();
    overlayfs_mount();
    ecryptfs_mount();
    return 0;
}

int vfs_mount_data(void)
{
    if (mntfs_mount_data() != 0)
        return -1;
    const char *type = mntfs_type();
    const char *label = mntfs_label();
    strncpy(g_data_type, type ? type : "storage",
            sizeof(g_data_type) - 1);
    g_data_type[sizeof(g_data_type) - 1] = 0;
    strncpy(g_data_label, label ? label : "",
            sizeof(g_data_label) - 1);
    g_data_label[sizeof(g_data_label) - 1] = 0;
    return 0;
}

#define VFS_LIST_SEEN 16

struct list_seen {
    vfs_list_cb callback;
    void *context;
    int count;
    char names[VFS_LIST_SEEN][VFS_PATH_MAX];
};

static void list_seen_emit(const char *name, u64 size, int is_dir,
                           void *context)
{
    struct list_seen *seen = context;
    if (!name || !name[0])
        return;
    if (seen->count >= VFS_LIST_SEEN) {
        seen->callback(name, size, is_dir, seen->context);
        return;
    }
    for (int i = 0; i < seen->count; i++)
        if (strcmp(seen->names[i], name) == 0)
            return;
    strncpy(seen->names[seen->count], name,
            sizeof(seen->names[0]) - 1);
    seen->count++;
    seen->callback(name, size, is_dir, seen->context);
}

/* A mount point is a directory in its parent even though the parent
 * filesystem has no node for it.  Emit direct mount children so listing "/"
 * shows /proc, /sys, /tmp and friends. */
static int list_mount_children(const char *normalized,
                               struct list_seen *seen)
{
    int emitted = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].used || strcmp(g_mounts[i].path, "/") == 0)
            continue;
        char parent[VFS_PATH_MAX];
        strncpy(parent, g_mounts[i].path, sizeof(parent) - 1);
        parent[sizeof(parent) - 1] = 0;
        char *slash = strrchr(parent, '/');
        if (!slash)
            continue;
        const char *base;
        if (slash == parent) {
            parent[1] = 0;
            base = slash + 1;
        } else {
            *slash = 0;
            base = slash + 1;
        }
        if (!base[0] || strcmp(parent, normalized) != 0)
            continue;
        list_seen_emit(base, 0, 1, seen);
        emitted = 1;
    }
    return emitted;
}

int vfs_list(const char *path, vfs_list_cb callback, void *context)
{
    if (g_provider && g_provider->list)
        return g_provider->list(path, (zx_list_fn)callback, context);
    char normalized[VFS_PATH_MAX];
    char rel[VFS_PATH_MAX];
    if (!callback ||
        normalize_path(path, normalized, sizeof(normalized)) != 0)
        return -1;
    const struct vfs_mount *mount =
        resolve_path(normalized, rel, sizeof(rel));
    if (!mount || !mount->ops->list)
        return -1;

    struct list_seen seen;
    memset(&seen, 0, sizeof(seen));
    seen.callback = callback;
    seen.context = context;

    int result = mount->ops->list(mount->private, rel,
                                  list_seen_emit, &seen);
    int mounts = list_mount_children(normalized, &seen);
    return (result == 0 || mounts) ? 0 : -1;
}

int vfs_stat(const char *path, int *is_dir, u64 *size)
{
    if (g_provider && g_provider->stat)
        return g_provider->stat(path, is_dir, (zx_u64 *)size);
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->stat)
        return -1;
    return mount->ops->stat(mount->private, rel, is_dir, size);
}

int vfs_read_all(const char *path, u8 **buffer, u64 *size)
{
    if (!buffer || !size)
        return -1;
    int is_dir = 0;
    u64 total = 0;
    if (vfs_stat(path, &is_dir, &total) != 0 || is_dir)
        return -1;
    if (total > 16u * 1024u * 1024u)
        return -1;

    u8 *data = kmalloc(total ? (usize)total : 1);
    if (!data)
        return -1;

    if (g_provider && g_provider->read_at) {
        zx_u64 got = 0;
        int rc = g_provider->read_at(path, 0, data, total, &got);
        if (rc != 0 || got != total) {
            kfree(data);
            return -1;
        }
        *buffer = data;
        *size = total;
        return 0;
    }

    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->read) {
        kfree(data);
        return -1;
    }

    u64 offset = 0;
    while (offset < total) {
        u64 got = 0;
        if (mount->ops->read(mount->private, rel, offset, data + offset,
                             total - offset, &got) != 0 || !got)
            break;
        offset += got;
    }
    if (offset != total) {
        kfree(data);
        return -1;
    }
    *buffer = data;
    *size = total;
    return 0;
}

int vfs_read_at(const char *path, u64 offset, u8 *dst, u64 cap,
                u64 *read_out)
{
    if (!dst && cap)
        return -1;
    if (g_provider && g_provider->read_at) {
        zx_u64 got = 0;
        int rc = g_provider->read_at(path, offset, dst, cap, &got);
        if (rc == 0 && read_out)
            *read_out = got;
        return rc;
    }
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->read)
        return -1;
    u64 got = 0;
    if (mount->ops->read(mount->private, rel, offset, dst, cap,
                         &got) != 0)
        return -1;
    if (read_out)
        *read_out = got;
    return 0;
}

int vfs_read_into(const char *path, u8 *dst, u64 cap, u64 *read_out)
{
    if (!dst && cap)
        return -1;
    if (g_provider && g_provider->read_at) {
        u64 offset = 0;
        while (offset < cap) {
            zx_u64 got = 0;
            if (g_provider->read_at(path, offset, dst + offset, cap - offset,
                                     &got) != 0 || !got)
                break;
            offset += got;
        }
        if (read_out)
            *read_out = offset;
        return offset ? 0 : -1;
    }
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->read)
        return -1;

    u64 offset = 0;
    while (offset < cap) {
        u64 got = 0;
        if (mount->ops->read(mount->private, rel, offset, dst + offset,
                             cap - offset, &got) != 0)
            return -1;
        if (!got)
            break;
        offset += got;
    }
    if (read_out)
        *read_out = offset;
    return 0;
}

int vfs_write_file(const char *path, const u8 *data, u64 size)
{
    if (g_provider && g_provider->write_file)
        return g_provider->write_file(path, data, size);
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->write || !rel[0])
        return -1;
    return mount->ops->write(mount->private, rel, data, size);
}

int vfs_unlink(const char *path)
{
    if (g_provider && g_provider->unlink)
        return g_provider->unlink(path);
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->unlink || !rel[0])
        return -1;
    return mount->ops->unlink(mount->private, rel);
}

int vfs_mkdir(const char *path)
{
    if (g_provider) {
        if (!g_provider->mkdir)
            return -1;
        return g_provider->mkdir(path);
    }
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->mkdir || !rel[0])
        return -1;
    return mount->ops->mkdir(mount->private, rel);
}

int vfs_rmdir(const char *path)
{
    if (g_provider) {
        if (!g_provider->rmdir)
            return -1;
        return g_provider->rmdir(path);
    }
    char rel[VFS_PATH_MAX];
    const struct vfs_mount *mount = resolve_path(path, rel, sizeof(rel));
    if (!mount || !mount->ops->rmdir || !rel[0])
        return -1;
    return mount->ops->rmdir(mount->private, rel);
}

int vfs_rename(const char *from, const char *to)
{
    if (g_provider) {
        if (!g_provider->rename)
            return -1;
        return g_provider->rename(from, to);
    }
    char from_rel[VFS_PATH_MAX];
    char to_rel[VFS_PATH_MAX];
    const struct vfs_mount *from_mount =
        resolve_path(from, from_rel, sizeof(from_rel));
    const struct vfs_mount *to_mount = resolve_path(to, to_rel, sizeof(to_rel));
    if (!from_mount || from_mount != to_mount || !from_mount->ops->rename ||
        !from_rel[0] || !to_rel[0])
        return -1;
    return from_mount->ops->rename(from_mount->private, from_rel, to_rel);
}

/* Open `path` into the caller's own descriptor table.  Directories are
 * accepted (openat(O_DIRECTORY) needs it); vfs_read rejects them. */
int vfs_open(struct process *process, const char *path)
{
    if (!process)
        return -1;
    char normalized[VFS_PATH_MAX];
    char rel[VFS_PATH_MAX];
    if (normalize_path(path, normalized, sizeof(normalized)) != 0)
        return -1;
    const struct vfs_mount *mount =
        resolve_path(normalized, rel, sizeof(rel));
    if (!mount || !mount->ops->read || !mount->ops->stat)
        return -1;

    int is_dir = 0;
    u64 size = 0;
    if (mount->ops->stat(mount->private, rel, &is_dir, &size) != 0)
        return -1;

    for (int i = 0; i < VFS_MAX_FILES; i++) {
        struct vfs_file *file = &process->vfs_files[i];
        if (file->used)
            continue;
        memset(file, 0, sizeof(*file));
        file->used = 1;
        file->is_dir = is_dir;
        file->ops = mount->ops;
        file->private = mount->private;
        strncpy(file->path, normalized, sizeof(file->path) - 1);
        strncpy(file->rel, rel, sizeof(file->rel) - 1);
        file->size = size;
        file->offset = 0;
        return i + VFS_FD_BASE;
    }
    return -1;
}

/* Open for writing.  The filesystem write callback replaces the whole file,
 * so O_CREAT materializes an empty node and O_TRUNC resets it; vfs_write()
 * then rebuilds the file content around each write. */
int vfs_open_write(struct process *process, const char *path, int create,
                   int truncate, int append)
{
    if (!process)
        return -1;
    char normalized[VFS_PATH_MAX];
    char rel[VFS_PATH_MAX];
    if (normalize_path(path, normalized, sizeof(normalized)) != 0)
        return -1;
    const struct vfs_mount *mount =
        resolve_path(normalized, rel, sizeof(rel));
    if (!mount || !mount->ops->write || !mount->ops->stat)
        return -1;

    int is_dir = 0;
    u64 size = 0;
    if (mount->ops->stat(mount->private, rel, &is_dir, &size) != 0) {
        if (!create)
            return -1;
        if (mount->ops->write(mount->private, rel, NULL, 0) != 0)
            return -1;
        is_dir = 0;
        size = 0;
    }
    if (is_dir)
        return -1;
    if (truncate) {
        if (mount->ops->write(mount->private, rel, NULL, 0) != 0)
            return -1;
        size = 0;
    }

    for (int i = 0; i < VFS_MAX_FILES; i++) {
        struct vfs_file *file = &process->vfs_files[i];
        if (file->used)
            continue;
        memset(file, 0, sizeof(*file));
        file->used = 1;
        file->writable = 1;
        file->append = append != 0;
        file->ops = mount->ops;
        file->private = mount->private;
        strncpy(file->path, normalized, sizeof(file->path) - 1);
        strncpy(file->rel, rel, sizeof(file->rel) - 1);
        file->size = size;
        file->offset = 0;
        return i + VFS_FD_BASE;
    }
    return -1;
}

static struct vfs_file *file_lookup(struct process *process, int fd)
{
    if (!process || fd < VFS_FD_BASE)
        return NULL;
    int index = fd - VFS_FD_BASE;
    if (index < 0 || index >= VFS_MAX_FILES || !process->vfs_files[index].used)
        return NULL;
    return &process->vfs_files[index];
}

/* Reposition a VFS descriptor.  Only regular-file backends carry a size;
 * seeking past the end is rejected so callers cannot create holes. */
long vfs_seek(struct process *process, int fd, long offset, int whence)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file)
        return -1;

    i64 base;
    if (whence == 0)
        base = 0;
    else if (whence == 1)
        base = (i64)file->offset;
    else if (whence == 2)
        base = (i64)file->size;
    else
        return -1;

    i64 target = base + offset;
    /* A directory position is an opaque cookie, not a byte bound. */
    if (target < 0 || (!file->is_dir && (u64)target > file->size))
        return -1;
    file->offset = (u64)target;
    return (long)target;
}

long vfs_read(struct process *process, int fd, void *buffer, u64 count)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file || !buffer || file->is_dir)
        return -1;
    if (!file->ops || !file->ops->read)
        return -1;
    if (file->offset >= file->size)
        return 0;
    if (count > file->size - file->offset)
        count = file->size - file->offset;

    u64 got = 0;
    if (file->ops->read(file->private, file->rel, file->offset, buffer,
                        count, &got) != 0)
        return -1;
    file->offset += got;
    return (long)got;
}

/* Write at the descriptor position (end of file under O_APPEND).  Because
 * the backend replaces the whole file, the existing bytes are read back and
 * only the written range is replaced; files stay within VFS_WRITE_MAX. */
long vfs_write(struct process *process, int fd, const void *buffer,
               u64 count)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file || !buffer || file->is_dir || !file->writable)
        return -1;
    if (count == 0)
        return 0;
    if (!file->ops || !file->ops->write || !file->ops->read)
        return -1;

    u64 offset = file->append ? file->size : file->offset;
    if (count > VFS_WRITE_MAX || offset > VFS_WRITE_MAX ||
        offset + count > VFS_WRITE_MAX)
        return -1;

    u64 total = file->size > offset + count ? file->size : offset + count;
    if (total > VFS_WRITE_MAX)
        return -1;

    u8 *data = kmalloc((usize)total);
    if (!data)
        return -1;
    memset(data, 0, (usize)total);
    if (file->size) {
        u64 got = 0;
        if (file->ops->read(file->private, file->rel, 0, data,
                            file->size, &got) != 0 || got != file->size) {
            kfree(data);
            return -1;
        }
    }
    memcpy(data + offset, buffer, (usize)count);
    int status = file->ops->write(file->private, file->rel, data,
                                  (usize)total);
    kfree(data);
    if (status != 0)
        return -1;
    file->size = total;
    file->offset = offset + count;
    return (long)count;
}

/* Positional read: the descriptor offset is left untouched. */
long vfs_pread(struct process *process, int fd, void *buffer, u64 count,
               u64 offset)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file || !buffer || file->is_dir)
        return -1;
    if (!file->ops || !file->ops->read)
        return -1;
    if (offset >= file->size)
        return 0;
    if (count > file->size - offset)
        count = file->size - offset;
    u64 got = 0;
    if (file->ops->read(file->private, file->rel, offset, buffer, count,
                        &got) != 0)
        return -1;
    return (long)got;
}

/* Positional write: same splice-and-commit path as vfs_write, no seek. */
long vfs_pwrite(struct process *process, int fd, const void *buffer,
                u64 count, u64 offset)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file || !buffer || file->is_dir || !file->writable)
        return -1;
    if (count == 0)
        return 0;
    if (!file->ops || !file->ops->write || !file->ops->read)
        return -1;
    if (count > VFS_WRITE_MAX || offset > VFS_WRITE_MAX ||
        offset + count > VFS_WRITE_MAX)
        return -1;
    u64 total = file->size > offset + count ? file->size : offset + count;
    if (total > VFS_WRITE_MAX)
        return -1;
    u8 *data = kmalloc((usize)total);
    if (!data)
        return -1;
    memset(data, 0, (usize)total);
    if (file->size) {
        u64 got = 0;
        if (file->ops->read(file->private, file->rel, 0, data, file->size,
                            &got) != 0 || got != file->size) {
            kfree(data);
            return -1;
        }
    }
    memcpy(data + offset, buffer, (usize)count);
    int status = file->ops->write(file->private, file->rel, data,
                                  (usize)total);
    kfree(data);
    if (status != 0)
        return -1;
    file->size = total;
    return (long)count;
}

int vfs_close(struct process *process, int fd)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file)
        return -1;
    memset(file, 0, sizeof(*file));
    return 0;
}

void vfs_close_all(struct process *process)
{
    if (process)
        memset(process->vfs_files, 0, sizeof(process->vfs_files));
}

/* fstat() for an open descriptor: identity of the file as opened. */
int vfs_fstat(struct process *process, int fd, int *is_dir, u64 *size,
              char *path, usize capacity)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file)
        return -1;
    if (is_dir)
        *is_dir = file->is_dir;
    if (size)
        *size = file->size;
    if (path && capacity) {
        usize length = strlen(file->path);
        if (length + 1 > capacity)
            return -1;
        memcpy(path, file->path, length + 1);
    }
    return 0;
}

int vfs_fd_path(struct process *process, int fd, char *out, usize capacity)
{
    return vfs_fstat(process, fd, NULL, NULL, out, capacity);
}

struct dir_entry_lookup {
    u64 index;
    u64 wanted;
    char *name;
    usize capacity;
    int is_dir;
    u64 size;
    int found;
};

static void dir_entry_emit(const char *name, u64 size, int is_dir,
                           void *context)
{
    struct dir_entry_lookup *lookup = context;
    if (lookup->found)
        return;
    if (lookup->index == lookup->wanted) {
        strncpy(lookup->name, name, lookup->capacity - 1);
        lookup->name[lookup->capacity - 1] = 0;
        lookup->is_dir = is_dir;
        lookup->size = size;
        lookup->found = 1;
    }
    lookup->index++;
}

/* Return the index-th directory entry (0-based, readdir order).  1 on
 * success, 0 at the end, -1 when the descriptor is not a directory. */
int vfs_dir_entry(struct process *process, int fd, u64 index, char *name,
                  usize capacity, int *is_dir, u64 *size)
{
    struct vfs_file *file = file_lookup(process, fd);
    if (!file || !file->is_dir || !name || capacity < 2)
        return -1;

    struct dir_entry_lookup lookup;
    lookup.index = 0;
    lookup.wanted = index;
    lookup.name = name;
    lookup.capacity = capacity;
    lookup.is_dir = 0;
    lookup.size = 0;
    lookup.found = 0;
    if (vfs_list(file->path, dir_entry_emit, &lookup) != 0 && !lookup.found)
        return -1;
    if (!lookup.found)
        return 0;
    if (is_dir)
        *is_dir = lookup.is_dir;
    if (size)
        *size = lookup.size;
    return 1;
}

int vfs_data_mounted(void)
{
    return g_data_type[0] != 0;
}

const char *vfs_data_fs(void)
{
    return g_data_type[0] ? g_data_type : NULL;
}

int vfs_data_fallback(void)
{
    if (g_data_type[0])
        return 0;
    int is_dir = 0;
    return vfs_stat("/data", &is_dir, NULL) == 0 && is_dir;
}

const char *vfs_data_label(void)
{
    return g_data_label[0] ? g_data_label : NULL;
}
