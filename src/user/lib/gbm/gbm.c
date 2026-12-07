/*
 * Zhaoxu OS - GBM over memfd.
 *
 * A small, allocation-free implementation: device, buffer and surface
 * records come from fixed pools, pixel storage is a memfd that the client
 * maps here and can pass to another process unchanged.
 */
#include "gbm.h"

#define GBM_MAX_DEVICES  4
#define GBM_MAX_BOS      64
#define GBM_MAX_SURFACES 8
#define GBM_SURFACE_BUFFERS 3

#define GBM_DEVICE_MAGIC 0x47424D44u
#define GBM_BO_MAGIC     0x47424D42u
#define GBM_SURFACE_MAGIC 0x47424D53u

struct gbm_device {
    u32 magic;
    int fd;
};

struct gbm_bo {
    u32 magic;
    struct gbm_device *device;
    u32 width;
    u32 height;
    u32 stride;
    u32 format;
    u32 flags;
    int fd;
    u64 size;
    void *mapped;
    void *map_data;
};

struct gbm_surface {
    u32 magic;
    struct gbm_device *device;
    u32 width;
    u32 height;
    u32 format;
    u32 flags;
    struct gbm_bo *buffers[GBM_SURFACE_BUFFERS];
    u32 front;
};

static struct gbm_device g_devices[GBM_MAX_DEVICES];
static struct gbm_bo g_bos[GBM_MAX_BOS];
static struct gbm_surface g_surfaces[GBM_MAX_SURFACES];

static void *zero(void *destination, unsigned long length)
{
    unsigned char *bytes = destination;
    for (unsigned long i = 0; i < length; i++)
        bytes[i] = 0;
    return destination;
}

static void copy(void *destination, const void *source, unsigned long length)
{
    unsigned char *dst = destination;
    const unsigned char *src = source;
    for (unsigned long i = 0; i < length; i++)
        dst[i] = src[i];
}

struct gbm_device *gbm_create_device(int fd)
{
    if (fd < 0)
        return 0;
    for (int i = 0; i < GBM_MAX_DEVICES; i++) {
        if (g_devices[i].magic == GBM_DEVICE_MAGIC)
            continue;
        zero(&g_devices[i], sizeof(g_devices[i]));
        g_devices[i].magic = GBM_DEVICE_MAGIC;
        g_devices[i].fd = fd;
        return &g_devices[i];
    }
    return 0;
}

void gbm_device_destroy(struct gbm_device *device)
{
    if (device && device->magic == GBM_DEVICE_MAGIC)
        device->magic = 0;
}

int gbm_device_get_fd(struct gbm_device *device)
{
    return device && device->magic == GBM_DEVICE_MAGIC ? device->fd : -1;
}

struct gbm_bo *gbm_bo_create(struct gbm_device *device, u32 width, u32 height,
                             u32 format, u32 flags)
{
    if (!device || device->magic != GBM_DEVICE_MAGIC || !width || !height)
        return 0;
    if (width > 8192 || height > 8192)
        return 0;

    int fd = (int)sys_memfd_create("gbm-bo", 0);
    if (fd < 0)
        return 0;
    u64 stride = (u64)width * 4;
    u64 size = stride * height;
    if (sys_ftruncate(fd, size) != 0) {
        sys_close(fd);
        return 0;
    }

    for (int i = 0; i < GBM_MAX_BOS; i++) {
        if (g_bos[i].magic == GBM_BO_MAGIC)
            continue;
        zero(&g_bos[i], sizeof(g_bos[i]));
        g_bos[i].magic = GBM_BO_MAGIC;
        g_bos[i].device = device;
        g_bos[i].width = width;
        g_bos[i].height = height;
        g_bos[i].stride = (u32)stride;
        g_bos[i].format = format;
        g_bos[i].flags = flags;
        g_bos[i].fd = fd;
        g_bos[i].size = size;
        return &g_bos[i];
    }
    sys_close(fd);
    return 0;
}

void gbm_bo_destroy(struct gbm_bo *bo)
{
    if (!bo || bo->magic != GBM_BO_MAGIC)
        return;
    if (bo->mapped)
        sys_munmap(bo->mapped, bo->size);
    if (bo->fd >= 0)
        sys_close(bo->fd);
    bo->magic = 0;
}

int gbm_bo_get_fd(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? bo->fd : -1;
}

u32 gbm_bo_get_stride(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? bo->stride : 0;
}

u32 gbm_bo_get_width(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? bo->width : 0;
}

u32 gbm_bo_get_height(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? bo->height : 0;
}

u32 gbm_bo_get_format(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? bo->format : 0;
}

/* The handle is the backing descriptor; a memfd is already shareable. */
u64 gbm_bo_get_handle(struct gbm_bo *bo)
{
    return bo && bo->magic == GBM_BO_MAGIC ? (u64)(u32)bo->fd : 0;
}

