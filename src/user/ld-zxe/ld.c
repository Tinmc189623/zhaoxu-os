/*
 * Zhaoxu OS - ZXE v1.1 userland dynamic linker.
 *
 * The kernel maps every module, applies data relocations and hands over the
 * module table at ZXE_HANDSHAKE_VA.  This linker installs one `push index;
 * jmp resolver` stub per function import, seals the stub page RX, and jumps
 * to the program entry with the original stack.  The first call through a
 * stub resolves the symbol, writes the GOT and jumps to it.
 */
#include <userlib.h>
#include <zxe_format.h>

#define LD_MAX_MODULES 66
#define LD_MAX_SLOTS 16384
#define LD_STUB_SIZE 16
#define LD_PAGE 4096u

struct ld_module {
    struct zxe_ld_module descriptor;
    const struct zxe_header *header;
    const u8 *tables[ZXE_TABLE_COUNT + 1];
    u32 counts[ZXE_TABLE_COUNT + 1];
};

struct ld_slot {
    u64 got;
    u32 module;
    u32 import;
};

static struct ld_module g_modules[LD_MAX_MODULES];
static u32 g_module_count;
static struct ld_slot g_slots[LD_MAX_SLOTS];
static u32 g_slot_count;

extern void zxe_resolve(void);
u64 zxe_resolve_slot(u32 slot);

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

static const u8 *table(u32 module, u32 kind)
{
    if (module >= g_module_count || kind > ZXE_TABLE_INTERP)
        return 0;
    return g_modules[module].tables[kind];
}

static u32 table_count(u32 module, u32 kind)
{
    if (module >= g_module_count || kind > ZXE_TABLE_INTERP)
        return 0;
    return g_modules[module].counts[kind];
}

static const char *module_string(u32 module, u32 kind, u32 offset)
{
    const u8 *strings = table(module, kind);
    u32 count = table_count(module, kind);
    if (!strings || offset >= count)
        return 0;
    for (u32 i = offset; i < count; i++)
        if (!strings[i])
            return (const char *)(strings + offset);
    return 0;
}

static u32 version_minor(u32 module, u32 kind, u32 symbol)
{
    const struct zxe_version_row *rows =
        (const struct zxe_version_row *)table(module, kind);
    u32 count = table_count(module, kind);
    for (u32 i = 0; i < count; i++)
        if (rows[i].symbol_index == symbol)
            return rows[i].abi_minor;
    return 0;
}

/* Dependency names are sonames; match each module's published name. */
static int find_module(const char *name)
{
    for (u32 i = 0; i < g_module_count; i++) {
        const char *candidate =
            (const char *)g_modules[i].descriptor.name_va;
        if (candidate && text_equal(candidate, name))
            return (int)i;
    }
    return -1;
}

/* First call through a lazy stub: resolve, patch the GOT, return the target. */
u64 zxe_resolve_slot(u32 slot)
{
    if (slot >= g_slot_count)
        sys_exit(127);
    struct ld_slot *entry = &g_slots[slot];
    u32 module = entry->module;
    const struct zxe_import *imports =
        (const struct zxe_import *)table(module, ZXE_TABLE_IMPORTS);
    const struct zxe_dependency *dependencies =
        (const struct zxe_dependency *)table(module,
                                             ZXE_TABLE_DEPENDENCIES);
    const struct zxe_import *import = &imports[entry->import];
    const struct zxe_dependency *dependency =
        &dependencies[import->dependency_index];
    const char *dependency_name =
        module_string(module, ZXE_TABLE_STRINGS, dependency->name_offset);
    int library = dependency_name ? find_module(dependency_name) : -1;
    if (library < 0)
        sys_exit(127);

    const struct zxe_export *exports =
        (const struct zxe_export *)table((u32)library, ZXE_TABLE_EXPORTS);
    u32 export_count = table_count((u32)library, ZXE_TABLE_EXPORTS);
    const char *wanted =
        module_string(module, ZXE_TABLE_STRINGS, import->name_offset);
    u32 wanted_minor =
        version_minor(module, ZXE_TABLE_IMPORT_VERSIONS, entry->import);
    u64 value = 0;
    int found = 0;
    for (u32 i = 0; i < export_count; i++) {
        if (exports[i].abi_major != import->abi_major ||
            version_minor((u32)library, ZXE_TABLE_EXPORT_VERSIONS, i) <
                wanted_minor)
            continue;
        const char *name = module_string((u32)library, ZXE_TABLE_STRINGS,
                                         exports[i].name_offset);
        if (text_equal(name, wanted)) {
            value = g_modules[library].descriptor.base + exports[i].value_rva;
            found = 1;
            break;
        }
    }
    if (!found && !(import->flags & ZXE_IMPORT_WEAK))
        sys_exit(127);
    *(volatile u64 *)(uintptr_t)entry->got = value;
    return value;
}

