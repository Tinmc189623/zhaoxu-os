/*
 * Zhaoxu OS - kext loader self test.
 *
 * A real OS_5P kext: linked at KEXT_BASE, loaded by kernel/kext/loader.c from
 * /lib/kext/selftest.kext, and reaching the core only through struct
 * kext_env.  It registers one driver family that claims a PCI host bridge
 * (class 06/00/00) and marks it, which proves matching and start run from
 * extension code.
 */
#include <io287.h>
#include <kext.h>

static struct kext_env *g_env;

static int selftest_probe(struct io287_device *dev)
{
    return dev && dev->class_code == 0x060000 ? 0 : -1;
}

static int selftest_start(struct io287_device *dev)
{
    if (!g_env || !dev)
        return -1;
    dev->driver_data = 0x4B455854ULL; /* "KEXT" */
    g_env->log("kext-selftest: host bridge claimed\n");
    return 0;
}

static void selftest_stop(struct io287_device *dev)
{
    if (dev)
        dev->driver_data = 0;
}

static void selftest_shutdown(void)
{
    if (g_env)
        g_env->log("kext-selftest: shutdown\n");
}

/* A high priority keeps the synthetic family above a generic host-bridge
 * driver that may be registered later. */
static const struct io287_personality g_personality = {
    0xFFFFFFu, 0x060000u, IO287_ANY_ID, IO287_ANY_ID, IO287_CLASS_BUS,
    0x800u, 0
};

static const struct io287_driver g_driver = {
    "kext-selftest",
    &g_personality,
    1,
    IO287_CLASS_BUS,
    selftest_probe,
    selftest_start,
    selftest_stop,
    0,
    0,
    0
};

int kext_main(struct kext_env *env)
{
    if (!env || env->magic != KEXT_ENV_MAGIC ||
        env->abi_version != KEXT_ABI_VERSION || !env->io287)
        return -1;
    g_env = env;
    env->log("kext-selftest: entry\n");
    env->set_shutdown(selftest_shutdown);
    if (!env->register_driver)
        return -1;
    if (env->register_driver(&g_driver) < 0)
        return -1;
    return 0;
}
