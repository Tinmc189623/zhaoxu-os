#ifndef ZHAOXU_GBM_H
#define ZHAOXU_GBM_H

/*
 * Generic Buffer Management for Zhaoxu OS.
 *
 * Buffers are memfd-backed so they can be mapped by the client, handed to a
 * Wayland server over SCM_RIGHTS, or scanned out by the Ring3 display
 * service through the same descriptor.  The surface wrapper models the
 * GBM/EGL swap-chain contract: create, lock the front buffer, release it.
 */

#include "userlib.h"

#define GBM_FORMAT_XRGB8888 0x34325258u
#define GBM_FORMAT_ARGB8888 0x34325241u

#define GBM_BO_USE_SCANOUT      (1u << 0)
#define GBM_BO_USE_RENDERING    (1u << 2)
#define GBM_BO_USE_LINEAR       (1u << 4)

#define GBM_BO_MAP_READ  (1u << 0)
#define GBM_BO_MAP_WRITE (1u << 1)

struct gbm_device;
struct gbm_bo;
struct gbm_surface;

struct gbm_device *gbm_create_device(int fd);
void gbm_device_destroy(struct gbm_device *device);
int gbm_device_get_fd(struct gbm_device *device);

struct gbm_bo *gbm_bo_create(struct gbm_device *device, u32 width, u32 height,
                             u32 format, u32 flags);
void gbm_bo_destroy(struct gbm_bo *bo);
int gbm_bo_get_fd(struct gbm_bo *bo);
u32 gbm_bo_get_stride(struct gbm_bo *bo);
u32 gbm_bo_get_width(struct gbm_bo *bo);
u32 gbm_bo_get_height(struct gbm_bo *bo);
u32 gbm_bo_get_format(struct gbm_bo *bo);
u64 gbm_bo_get_handle(struct gbm_bo *bo);
int gbm_bo_write(struct gbm_bo *bo, const void *buffer, unsigned long count);
void *gbm_bo_map(struct gbm_bo *bo, u32 x, u32 y, u32 width, u32 height,
                 u32 flags, u32 *stride, void **map_data);
void gbm_bo_unmap(struct gbm_bo *bo, void *map_data);

struct gbm_surface *gbm_surface_create(struct gbm_device *device, u32 width,
                                       u32 height, u32 format, u32 flags);
void gbm_surface_destroy(struct gbm_surface *surface);
struct gbm_bo *gbm_surface_lock_front_buffer(struct gbm_surface *surface);
void gbm_surface_release_buffer(struct gbm_surface *surface,
                                struct gbm_bo *bo);
int gbm_surface_has_free_buffers(struct gbm_surface *surface);

#endif