static void collect_modules(const struct zxe_handshake *handshake)
{
    g_module_count = handshake->module_count;
    if (g_module_count > LD_MAX_MODULES)
        g_module_count = LD_MAX_MODULES;
    const struct zxe_ld_module *rows =
        (const struct zxe_ld_module *)(uintptr_t)handshake->modules_va;
    for (u32 i = 0; i < g_module_count; i++) {
        struct ld_module *module = &g_modules[i];
        module->descriptor = rows[i];
        module->header =
            (const struct zxe_header *)(uintptr_t)rows[i].metadata_va;
        if (!module->header || module->header->magic[0] != 'Z' ||
            module->header->magic[1] != 'X' ||
            module->header->magic[2] != 'E')
            sys_exit(127);
        const struct zxe_directory_entry *directory =
            (const struct zxe_directory_entry *)
                ((const u8 *)module->header +
                 module->header->directory_offset);
        for (u32 d = 0; d < module->header->directory_count; d++) {
            u32 kind = directory[d].kind;
            if (kind > ZXE_TABLE_INTERP)
                continue;
            module->tables[kind] = (const u8 *)module->header +
                                   directory[d].offset;
            module->counts[kind] = directory[d].count;
        }
    }
}

/* One lazy stub per JUMP_SLOT: push <slot>; jmp zxe_resolve. */
static void build_stubs(void)
{
    u32 slots = 0;
    for (u32 m = 0; m < g_module_count; m++) {
        const struct zxe_relocation *relocs =
            (const struct zxe_relocation *)table(m, ZXE_TABLE_RELOCATIONS);
        u32 count = table_count(m, ZXE_TABLE_RELOCATIONS);
        for (u32 r = 0; r < count; r++)
            if (relocs[r].type == ZXE_RELOC_JUMP_SLOT)
                slots++;
    }
    if (!slots)
        return;
    if (slots > LD_MAX_SLOTS)
        sys_exit(127);
    u32 pages = (slots * LD_STUB_SIZE + LD_PAGE - 1) / LD_PAGE;
    long base = sys_zxe_stub_alloc(pages);
    if (base <= 0)
        sys_exit(127);
    u8 *stub_page = (u8 *)(uintptr_t)base;
    u64 resolver = (u64)(uintptr_t)&zxe_resolve;
    u32 index = 0;
    for (u32 m = 0; m < g_module_count; m++) {
        const struct zxe_relocation *relocs =
            (const struct zxe_relocation *)table(m, ZXE_TABLE_RELOCATIONS);
        u32 count = table_count(m, ZXE_TABLE_RELOCATIONS);
        for (u32 r = 0; r < count; r++) {
            if (relocs[r].type != ZXE_RELOC_JUMP_SLOT)
                continue;
            u8 *stub = stub_page + (u64)index * LD_STUB_SIZE;
            g_slots[index].got =
                g_modules[m].descriptor.base + relocs[r].target_rva;
            g_slots[index].module = m;
            g_slots[index].import = relocs[r].symbol_index;
            u32 immediate = index;
            i64 relative = (i64)resolver - (i64)(uintptr_t)(stub + 10);
            stub[0] = 0x68;   /* push imm32 */
            for (u32 b = 0; b < 4; b++)
                stub[1 + b] = (u8)(immediate >> (b * 8));
            stub[5] = 0xE9;   /* jmp rel32 */
            for (u32 b = 0; b < 4; b++)
                stub[6 + b] = (u8)((u64)relative >> (b * 8));
            *(volatile u64 *)(uintptr_t)g_slots[index].got =
                (u64)(uintptr_t)stub;
            index++;
        }
    }
    g_slot_count = index;
    if (sys_zxe_stub_seal((unsigned long)base, pages) != 0)
        sys_exit(127);
}

static void jump_to_program(u64 entry, long *stack)
{
    __asm__ volatile("mov %0, %%rsp\n\tjmp *%1"
                     :: "r"(stack), "r"(entry) : "memory");
    for (;;)
        ;
}

int user_main(long *stack)
{
    const struct zxe_handshake *handshake =
        (const struct zxe_handshake *)(uintptr_t)ZXE_HANDSHAKE_VA;
    if (handshake->magic != ZXE_HANDSHAKE_MAGIC ||
        handshake->version != ZXE_VERSION_V11 ||
        !handshake->module_count || !handshake->main_entry)
        return 127;
    collect_modules(handshake);
    build_stubs();
    jump_to_program(handshake->main_entry, stack);
    return 127;
}
