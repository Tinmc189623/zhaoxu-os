/*
 * Zhaoxu OS - ZXE v1.1 runtime loading library.
 *
 * Exports the dlopen/dlsym/dlclose surface on top of the kernel's module
 * syscalls.  The library is packed as a version-2 shared ZXE with the soname
 * libzxe.zxe, so applications reach it through the userland linker.
 */
#include <userlib.h>
#include <zxe_format.h>

#define LIBZXE_HANDLES 24

static struct zxe_ld_module g_handles[LIBZXE_HANDLES];

__asm__(
    ".section .zxe.soname,\"\",@progbits\n"
    ".ascii \"\\\"libzxe.zxe\\\"\"\n"
    ".previous\n");

__asm__(
    ".section .zxe.exports,\"\",@progbits\n"
    ".ascii \"["
    "{\\\"name\\\":\\\"zxe_dlopen\\\",\\\"symbol\\\":\\\"zxe_dlopen\\\","
    "\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxe_dlsym\\\",\\\"symbol\\\":\\\"zxe_dlsym\\\","
    "\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxe_dlclose\\\",\\\"symbol\\\":\\\"zxe_dlclose\\\","
    "\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"}"
    "]\"\n"
    ".previous\n");

static int text_equal(const char *a, const char *b)
{
    if (!a || !b)
        return a == b;
    while (*a && *b) {
        if (*a != *b)
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

int zxe_dlopen(const char *path)
{
    struct zxe_ld_module descriptor;
    long handle = syscall3(SYS_ZXE_DLOPEN, (long)path,
                           (long)&descriptor, 0);
    if (handle < 0 || handle >= LIBZXE_HANDLES)
        return -1;
    g_handles[handle] = descriptor;
    return (int)handle;
}

void *zxe_dlsym(int handle, const char *name)
{
    if (handle < 0 || handle >= LIBZXE_HANDLES || !name)
        return 0;
    const struct zxe_ld_module *module = &g_handles[handle];
    if (!module->base || !module->metadata_va)
        return 0;
    const u8 *metadata = (const u8 *)(uintptr_t)module->metadata_va;
    const struct zxe_header *header = (const struct zxe_header *)metadata;
    const struct zxe_directory_entry *directory =
        (const struct zxe_directory_entry *)(metadata +
                                             header->directory_offset);
    const struct zxe_export *exports = 0;
    const u8 *strings = 0;
    u32 export_count = 0;
    u32 string_count = 0;
    for (u32 i = 0; i < header->directory_count; i++) {
        if (directory[i].kind == ZXE_TABLE_EXPORTS) {
            exports = (const struct zxe_export *)(metadata +
                                                  directory[i].offset);
            export_count = directory[i].count;
        } else if (directory[i].kind == ZXE_TABLE_STRINGS) {
            strings = metadata + directory[i].offset;
            string_count = directory[i].count;
        }
    }
    if (!exports || !strings)
        return 0;
    for (u32 i = 0; i < export_count; i++) {
        u32 offset = exports[i].name_offset;
        if (offset >= string_count)
            continue;
        if (text_equal((const char *)(strings + offset), name))
            return (void *)(uintptr_t)(module->base +
                                       exports[i].value_rva);
    }
    return 0;
}

int zxe_dlclose(int handle)
{
    if (handle < 0 || handle >= LIBZXE_HANDLES)
        return -1;
    long result = syscall3(SYS_ZXE_DLCLOSE, handle, 0, 0);
    g_handles[handle].base = 0;
    return (int)result;
}
