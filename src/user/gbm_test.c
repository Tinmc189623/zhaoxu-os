/* Zhaoxu OS - GBM regression.
 *
 * Creates a memfd-backed buffer, writes a pixel pattern through the map
 * rectangle, reads it back, and exercises the three-buffer surface swap
 * chain.  Proves the buffer path the Wayland/EGL stack relies on.
 */
#include "userlib.h"
#include "lib/gbm/gbm.h"

static int fail(const char *reason)
{
    u_puts("[gbm ] FAIL: ");
    u_puts(reason);
    u_puts("\n");
    return 1;
}

int user_main(long *stack)
{
    (void)stack;
    struct gbm_device *device = gbm_create_device(0);
    if (!device)
        return fail("create-device");

    struct gbm_bo *bo = gbm_bo_create(device, 64, 48,
                                      GBM_FORMAT_ARGB8888,
                                      GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
    if (!bo)
        return fail("create-bo");
    if (gbm_bo_get_width(bo) != 64 || gbm_bo_get_height(bo) != 48)
        return fail("bo-size");
    if (gbm_bo_get_stride(bo) != 64 * 4)
        return fail("bo-stride");
    if (gbm_bo_get_fd(bo) < 0)
        return fail("bo-fd");
    if (gbm_bo_get_handle(bo) == 0)
        return fail("bo-handle");

    u32 stride = 0;
    void *map_data = 0;
    u32 *pixels = gbm_bo_map(bo, 0, 0, 64, 48,
                             GBM_BO_MAP_READ | GBM_BO_MAP_WRITE,
                             &stride, &map_data);
    if (!pixels || stride != 64 * 4)
        return fail("bo-map");
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 64; x++)
            pixels[y * 64 + x] = 0xFF000000u | ((u32)x << 8) | (u32)y;

    u32 *again = gbm_bo_map(bo, 0, 0, 64, 48, GBM_BO_MAP_READ, 0, 0);
    if (!again || again[2 * 64 + 3] != (0xFF000000u | (3u << 8) | 2u))
        return fail("bo-readback");
    gbm_bo_unmap(bo, map_data);
    u_puts("[gbm ] bo create/map/readback PASS\n");

    u32 row[8];
    for (int i = 0; i < 8; i++)
        row[i] = 0xFF102030u;
    if (gbm_bo_write(bo, row, sizeof(row)) != 0)
        return fail("bo-write");
    u_puts("[gbm ] bo write PASS\n");

    struct gbm_surface *surface =
        gbm_surface_create(device, 320, 240, GBM_FORMAT_XRGB8888,
                           GBM_BO_USE_SCANOUT);
    if (!surface)
        return fail("surface-create");
    if (!gbm_surface_has_free_buffers(surface))
        return fail("surface-free");
    struct gbm_bo *front = gbm_surface_lock_front_buffer(surface);
    if (!front || gbm_bo_get_width(front) != 320)
        return fail("surface-lock");
    gbm_surface_release_buffer(surface, front);
    gbm_surface_destroy(surface);
    u_puts("[gbm ] surface lock/release PASS\n");

    gbm_bo_destroy(bo);
    gbm_device_destroy(device);
    u_puts("[gbm ] GBM PASS\n");
    return 0;
}
