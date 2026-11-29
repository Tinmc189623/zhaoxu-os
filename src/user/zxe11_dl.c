/*
 * ZXE v1.1 dlopen/dlsym/dlclose smoke test: imports the runtime-loading API
 * from libzxe.zxe, opens libztest.zxe, resolves ztest_value and checks 42.
 */
#include "userlib.h"

__asm__(
    ".section .zxe.deps,\"\",@progbits\n"
    ".ascii \"[{\\\"name\\\":\\\"libzxe.zxe\\\",\\\"abi_major\\\":1}]\"\n"
    ".previous\n");

__asm__(
    ".section .zxe.imports,\"\",@progbits\n"
    ".ascii \"["
    "{\\\"dependency_index\\\":0,\\\"name\\\":\\\"zxe_dlopen\\\","
    "\\\"abi_major\\\":1},"
    "{\\\"dependency_index\\\":0,\\\"name\\\":\\\"zxe_dlsym\\\","
    "\\\"abi_major\\\":1},"
    "{\\\"dependency_index\\\":0,\\\"name\\\":\\\"zxe_dlclose\\\","
    "\\\"abi_major\\\":1}"
    "]\"\n"
    ".previous\n");

extern int zxe_dlopen(const char *path);
extern void *zxe_dlsym(int handle, const char *name);
extern int zxe_dlclose(int handle);

int user_main(long *stack)
{
    (void)stack;
    int handle = zxe_dlopen("/lib/libztest.zxe");
    if (handle < 0) {
        u_puts("[zxedl] dlopen failed\n");
        return 1;
    }
    int (*value)(void) = (int (*)(void))zxe_dlsym(handle, "ztest_value");
    if (!value) {
        u_puts("[zxedl] dlsym failed\n");
        zxe_dlclose(handle);
        return 1;
    }
    int result = value();
    u_puts("[zxedl] dlopen/dlsym ztest_value() = ");
    u_putn((long)result);
    u_puts("\n");
    zxe_dlclose(handle);
    return result == 42 ? 0 : 1;
}
