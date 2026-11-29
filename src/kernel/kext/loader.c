/*
 * Zhaoxu OS - OS_5P kext loader (rule 50).
 *
 * A kext bundle is a directory with `manifest` and `payload`.  The payload is
 * a statically linked ELF64 executable whose PT_LOAD segments are linked into
 * one fixed 16 MiB slot between the kernel stack window and the kernel heap.
 * Loading therefore maps the segments at their link addresses and needs no
 * relocation; the kext reaches the core only through struct kext_env.
 *
 * The manifest carries:
 *   name=<short name>
 *   abi=OS5P-KEXT-1
 *   slot=<0..7>
 *
 * No file is read while a lock is held, and the entry point runs after every
 * segment is mapped and zeroed.
 */
#include <io287.h>
#include <kext.h>
#include <kprintf.h>
#include <mem.h>
#include <personality_freebsd.h>
#include <string.h>
#include <vfs.h>

#define KEXT_MAX_PAGES (KEXT_PAYLOAD_MAX / PAGE_SIZE)
#define KEXT_MAX_DRIVERS 8
#define KEXT_MANIFEST_ABI "OS5P-KEXT-1"
#define PT_LOAD 1
#define ELF_MAGIC 0x464C457Fu
#define ELFCLASS64 2
#define ELFDATA2LSB 1
#define EM_X86_64 62
#define ET_EXEC 2

struct elf64_header {
    u8 ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u64 entry;
    u64 phoff;
    u64 shoff;
    u32 flags;
    u16 ehsize;
    u16 phentsize;
    u16 phnum;
    u16 shentsize;
    u16 shnum;
    u16 shstrndx;
} __attribute__((packed));

struct elf64_phdr {
    u32 type;
    u32 flags;
    u64 offset;
    u64 vaddr;
    u64 paddr;
    u64 filesz;
    u64 memsz;
    u64 align;
} __attribute__((packed));

struct kext_slot {
    u8 used;
    u8 loaded;
    u8 pad[2];
    u32 page_count;
    u32 driver_count;
    u64 base;
    u64 pages[KEXT_MAX_PAGES];
    const void *drivers[KEXT_MAX_DRIVERS];
    void (*shutdown)(void);
    char name[KEXT_NAME_MAX];
};

static struct kext_slot g_slots[KEXT_MAX_SLOTS];
static u32 g_kext_count;
static u32 g_initialized;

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