static void *bo_map(struct gbm_bo *bo)
{
    if (bo->mapped)
        return bo->mapped;
    struct zos_mmap_args args;
    args.address = 0;
    args.length = bo->size;
    args.protection = 1 | 2;
    args.flags = 1;
    args.fd = bo->fd;
    args.offset = 0;
    long mapped = sys_mmap(&args);
    if (mapped < 0)
        return 0;
    bo->mapped = (void *)(unsigned long)mapped;
    return bo->mapped;
}

int gbm_bo_write(struct gbm_bo *bo, const void *buffer, unsigned long count)
{
    if (!bo || bo->magic != GBM_BO_MAGIC || !buffer)
        return -1;
    if (count > bo->size)
        count = (unsigned long)bo->size;
    void *pixels = bo_map(bo);
    if (!pixels)
        return -1;
    copy(pixels, buffer, count);
    return 0;
}

/* Map the sub-rectangle; the returned pointer is the rectangle's top-left. */
void *gbm_bo_map(struct gbm_bo *bo, u32 x, u32 y, u32 width, u32 height,
                 u32 flags, u32 *stride, void **map_data)
{
    (void)flags;
    if (!bo || bo->magic != GBM_BO_MAGIC || !width || !height)
        return 0;
    if (x >= bo->width || y >= bo->height)
        return 0;
    if (x + width > bo->width)
        width = bo->width - x;
    if (y + height > bo->height)
        height = bo->height - y;
    void *pixels = bo_map(bo);
    if (!pixels)
        return 0;
    if (stride)
        *stride = bo->stride;
    if (map_data)
        *map_data = bo;
    return (unsigned char *)pixels + (u64)y * bo->stride + (u64)x * 4;
}

void gbm_bo_unmap(struct gbm_bo *bo, void *map_data)
{
    (void)bo;
    (void)map_data;
}

struct gbm_surface *gbm_surface_create(struct gbm_device *device, u32 width,
                                       u32 height, u32 format, u32 flags)
{
    if (!device || device->magic != GBM_DEVICE_MAGIC)
        return 0;
    for (int i = 0; i < GBM_MAX_SURFACES; i++) {
        if (g_surfaces[i].magic == GBM_SURFACE_MAGIC)
            continue;
        zero(&g_surfaces[i], sizeof(g_surfaces[i]));
        g_surfaces[i].magic = GBM_SURFACE_MAGIC;
        g_surfaces[i].device = device;
        g_surfaces[i].width = width;
        g_surfaces[i].height = height;
        g_surfaces[i].format = format;
        g_surfaces[i].flags = flags | GBM_BO_USE_SCANOUT;
        for (int b = 0; b < GBM_SURFACE_BUFFERS; b++) {
            g_surfaces[i].buffers[b] =
                gbm_bo_create(device, width, height, format,
                              g_surfaces[i].flags);
            if (!g_surfaces[i].buffers[b]) {
                for (int j = 0; j < b; j++)
                    gbm_bo_destroy(g_surfaces[i].buffers[j]);
                g_surfaces[i].magic = 0;
                return 0;
            }
        }
        return &g_surfaces[i];
    }
    return 0;
}

void gbm_surface_destroy(struct gbm_surface *surface)
{
    if (!surface || surface->magic != GBM_SURFACE_MAGIC)
        return;
    for (int i = 0; i < GBM_SURFACE_BUFFERS; i++)
        gbm_bo_destroy(surface->buffers[i]);
    surface->magic = 0;
}

struct gbm_bo *gbm_surface_lock_front_buffer(struct gbm_surface *surface)
{
    if (!surface || surface->magic != GBM_SURFACE_MAGIC)
        return 0;
    for (int i = 0; i < GBM_SURFACE_BUFFERS; i++) {
        u32 index = (surface->front + i) % GBM_SURFACE_BUFFERS;
        if (surface->buffers[index] &&
            surface->buffers[index]->magic == GBM_BO_MAGIC) {
            surface->front = index;
            return surface->buffers[index];
        }
    }
    return 0;
}

/* Releasing a buffer returns it to the free set (it is never destroyed). */
void gbm_surface_release_buffer(struct gbm_surface *surface,
                                struct gbm_bo *bo)
{
    (void)surface;
    (void)bo;
}

int gbm_surface_has_free_buffers(struct gbm_surface *surface)
{
    if (!surface || surface->magic != GBM_SURFACE_MAGIC)
        return 0;
    int free_buffers = 0;
    for (int i = 0; i < GBM_SURFACE_BUFFERS; i++)
        if (surface->buffers[i] &&
            surface->buffers[i]->magic == GBM_BO_MAGIC)
            free_buffers++;
    return free_buffers > 0;
}