static void copy_text(char *dst, u32 capacity, const char *src)
{
    u32 i = 0;
    if (!capacity)
        return;
    while (src && src[i] && i + 1 < capacity) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

/* Parse "<key>=<value>" lines for the three keys the loader needs. */
static void parse_manifest(const char *text, u64 size, char *name, u32 name_cap,
                           int *slot, int *abi_ok)
{
    u64 i = 0;
    *slot = -1;
    *abi_ok = 0;
    while (i < size) {
        const char *line = text + i;
        u64 end = i;
        while (end < size && text[end] != '\n' && text[end] != '\r')
            end++;
        u64 length = end - i;
        if (length >= 4 && line[0] == 'n' && line[1] == 'a' &&
            line[2] == 'm' && line[3] == 'e' && length > 5 && line[4] == '=') {
            char tmp[KEXT_NAME_MAX];
            u64 n = 0;
            for (u64 k = 5; k < length && n + 1 < sizeof(tmp); k++)
                tmp[n++] = line[k];
            tmp[n] = 0;
            copy_text(name, name_cap, tmp);
        } else if (length > 8 && line[0] == 'a' && line[1] == 'b' &&
                   line[2] == 'i' && line[3] == '=') {
            char tmp[24];
            u64 n = 0;
            for (u64 k = 4; k < length && n + 1 < sizeof(tmp); k++)
                tmp[n++] = line[k];
            tmp[n] = 0;
            *abi_ok = text_equal(tmp, KEXT_MANIFEST_ABI);
        } else if (length > 5 && line[0] == 's' && line[1] == 'l' &&
                   line[2] == 'o' && line[3] == 't' && line[4] == '=') {
            int value = 0;
            for (u64 k = 5; k < length && line[k] >= '0' && line[k] <= '9';
                 k++)
                value = value * 10 + (line[k] - '0');
            *slot = value;
        }
        i = end;
        while (i < size && (text[i] == '\n' || text[i] == '\r'))
            i++;
    }
}

static void kext_log(const char *text)
{
    kprintf("[kext] %s", text ? text : "(null)\n");
}

/* Find an existing mapping for one page of this slot. */
static int page_mapped(const struct kext_slot *slot, u64 va)
{
    for (u32 i = 0; i < slot->page_count; i++)
        if (slot->pages[i] == va)
            return 1;
    return 0;
}

/* Allocate and map one page of the image at its link address. */
static int map_image_page(struct kext_slot *slot, u64 va)
{
    if (page_mapped(slot, va))
        return 0;
    if (slot->page_count >= KEXT_MAX_PAGES)
        return -1;
    u64 physical = pmm_alloc_page();
    if (!physical)
        return -1;
    if (vmm_map_page(va, physical, VMM_PRESENT | VMM_WRITABLE) != 0) {
        pmm_free_page(physical);
        return -1;
    }
    slot->pages[slot->page_count++] = va;
    return 0;
}

/* Drop every mapping of a slot and return its physical pages. */
static void unmap_image(struct kext_slot *slot)
{
    for (u32 i = 0; i < slot->page_count; i++) {
        u64 physical = vmm_unmap_page(slot->pages[i]);
        if (physical)
            pmm_free_page(physical);
    }
    slot->page_count = 0;
}

static void unregister_kext_drivers(struct kext_slot *slot)
{
    for (u32 i = 0; i < slot->driver_count; i++) {
        if (slot->drivers[i])
            io287_unregister_driver_force(
                (const struct io287_driver *)slot->drivers[i]);
    }
    slot->driver_count = 0;
}

/* Called through env->register_driver: remember the driver for unload. */
static int kext_register_driver(const void *driver, struct kext_slot *slot)
{
    if (!driver)
        return -1;
    if (slot->driver_count >= KEXT_MAX_DRIVERS)
        return -1;
    /* io287_register_driver() returns the slot index, not a boolean; a kext
     * only needs to know that the driver was accepted. */
    int result = io287_register_driver((const struct io287_driver *)driver);
    if (result < 0)
        return result;
    slot->drivers[slot->driver_count++] = driver;
    return 0;
}

static void kext_set_shutdown(void (*fn)(void), struct kext_slot *slot)
{
    slot->shutdown = fn;
}

/* The per-slot trampoline: struct kext_env has no private context field. */
#define KEXT_ENV_TRAMPOLINE(n)                                                \
    static int kext_register_##n(const void *driver)                          \
    {                                                                         \
        return kext_register_driver(driver, &g_slots[n]);                     \
    }                                                                         \
    static void kext_shutdown_##n(void (*fn)(void))                           \
    {                                                                         \
        kext_set_shutdown(fn, &g_slots[n]);                                   \
    }

KEXT_ENV_TRAMPOLINE(0)
KEXT_ENV_TRAMPOLINE(1)
KEXT_ENV_TRAMPOLINE(2)
KEXT_ENV_TRAMPOLINE(3)
KEXT_ENV_TRAMPOLINE(4)
KEXT_ENV_TRAMPOLINE(5)
KEXT_ENV_TRAMPOLINE(6)
KEXT_ENV_TRAMPOLINE(7)

static int (*const g_register_trampoline[KEXT_MAX_SLOTS])(const void *) = {
    kext_register_0, kext_register_1, kext_register_2, kext_register_3,
    kext_register_4, kext_register_5, kext_register_6, kext_register_7
};

static void (*const g_shutdown_trampoline[KEXT_MAX_SLOTS])(
    void (*)(void)) = {
    kext_shutdown_0, kext_shutdown_1, kext_shutdown_2, kext_shutdown_3,
    kext_shutdown_4, kext_shutdown_5, kext_shutdown_6, kext_shutdown_7
};

int kext_init(void)
{
    for (u32 i = 0; i < KEXT_MAX_SLOTS; i++) {
        g_slots[i].used = 0;
        g_slots[i].loaded = 0;
        g_slots[i].page_count = 0;
        g_slots[i].driver_count = 0;
        g_slots[i].base = KEXT_BASE + (u64)i * KEXT_SLOT_STRIDE;
        g_slots[i].shutdown = 0;
        g_slots[i].name[0] = 0;
        for (u32 d = 0; d < KEXT_MAX_DRIVERS; d++)
            g_slots[i].drivers[d] = 0;
    }
    g_kext_count = 0;
    g_initialized = 1;
    kprintf("[kext] window %llx..%llx, %u slots of %llu MiB\n",
            (unsigned long long)KEXT_BASE,
            (unsigned long long)(KEXT_BASE +
                                 KEXT_MAX_SLOTS * KEXT_SLOT_STRIDE),
            KEXT_MAX_SLOTS, (unsigned long long)(KEXT_SLOT_STRIDE >> 20));
    return 0;
}

int kext_load(const char *bundle_path, int requested_slot)
{
    if (!g_initialized)
        return -1;
    if (!bundle_path)
        return -1;

    char manifest_path[VFS_PATH_MAX];
    char payload_path[VFS_PATH_MAX];
    u32 length = 0;
    while (bundle_path[length] && length + 16 < sizeof(manifest_path)) {
        manifest_path[length] = bundle_path[length];
        payload_path[length] = bundle_path[length];
        length++;
    }
    if (!length)
        return -1;
    copy_text(manifest_path + length, sizeof(manifest_path) - length,
              "/manifest");
    copy_text(payload_path + length, sizeof(payload_path) - length,
              "/payload");

    u8 *manifest = 0;
    u64 manifest_size = 0;
    if (vfs_read_all(manifest_path, &manifest, &manifest_size) != 0 ||
        !manifest || manifest_size == 0 ||
        manifest_size > KEXT_MANIFEST_MAX) {
        kfree(manifest);
        return -2;
    }
    char name[KEXT_NAME_MAX];
    name[0] = 0;
    int slot = -1;
    int abi_ok = 0;
    parse_manifest((const char *)manifest, manifest_size, name, sizeof(name),
                   &slot, &abi_ok);
    kfree(manifest);
    if (!abi_ok) {
        kprintf("[kext] %s: manifest abi is not %s\n", bundle_path,
                KEXT_MANIFEST_ABI);
        return -3;
    }
    if (requested_slot >= 0)
        slot = requested_slot;
    if (slot < 0 || slot >= KEXT_MAX_SLOTS)
        return -3;
    if (g_slots[slot].used)
        return -4;

    u8 *payload = 0;
    u64 payload_size = 0;
    if (vfs_read_all(payload_path, &payload, &payload_size) != 0 ||
        !payload || payload_size < sizeof(struct elf64_header) ||
        payload_size > KEXT_PAYLOAD_MAX) {
        kfree(payload);
        return -2;
    }

    const struct elf64_header *header = (const struct elf64_header *)payload;
    if (*(const u32 *)header->ident != ELF_MAGIC ||
        header->ident[4] != ELFCLASS64 || header->ident[5] != ELFDATA2LSB ||
        header->type != ET_EXEC || header->machine != EM_X86_64) {
        kfree(payload);
        kprintf("[kext] %s: payload is not an ELF64 executable\n",
                bundle_path);
        return -5;
    }
    u64 base = KEXT_BASE + (u64)slot * KEXT_SLOT_STRIDE;
    u64 limit = base + KEXT_SLOT_STRIDE;
    if (header->entry < base || header->entry >= limit ||
        header->phoff + (u64)header->phnum * sizeof(struct elf64_phdr) >
            payload_size) {
        kfree(payload);
        return -5;
    }

    struct kext_slot *state = &g_slots[slot];
    state->base = base;
    state->used = 1;
    state->loaded = 0;
    state->page_count = 0;
    state->driver_count = 0;
    state->shutdown = 0;
    copy_text(state->name, sizeof(state->name),
              name[0] ? name : bundle_path);

    int result = 0;
    const u64 entry_address = header->entry;
    const struct elf64_phdr *phdrs =
        (const struct elf64_phdr *)(payload + header->phoff);
    for (u32 i = 0; i < header->phnum && result == 0; i++) {
        const struct elf64_phdr *ph = &phdrs[i];
        if (ph->type != PT_LOAD || ph->memsz == 0)
            continue;
        if (ph->vaddr < base || ph->vaddr + ph->memsz > limit ||
            ph->vaddr + ph->memsz < ph->vaddr ||
            ph->offset + ph->filesz > payload_size ||
            ph->filesz > ph->memsz) {
            result = -6;
            break;
        }
        u64 first = ph->vaddr & ~(PAGE_SIZE - 1);
        u64 last = (ph->vaddr + ph->memsz + PAGE_SIZE - 1) &
                   ~(PAGE_SIZE - 1);
        for (u64 va = first; va < last && result == 0; va += PAGE_SIZE)
            result = map_image_page(state, va);
        if (result != 0)
            break;
        memcpy((void *)(u64)ph->vaddr, payload + ph->offset, ph->filesz);
        if (ph->memsz > ph->filesz)
            memset((void *)(u64)(ph->vaddr + ph->filesz), 0,
                   ph->memsz - ph->filesz);
    }
    kfree(payload);

    if (result != 0) {
        unmap_image(state);
        state->used = 0;
        kprintf("[kext] %s: cannot map the image\n", bundle_path);
        return result;
    }
    if (!page_mapped(state, entry_address & ~(PAGE_SIZE - 1))) {
        unmap_image(state);
        state->used = 0;
        return -6;
    }

    struct kext_env env;
    memset(&env, 0, sizeof(env));
    env.magic = KEXT_ENV_MAGIC;
    env.abi_version = KEXT_ABI_VERSION;
    env.slot = (u32)slot;
#if FREEBSD_PERSONALITY
    env.core = freebsd_core_services();
#endif
    env.io287 = io287_ops_table();
    env.log = kext_log;
    env.set_shutdown = g_shutdown_trampoline[slot];
    env.register_driver = g_register_trampoline[slot];

    kext_entry_fn entry = (kext_entry_fn)entry_address;
    int status = entry(&env);
    if (status != 0) {
        unregister_kext_drivers(state);
        unmap_image(state);
        state->used = 0;
        kprintf("[kext] %s: entry returned %d\n", bundle_path, status);
        return -7;
    }
    state->loaded = 1;
    g_kext_count++;
    kprintf("[kext] loaded %s in slot %d at %llx\n", state->name, slot,
            (unsigned long long)base);
    return slot;
}

struct kext_scan {
    int loaded;
    int failed;
};

/* One directory entry under /lib/kext: a bundle is loaded by its manifest
 * slot, so a bundle built for an occupied slot is reported and skipped. */
static void kext_scan_entry(const char *name, u64 size, int is_dir,
                            void *context)
{
    struct kext_scan *scan = (struct kext_scan *)context;
    (void)size;
    if (!scan || !is_dir || !name)
        return;
    char path[VFS_PATH_MAX];
    copy_text(path, sizeof(path), "/lib/kext/");
    u32 at = 0;
    while (path[at])
        at++;
    copy_text(path + at, sizeof(path) - at, name);
    int slot = kext_load(path, -1);
    if (slot >= 0)
        scan->loaded++;
    else
        scan->failed++;
}

int kext_load_all(void)
{
    struct kext_scan scan = {0, 0};
    int directory = 0;
    u64 size = 0;
    if (vfs_stat("/lib/kext", &directory, &size) != 0 || !directory)
        return 0;
    if (vfs_list("/lib/kext", kext_scan_entry, &scan) != 0)
        return -1;
    if (scan.loaded || scan.failed)
        kprintf("[kext] boot scan: %d loaded, %d rejected\n", scan.loaded,
                scan.failed);
    return scan.loaded;
}

int kext_unload(int slot)
{
    if (!g_initialized || slot < 0 || slot >= KEXT_MAX_SLOTS)
        return -1;
    struct kext_slot *state = &g_slots[slot];
    if (!state->used)
        return -1;
    if (state->shutdown)
        state->shutdown();
    unregister_kext_drivers(state);
    unmap_image(state);
    state->used = 0;
    state->loaded = 0;
    state->name[0] = 0;
    if (g_kext_count)
        g_kext_count--;
    kprintf("[kext] unloaded slot %d\n", slot);
    return 0;
}

int kext_count(void)
{
    return (int)g_kext_count;
}

int kext_selftest(void)
{
    /* kext_load_all() may already have loaded slot 0 during the boot scan. */
    int slot = kext_load("/lib/kext/selftest.kext", 0);
    if (slot == -4)
        slot = 0;
    else if (slot < 0)
        return slot;
    int started = io287_probe_all();
    int matched = 0;
    for (u32 i = 1; i < io287_device_count(); i++) {
        struct io287_device *dev = io287_device_at(i);
        if (dev && dev->state == IO287_STATE_STARTED) {
            const char *name = io287_driver_name_of(dev);
            if (name && text_equal(name, "kext-selftest"))
                matched++;
        }
    }
    if (!matched)
        return -2;
    kprintf("[kext] selftest driver started %d node(s), probe %d\n", matched,
            started);
    return 0;
}
