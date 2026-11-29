#include <kprintf.h>
#include <mem.h>
#include <process.h>
#include <string.h>
#include <types.h>
#include <vfs.h>
#include <zxe_format.h>
#include "process_internal.h"

#define ZXE_MODULE_LIMIT (ZXE_MAX_DEPENDENCIES + 2)
#define ZXE_USER_END (0x0000010000000000ULL + ZXE_IMAGE_WINDOW)
#define ZXE_USER_BASE 0x0000010000000000ULL
#define ZXE_STACK_LOW 0x00000100FFC00000ULL

struct zxe_module {
    const u8 *image;
    u64 file_size;
    int owns_image;
    int visit_state;
    u64 base;
    char path[256];
    const struct zxe_header *header;
    u32 version;
    u64 metadata_size;
    const u8 *tables[ZXE_TABLE_COUNT + 1];
    u32 counts[ZXE_TABLE_COUNT + 1];
    int dependency_modules[ZXE_MAX_DEPENDENCIES];
};

struct zxe_context {
    struct process *process;
    struct zxe_module modules[ZXE_MODULE_LIMIT];
    u32 module_count;
    u64 rng;
    int has_rdrand;
};

static u32 table_entry_size(u32 kind)
{
    switch (kind) {
    case ZXE_TABLE_SEGMENTS: return sizeof(struct zxe_segment);
    case ZXE_TABLE_DEPENDENCIES: return sizeof(struct zxe_dependency);
    case ZXE_TABLE_IMPORTS: return sizeof(struct zxe_import);
    case ZXE_TABLE_EXPORTS: return sizeof(struct zxe_export);
    case ZXE_TABLE_RELOCATIONS: return sizeof(struct zxe_relocation);
    case ZXE_TABLE_STRINGS: return 1;
    case ZXE_TABLE_SONAME:
    case ZXE_TABLE_RPATH:
    case ZXE_TABLE_INTERP: return 1;
    case ZXE_TABLE_IMPORT_VERSIONS:
    case ZXE_TABLE_EXPORT_VERSIONS: return sizeof(struct zxe_version_row);
    default: return 0;
    }
}

static u32 table_limit(u32 kind)
{
    switch (kind) {
    case ZXE_TABLE_SEGMENTS: return ZXE_MAX_SEGMENTS;
    case ZXE_TABLE_DEPENDENCIES: return ZXE_MAX_DEPENDENCIES;
    case ZXE_TABLE_IMPORTS: return ZXE_MAX_IMPORTS;
    case ZXE_TABLE_EXPORTS: return ZXE_MAX_EXPORTS;
    case ZXE_TABLE_RELOCATIONS: return ZXE_MAX_RELOCATIONS;
    case ZXE_TABLE_STRINGS: return ZXE_MAX_STRINGS;
    case ZXE_TABLE_SONAME:
    case ZXE_TABLE_RPATH:
    case ZXE_TABLE_INTERP: return ZXE_MAX_STRING_TABLE;
    case ZXE_TABLE_IMPORT_VERSIONS:
    case ZXE_TABLE_EXPORT_VERSIONS: return ZXE_MAX_VERSION_ROWS;
    default: return 0;
    }
}

static int valid_utf8(const u8 *text, u32 length)
{
    u32 i = 0;
    while (i < length) {
        u8 a = text[i++];
        if (a < 0x80)
            continue;
        if (a >= 0xC2 && a <= 0xDF) {
            if (i >= length || (text[i++] & 0xC0) != 0x80)
                return 0;
        } else if (a >= 0xE0 && a <= 0xEF) {
            if (i + 1 >= length)
                return 0;
            u8 b = text[i++], c = text[i++];
            if ((b & 0xC0) != 0x80 || (c & 0xC0) != 0x80 ||
                (a == 0xE0 && b < 0xA0) || (a == 0xED && b >= 0xA0))
                return 0;
        } else if (a >= 0xF0 && a <= 0xF4) {
            if (i + 2 >= length)
                return 0;
            u8 b = text[i++], c = text[i++], d = text[i++];
            if ((b & 0xC0) != 0x80 || (c & 0xC0) != 0x80 ||
                (d & 0xC0) != 0x80 || (a == 0xF0 && b < 0x90) ||
                (a == 0xF4 && b >= 0x90))
                return 0;
        } else {
            return 0;
        }
    }
    return 1;
}

static const char *module_string(const struct zxe_module *module, u32 offset)
{
    const u8 *strings = module->tables[ZXE_TABLE_STRINGS];
    u32 length = module->counts[ZXE_TABLE_STRINGS];
    if (!strings || offset >= length)
        return NULL;
    for (u32 i = offset; i < length && i - offset <= 255; i++) {
        if (!strings[i])
            return i == offset || !valid_utf8(strings + offset, i - offset)
                       ? NULL : (const char *)(strings + offset);
    }
    return NULL;
}

static int valid_library_name(const char *name)
{
    if (!name || !name[0] || strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0)
        return 0;
    for (u32 i = 0; name[i]; i++) {
        char c = name[i];
        if (i >= 250 || c == '/' || c == '\\' || c == ':' || c < 0x21)
            return 0;
    }
    return 1;
}

static int parse_module(struct zxe_module *module, int shared)
{
    if (!module->image || module->file_size < sizeof(struct zxe_header) ||
        module->file_size > ZXE_MAX_FILE_SIZE)
        return -1;
    const struct zxe_header *h = (const struct zxe_header *)module->image;
    if (memcmp(h->magic, ZXE_MAGIC, 4) != 0 ||
        (h->version != ZXE_VERSION_V1 && h->version != ZXE_VERSION_V11) ||
        h->machine != ZXE_MACHINE_X86_64 ||
        h->header_size != ZXE_HEADER_SIZE || h->api_abi_major != 1 ||
        h->reserved0 || h->file_size != module->file_size ||
        (h->flags & ~ZXE_FLAG_SHARED) ||
        ((h->flags & ZXE_FLAG_SHARED) != 0) != shared ||
        h->directory_entry_size != ZXE_DIRECTORY_ENTRY_SIZE ||
        !h->directory_count || h->directory_count > ZXE_MAX_TABLES ||
        h->directory_offset != ZXE_HEADER_SIZE || (h->directory_offset & 7) ||
        !h->image_size || h->image_size > ZXE_IMAGE_WINDOW ||
        (shared ? h->entry_rva != 0 : h->entry_rva >= h->image_size))
        return -1;
    for (u32 i = 0; i < sizeof(h->reserved1); i++)
        if (h->reserved1[i])
            return -1;

    u64 dir_bytes = (u64)h->directory_count * sizeof(struct zxe_directory_entry);
    u64 dir_end = h->directory_offset + dir_bytes;
    if (dir_end < h->directory_offset || dir_end > module->file_size)
        return -1;
    const struct zxe_directory_entry *dirs =
        (const struct zxe_directory_entry *)(module->image + h->directory_offset);
    u64 starts[ZXE_MAX_TABLES], ends[ZXE_MAX_TABLES];
    u64 metadata_end = dir_end;
    for (u32 i = 0; i < h->directory_count; i++) {
        const struct zxe_directory_entry *d = &dirs[i];
        if ((d->flags & ~ZXE_DIR_REQUIRED) || (d->offset & 7) ||
            d->offset < dir_end)
            return -1;
        for (u32 j = 0; j < i; j++)
            if (dirs[j].kind == d->kind)
                return -1;
        if (h->version == ZXE_VERSION_V1 && d->kind > ZXE_TABLE_STRINGS)
            return -1;
        u32 expected = table_entry_size(d->kind);
        if (!expected) {
            if ((d->flags & ZXE_DIR_REQUIRED) || !d->entry_size)
                return -1;
        } else if (d->entry_size != expected ||
                   d->count > table_limit(d->kind)) {
            return -1;
        }
        u64 bytes = (u64)d->count * d->entry_size;
        u64 end = d->offset + bytes;
        if (end < d->offset || end > module->file_size)
            return -1;
        starts[i] = d->offset;
        ends[i] = end;
        if (end > metadata_end)
            metadata_end = end;
        if (d->kind <= ZXE_TABLE_INTERP) {
            module->tables[d->kind] = module->image + d->offset;
            module->counts[d->kind] = d->count;
        }
    }
    for (u32 i = 0; i < h->directory_count; i++) {
        for (u32 j = 0; j < i; j++)
            if (starts[i] < ends[j] && starts[j] < ends[i])
                return -1;
    }
    if (!module->tables[ZXE_TABLE_SEGMENTS] ||
        !module->counts[ZXE_TABLE_SEGMENTS] ||
        !module->tables[ZXE_TABLE_STRINGS])
        return -1;

    const struct zxe_segment *segments =
        (const struct zxe_segment *)module->tables[ZXE_TABLE_SEGMENTS];
    u64 max_rva = 0;
    int entry_exec = shared;
    for (u32 i = 0; i < module->counts[ZXE_TABLE_SEGMENTS]; i++) {
        const struct zxe_segment *s = &segments[i];
        u32 perms;
        switch (s->type) {
        case ZXE_SEG_CODE: perms = ZXE_PERM_R | ZXE_PERM_X; break;
        case ZXE_SEG_RODATA: perms = ZXE_PERM_R; break;
        case ZXE_SEG_DATA:
        case ZXE_SEG_ZERO: perms = ZXE_PERM_R | ZXE_PERM_W; break;
        default: return -1;
        }
        if (s->flags != perms || (s->flags & (ZXE_PERM_W | ZXE_PERM_X)) ==
                                   (ZXE_PERM_W | ZXE_PERM_X) ||
            s->alignment != PAGE_SIZE || (s->vaddr_rva & (PAGE_SIZE - 1)) ||
            !s->mem_size || (s->mem_size & (PAGE_SIZE - 1)) ||
            s->file_size > s->mem_size ||
            (s->type == ZXE_SEG_ZERO && s->file_size) ||
            (s->type != ZXE_SEG_ZERO && !s->file_size) ||
            s->vaddr_rva + s->mem_size < s->vaddr_rva ||
            s->vaddr_rva + s->mem_size > h->image_size)
            return -1;
        if ((s->file_offset & 7) || s->file_offset < metadata_end ||
            s->file_offset > module->file_size ||
            (s->file_size &&
             (s->file_offset + s->file_size < s->file_offset ||
              s->file_offset + s->file_size > module->file_size)))
            return -1;
        u64 end = s->vaddr_rva + s->mem_size;
        if (end > max_rva)
            max_rva = end;
        if (!shared && s->type == ZXE_SEG_CODE && h->entry_rva >= s->vaddr_rva &&
            h->entry_rva < end)
            entry_exec = 1;
        for (u32 j = 0; j < i; j++) {
            const struct zxe_segment *p = &segments[j];
            if (s->vaddr_rva < p->vaddr_rva + p->mem_size &&
                p->vaddr_rva < end)
                return -1;
            if (s->file_size && p->file_size &&
                s->file_offset < p->file_offset + p->file_size &&
                p->file_offset < s->file_offset + s->file_size)
                return -1;
        }
    }
    if (max_rva != h->image_size || !entry_exec)
        return -1;
    module->header = h;
    module->version = h->version;
    module->metadata_size = metadata_end;

    const struct zxe_dependency *deps =
        (const struct zxe_dependency *)module->tables[ZXE_TABLE_DEPENDENCIES];
    for (u32 i = 0; i < module->counts[ZXE_TABLE_DEPENDENCIES]; i++) {
        const char *name = module_string(module, deps[i].name_offset);
        if (!valid_library_name(name) || !deps[i].abi_major || deps[i].flags ||
            deps[i].reserved)
            return -1;
    }
    const struct zxe_import *imports =
        (const struct zxe_import *)module->tables[ZXE_TABLE_IMPORTS];
    for (u32 i = 0; i < module->counts[ZXE_TABLE_IMPORTS]; i++) {
        const struct zxe_import *s = &imports[i];
        if (s->dependency_index >= module->counts[ZXE_TABLE_DEPENDENCIES] ||
            !module_string(module, s->name_offset) || !s->abi_major ||
            (s->flags & ~ZXE_IMPORT_WEAK) ||
            s->abi_major != deps[s->dependency_index].abi_major)
            return -1;
    }
    const struct zxe_export *exports =
        (const struct zxe_export *)module->tables[ZXE_TABLE_EXPORTS];
    for (u32 i = 0; i < module->counts[ZXE_TABLE_EXPORTS]; i++) {
        const struct zxe_export *s = &exports[i];
        if (!module_string(module, s->name_offset) || !s->abi_major ||
            s->flags != ZXE_EXPORT_GLOBAL || s->value_rva >= h->image_size ||
            (s->size && s->size > h->image_size - s->value_rva))
            return -1;
        int in_segment = 0;
        for (u32 j = 0; j < module->counts[ZXE_TABLE_SEGMENTS]; j++) {
            const struct zxe_segment *segment = &segments[j];
            if (s->value_rva >= segment->vaddr_rva &&
                s->value_rva < segment->vaddr_rva + segment->mem_size &&
                (!s->size || s->size <= segment->vaddr_rva + segment->mem_size -
                                       s->value_rva))
                in_segment = 1;
        }
        if (!in_segment)
            return -1;
        for (u32 j = 0; j < i; j++) {
            const struct zxe_export *p = &exports[j];
            if (s->abi_major == p->abi_major &&
                strcmp(module_string(module, s->name_offset),
                       module_string(module, p->name_offset)) == 0)
                return -1;
        }
    }
    const struct zxe_relocation *relocs =
        (const struct zxe_relocation *)module->tables[ZXE_TABLE_RELOCATIONS];
    for (u32 i = 0; i < module->counts[ZXE_TABLE_RELOCATIONS]; i++) {
        const struct zxe_relocation *r = &relocs[i];
        if (r->type < ZXE_RELOC_RELATIVE || r->type > ZXE_RELOC_JUMP_SLOT ||
            (r->target_rva & 7) || r->target_rva + 8 < r->target_rva ||
            r->target_rva + 8 > h->image_size ||
            (r->type == ZXE_RELOC_RELATIVE && r->symbol_index) ||
            (r->type != ZXE_RELOC_RELATIVE &&
             r->symbol_index >= module->counts[ZXE_TABLE_IMPORTS]))
            return -1;
        int writable = 0;
        for (u32 j = 0; j < module->counts[ZXE_TABLE_SEGMENTS]; j++) {
            const struct zxe_segment *s = &segments[j];
            if ((s->type == ZXE_SEG_DATA || s->type == ZXE_SEG_ZERO) &&
                r->target_rva >= s->vaddr_rva &&
                r->target_rva + 8 <= s->vaddr_rva + s->mem_size)
                writable = 1;
        }
        if (!writable)
            return -1;
    }

    /* ZXE v1.1 tables: soname, rpath, interp and version rows. */
    if (h->version == ZXE_VERSION_V11) {
        const u8 *soname = module->tables[ZXE_TABLE_SONAME];
        if (module->counts[ZXE_TABLE_SONAME]) {
            if (!soname || soname[module->counts[ZXE_TABLE_SONAME] - 1] != 0 ||
                !valid_library_name((const char *)soname))
                return -1;
        }
        const u8 *rpath = module->tables[ZXE_TABLE_RPATH];
        if (module->counts[ZXE_TABLE_RPATH]) {
            u32 length = module->counts[ZXE_TABLE_RPATH];
            if (!rpath || rpath[length - 1] != 0)
                return -1;
            u32 start = 0;
            for (u32 i = 0; i < length; i++) {
                if (rpath[i] != 0 && rpath[i] != ':')
                    continue;
                if (i == start || rpath[start] != '/')
                    return -1;
                start = i + 1;
            }
        }
        const u8 *interp = module->tables[ZXE_TABLE_INTERP];
        if (module->counts[ZXE_TABLE_INTERP]) {
            u32 length = module->counts[ZXE_TABLE_INTERP];
            if (!interp || interp[length - 1] != 0 || interp[0] != '/' ||
                length > ZXE_MAX_PATH)
                return -1;
        }
        const struct zxe_version_row *import_versions =
            (const struct zxe_version_row *)
                module->tables[ZXE_TABLE_IMPORT_VERSIONS];
        u32 import_version_count = module->counts[ZXE_TABLE_IMPORT_VERSIONS];
        for (u32 i = 0; i < import_version_count; i++) {
            if (import_versions[i].symbol_index >=
                module->counts[ZXE_TABLE_IMPORTS])
                return -1;
            if (i && import_versions[i].symbol_index <=
                         import_versions[i - 1].symbol_index)
                return -1;
        }
        const struct zxe_version_row *export_versions =
            (const struct zxe_version_row *)
                module->tables[ZXE_TABLE_EXPORT_VERSIONS];
        u32 export_version_count = module->counts[ZXE_TABLE_EXPORT_VERSIONS];
        for (u32 i = 0; i < export_version_count; i++) {
            if (export_versions[i].symbol_index >=
                module->counts[ZXE_TABLE_EXPORTS])
                return -1;
            if (i && export_versions[i].symbol_index <=
                         export_versions[i - 1].symbol_index)
                return -1;
        }
    }
    return 0;
}

static int find_module(struct zxe_context *ctx, const char *path)
{
    for (u32 i = 0; i < ctx->module_count; i++)
        if (strcmp(ctx->modules[i].path, path) == 0)
            return (int)i;
    return -1;
}

static u32 version_minor(const struct zxe_module *module, u32 kind,
                         u32 symbol_index)
{
    const struct zxe_version_row *rows =
        (const struct zxe_version_row *)module->tables[kind];
    u32 count = module->counts[kind];
    for (u32 i = 0; i < count; i++)
        if (rows[i].symbol_index == symbol_index)
            return rows[i].abi_minor;
    return 0;
}

/* Try one candidate file for a dependency; return 0 when it was loaded. */
static int load_library_candidate(struct zxe_context *ctx, const char *path,
                                  const char *soname, int *child_out)
{
    int existing = find_module(ctx, path);
    if (existing >= 0) {
        *child_out = existing;
        return 0;
    }
    if (ctx->module_count >= ZXE_MODULE_LIMIT)
        return -1;
    u8 *bytes = NULL;
    u64 size = 0;
    if (vfs_read_all(path, &bytes, &size) != 0)
        return -1;
    int child = (int)ctx->module_count;
    struct zxe_module *loaded = &ctx->modules[child];
    memset(loaded, 0, sizeof(*loaded));
    loaded->image = bytes;
    loaded->file_size = size;
    loaded->owns_image = 1;
    for (u32 c = 0; path[c] && c + 1 < sizeof(loaded->path); c++)
        loaded->path[c] = path[c];
    if (parse_module(loaded, 1) != 0) {
        kfree(bytes);
        return -1;
    }
    /* A v1.1 library that declares a soname must be the requested library. */
    if (loaded->version == ZXE_VERSION_V11 &&
        loaded->counts[ZXE_TABLE_SONAME]) {
        const char *declared =
            (const char *)loaded->tables[ZXE_TABLE_SONAME];
        if (!declared || strcmp(declared, soname) != 0) {
            kfree(bytes);
            return -1;
        }
    }
    ctx->module_count++;
    *child_out = child;
    return 0;
}

/* Search the dependent module's rpath, then /lib and /usr/lib. */
static int load_library(struct zxe_context *ctx, u32 dependent,
                        const char *soname, int *child_out)
{
    const struct zxe_module *module = &ctx->modules[dependent];
    const char *rpath = NULL;
    if (module->version == ZXE_VERSION_V11 &&
        module->counts[ZXE_TABLE_RPATH])
        rpath = (const char *)module->tables[ZXE_TABLE_RPATH];

    if (rpath) {
        u32 start = 0;
        for (u32 i = 0; rpath[i]; i++) {
            if (rpath[i] != ':')
                continue;
            char path[ZXE_MAX_PATH];
            u32 at = 0;
            for (u32 k = start; k < i && at + 1 < sizeof(path); k++)
                path[at++] = rpath[k];
            if (at && path[at - 1] != '/')
                path[at++] = '/';
            for (u32 k = 0; soname[k] && at + 1 < sizeof(path); k++)
                path[at++] = soname[k];
            path[at] = 0;
            if (load_library_candidate(ctx, path, soname, child_out) == 0)
                return 0;
            start = i + 1;
        }
    }
    static const char *const directories[] = {"/lib/", "/usr/lib/"};
    for (u32 d = 0; d < sizeof(directories) / sizeof(directories[0]); d++) {
        char path[ZXE_MAX_PATH];
        u32 at = 0;
        for (u32 k = 0; directories[d][k] && at + 1 < sizeof(path); k++)
            path[at++] = directories[d][k];
        for (u32 k = 0; soname[k] && at + 1 < sizeof(path); k++)
            path[at++] = soname[k];
        path[at] = 0;
        if (load_library_candidate(ctx, path, soname, child_out) == 0)
            return 0;
    }
    return -1;
}

static int load_dependencies(struct zxe_context *ctx, u32 root)
{
    u32 stack[ZXE_MODULE_LIMIT];
    u32 next_dependency[ZXE_MODULE_LIMIT];
    u32 depth = 1;
    stack[0] = root;
    next_dependency[0] = 0;
    ctx->modules[root].visit_state = 1;

    while (depth) {
        u32 index = stack[depth - 1];
        struct zxe_module *module = &ctx->modules[index];
        u32 dep_count = module->counts[ZXE_TABLE_DEPENDENCIES];
        if (next_dependency[depth - 1] == dep_count) {
            module->visit_state = 2;
            depth--;
            continue;
        }

        u32 dep_index = next_dependency[depth - 1]++;
        const struct zxe_dependency *deps =
            (const struct zxe_dependency *)module->tables[ZXE_TABLE_DEPENDENCIES];
        const struct zxe_dependency *dep = &deps[dep_index];
        const char *name = module_string(module, dep->name_offset);
        int child = -1;
        if (!valid_library_name(name) ||
            load_library(ctx, index, name, &child) != 0)
            return -1;
        module = &ctx->modules[index];
        module->dependency_modules[dep_index] = child;
        struct zxe_module *library = &ctx->modules[child];
        const struct zxe_export *exports =
            (const struct zxe_export *)library->tables[ZXE_TABLE_EXPORTS];
        int has_abi = 0;
        for (u32 e = 0; e < library->counts[ZXE_TABLE_EXPORTS]; e++)
            if (exports[e].abi_major == dep->abi_major)
                has_abi = 1;
        if (!has_abi || library->visit_state == 1)
            return -1;

        /* v1.1: every import from this dependency must find an export with
         * a compatible major and an export minor >= the requested minor. */
        if (module->version == ZXE_VERSION_V11) {
            const struct zxe_import *imports =
                (const struct zxe_import *)module->tables[ZXE_TABLE_IMPORTS];
            for (u32 i = 0; i < module->counts[ZXE_TABLE_IMPORTS]; i++) {
                if (imports[i].dependency_index != dep_index)
                    continue;
                u32 wanted_minor = version_minor(
                    module, ZXE_TABLE_IMPORT_VERSIONS, i);
                const char *wanted = module_string(module,
                                                   imports[i].name_offset);
                int matched = 0;
                for (u32 e = 0; e < library->counts[ZXE_TABLE_EXPORTS]; e++) {
                    if (exports[e].abi_major != imports[i].abi_major ||
                        version_minor(library, ZXE_TABLE_EXPORT_VERSIONS, e) <
                            wanted_minor)
                        continue;
                    if (strcmp(module_string(library, exports[e].name_offset),
                               wanted) == 0) {
                        matched = 1;
                        break;
                    }
                }
                if (!matched && !(imports[i].flags & ZXE_IMPORT_WEAK))
                    return -1;
            }
        }
        if (library->visit_state == 0) {
            if (depth >= ZXE_MODULE_LIMIT)
                return -1;
            library->visit_state = 1;
            stack[depth] = (u32)child;
            next_dependency[depth] = 0;
            depth++;
        }
    }
    return 0;
}

static u64 random_next(struct zxe_context *ctx)
{
    if (ctx->has_rdrand) {
        for (u32 i = 0; i < 10; i++) {
            u64 hardware;
            u8 ready;
            __asm__ volatile("rdrand %0; setc %1"
                             : "=r"(hardware), "=qm"(ready));
            if (ready) {
                ctx->rng ^= hardware;
                return hardware;
            }
        }
    }
    u64 x = ctx->rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    ctx->rng = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static int assign_bases(struct zxe_context *ctx)
{
    u64 total_span = 0;
    for (u32 i = 0; i < ctx->module_count; i++) {
        u64 span = ALIGN_UP(ctx->modules[i].header->image_size, 0x10000ULL);
        if (span > ZXE_IMAGE_WINDOW - total_span)
            return -1;
        total_span += span;
    }
    u32 low, high, eax, ebx, ecx, edx;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                     : "a"(1), "c"(0));
    ctx->has_rdrand = (ecx & (1U << 30)) != 0;
    (void)eax;
    (void)ebx;
    (void)edx;
    ctx->rng = ((u64)high << 32) | low;
    ctx->rng ^= ctx->process->pid * 0x9E3779B97F4A7C15ULL;
    if (!ctx->rng)
        ctx->rng = 0xD1B54A32D192ED03ULL;
    for (u32 i = 0; i < ctx->module_count; i++) {
        struct zxe_module *module = &ctx->modules[i];
        u64 span = ALIGN_UP(module->header->image_size, 0x10000ULL);
        u64 slots = (ZXE_IMAGE_WINDOW - span) / 0x10000ULL + 1;
        int placed = 0;
        for (u32 attempt = 0; attempt < 64; attempt++) {
            u64 base = ZXE_USER_BASE + (random_next(ctx) % slots) * 0x10000ULL;
            if (base + span > ZXE_USER_END ||
                (base < 0x0000010100000000ULL &&
                 base + span > ZXE_STACK_LOW))
                continue;
            int overlap = 0;
            for (u32 j = 0; j < i; j++) {
                u64 other = ctx->modules[j].base;
                u64 other_end = other +
                    ALIGN_UP(ctx->modules[j].header->image_size, 0x10000ULL);
                if (base < other_end && other < base + span)
                    overlap = 1;
            }
            if (!overlap) {
                module->base = base;
                placed = 1;
                break;
            }
        }
        if (!placed)
            return -1;
    }
    return 0;
}

static int map_modules(struct zxe_context *ctx)
{
    for (u32 i = 0; i < ctx->module_count; i++) {
        struct zxe_module *module = &ctx->modules[i];
        const struct zxe_segment *segments =
            (const struct zxe_segment *)module->tables[ZXE_TABLE_SEGMENTS];
        for (u32 j = 0; j < module->counts[ZXE_TABLE_SEGMENTS]; j++) {
            const struct zxe_segment *s = &segments[j];
            u64 address = module->base + s->vaddr_rva;
            u64 flags = 0;
            if (s->flags & ZXE_PERM_W)
                flags |= VMM_WRITABLE;
            if (!(s->flags & ZXE_PERM_X))
                flags |= VMM_EXECUTE_DISABLE;
            for (u64 offset = 0; offset < s->mem_size; offset += PAGE_SIZE)
                if (!process_map_page(ctx->process, address + offset, flags))
                    return -1;
            if (s->file_size && process_user_write(ctx->process, address,
                    module->image + s->file_offset, s->file_size) != 0)
                return -1;
        }
    }
    return 0;
}

static int resolve_import(struct zxe_context *ctx, struct zxe_module *module,
                          u32 index, u64 *value, int *weak_missing)
{
    const struct zxe_import *imports =
        (const struct zxe_import *)module->tables[ZXE_TABLE_IMPORTS];
    const struct zxe_import *imp = &imports[index];
    struct zxe_module *library =
        &ctx->modules[module->dependency_modules[imp->dependency_index]];
    const struct zxe_export *exports =
        (const struct zxe_export *)library->tables[ZXE_TABLE_EXPORTS];
    const char *wanted = module_string(module, imp->name_offset);
    u32 wanted_minor = version_minor(module, ZXE_TABLE_IMPORT_VERSIONS, index);
    int found = 0;
    *value = 0;
    for (u32 i = 0; i < library->counts[ZXE_TABLE_EXPORTS]; i++) {
        const struct zxe_export *e = &exports[i];
        if (e->abi_major == imp->abi_major &&
            version_minor(library, ZXE_TABLE_EXPORT_VERSIONS, i) >=
                wanted_minor &&
            strcmp(module_string(library, e->name_offset), wanted) == 0) {
            if (found)
                return -1;
            *value = library->base + e->value_rva;
            found = 1;
        }
    }
    *weak_missing = !found && (imp->flags & ZXE_IMPORT_WEAK);
    return found || *weak_missing ? 0 : -1;
}

static u64 add_signed(u64 base, i64 addend, int *ok)
{
    if (addend >= 0) {
        u64 n = (u64)addend;
        if (base > ~(u64)0 - n) { *ok = 0; return 0; }
        return base + n;
    }
    u64 n = (u64)(-(addend + 1)) + 1;
    if (base < n) { *ok = 0; return 0; }
    return base - n;
}

static int apply_relocations(struct zxe_context *ctx)
{
    for (u32 i = 0; i < ctx->module_count; i++) {
        struct zxe_module *module = &ctx->modules[i];
        const struct zxe_relocation *relocs =
            (const struct zxe_relocation *)module->tables[ZXE_TABLE_RELOCATIONS];
        for (u32 j = 0; j < module->counts[ZXE_TABLE_RELOCATIONS]; j++) {
            const struct zxe_relocation *r = &relocs[j];
            /* v1.1 defers function binding to the userland linker. */
            if (module->version == ZXE_VERSION_V11 &&
                r->type == ZXE_RELOC_JUMP_SLOT)
                continue;
            int ok = 1, weak = 0;
            u64 symbol = 0, result;
            if (r->type == ZXE_RELOC_RELATIVE) {
                result = add_signed(module->base, r->addend, &ok);
            } else {
                if (resolve_import(ctx, module, r->symbol_index,
                                   &symbol, &weak) != 0)
                    return -1;
                if (weak && r->type == ZXE_RELOC_64)
                    result = add_signed(0, r->addend, &ok);
                else if (r->type == ZXE_RELOC_64)
                    result = add_signed(symbol, r->addend, &ok);
                else
                    result = symbol;
            }
            if (!ok || (!weak &&
                (result < ZXE_USER_BASE || result >= ZXE_USER_END)))
                return -1;
            if (process_user_write(ctx->process,
                    module->base + r->target_rva, &result, sizeof(result)) != 0)
                return -1;
        }
    }
    return 0;
}

/* ZXE v1.1: load the interpreter named by the main image (or the default
 * path) as one more module.  It is a normal executable image with an entry
 * and no eager binding of its own; the interpreter is built against raw
 * syscalls. */
static int load_interp(struct zxe_context *ctx, u32 main_index, u32 *out)
{
    const struct zxe_module *main = &ctx->modules[main_index];
    const char *path = NULL;
    if (main->counts[ZXE_TABLE_INTERP])
        path = (const char *)main->tables[ZXE_TABLE_INTERP];
    if (!path || !path[0])
        path = ZXE_DEFAULT_INTERP;
    if (ctx->module_count >= ZXE_MODULE_LIMIT)
        return -1;

    u8 *bytes = NULL;
    u64 size = 0;
    if (vfs_read_all(path, &bytes, &size) != 0)
        return -1;
    u32 index = ctx->module_count;
    struct zxe_module *module = &ctx->modules[index];
    memset(module, 0, sizeof(*module));
    module->image = bytes;
    module->file_size = size;
    module->owns_image = 1;
    for (u32 i = 0; path[i] && i + 1 < sizeof(module->path); i++)
        module->path[i] = path[i];
    if (parse_module(module, 0) != 0) {
        kfree(bytes);
        return -1;
    }
    ctx->module_count++;
    *out = index;
    return 0;
}

static int map_readonly_copy(struct zxe_context *ctx, u64 va, const u8 *data,
                             u64 size)
{
    u64 pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    if (!pages)
        pages = 1;
    for (u64 i = 0; i < pages; i++)
        if (!process_map_page(ctx->process, va + i * PAGE_SIZE,
                              VMM_EXECUTE_DISABLE))
            return -1;
    if (size && process_user_write(ctx->process, va, data, size) != 0)
        return -1;
    return 0;
}

/* Publish the module table, each module's metadata and the handshake at the
 * fixed addresses the interpreter knows. */
static int build_handshake(struct zxe_context *ctx, u32 interp_index)
{
    u32 count = ctx->module_count;
    u64 array_size = (u64)count * sizeof(struct zxe_ld_module);
    struct zxe_ld_module *rows = kzalloc(array_size);
    if (!rows)
        return -1;

    u64 metadata = ZXE_HANDSHAKE_VA + 0x10000ULL;
    for (u32 i = 0; i < count; i++) {
        struct zxe_module *module = &ctx->modules[i];
        u64 copy = module->metadata_size;
        if (copy > module->file_size)
            copy = module->file_size;
        /* Name: the v1.1 soname, or the path basename for a v1 library. */
        const char *name = NULL;
        if (module->version == ZXE_VERSION_V11 &&
            module->counts[ZXE_TABLE_SONAME])
            name = (const char *)module->tables[ZXE_TABLE_SONAME];
        if (!name || !name[0]) {
            for (const char *p = module->path; *p; p++)
                if (*p == '/')
                    name = p + 1;
            if (!name)
                name = module->path;
        }
        u32 name_length = 0;
        while (name && name[name_length] && name_length < ZXE_MAX_SONAME)
            name_length++;
        name_length++;

        rows[i].base = module->base;
        rows[i].image_size = module->header->image_size;
        rows[i].metadata_va = metadata;
        rows[i].metadata_size = copy;
        rows[i].entry = 0;
        rows[i].name_va = metadata + copy;
        rows[i].flags = i == 0 ? ZXE_MODULE_MAIN : ZXE_MODULE_SHARED;
        if (i == interp_index)
            rows[i].flags = ZXE_MODULE_INTERP;
        if (module->header->entry_rva)
            rows[i].entry = module->base + module->header->entry_rva;
        if (map_readonly_copy(ctx, metadata, module->image, copy) != 0 ||
            map_readonly_copy(ctx, metadata + copy, (const u8 *)name,
                              name_length) != 0) {
            kfree(rows);
            return -1;
        }
        metadata += ALIGN_UP(copy + name_length, PAGE_SIZE);
    }
    if (map_readonly_copy(ctx, ZXE_HANDSHAKE_VA + 0x1000ULL,
                          (const u8 *)rows, array_size) != 0) {
        kfree(rows);
        return -1;
    }
    kfree(rows);

    struct zxe_handshake handshake;
    memset(&handshake, 0, sizeof(handshake));
    handshake.magic = ZXE_HANDSHAKE_MAGIC;
    handshake.version = ZXE_VERSION_V11;
    handshake.module_count = count;
    handshake.modules_va = ZXE_HANDSHAKE_VA + 0x1000ULL;
    handshake.main_entry = ctx->modules[0].base +
                           ctx->modules[0].header->entry_rva;
    handshake.interp_entry = ctx->modules[interp_index].base +
                             ctx->modules[interp_index].header->entry_rva;
    if (map_readonly_copy(ctx, ZXE_HANDSHAKE_VA,
                          (const u8 *)&handshake, sizeof(handshake)) != 0)
        return -1;
    /* Publish the same table for /proc and later dlopen name lookups. */
    u32 recorded = count < 24 ? count : 24;
    ctx->process->zxe_module_count = recorded;
    for (u32 i = 0; i < recorded; i++) {
        ctx->process->zxe_modules[i].base = rows[i].base;
        ctx->process->zxe_modules[i].image_size = rows[i].image_size;
        ctx->process->zxe_modules[i].metadata_va = rows[i].metadata_va;
        ctx->process->zxe_modules[i].metadata_size = rows[i].metadata_size;
        ctx->process->zxe_modules[i].name_va = rows[i].name_va;
        ctx->process->zxe_modules[i].flags = rows[i].flags;
        ctx->process->zxe_modules[i].closable = 0;
    }
    ctx->process->zxe_metadata_cursor = metadata;
    return 0;
}

static void release_context(struct zxe_context *ctx)
{
    if (!ctx)
        return;
    for (u32 i = 0; i < ctx->module_count; i++)
        if (ctx->modules[i].owns_image && ctx->modules[i].image)
            kfree((void *)ctx->modules[i].image);
    kfree(ctx);
}

/* One table of a metadata copy that is already mapped in the process. */
static const u8 *meta_table(const u8 *metadata, u32 kind, u32 *count)
{
    const struct zxe_header *header = (const struct zxe_header *)metadata;
    const struct zxe_directory_entry *directory =
        (const struct zxe_directory_entry *)(metadata + header->directory_offset);
    for (u32 i = 0; i < header->directory_count; i++)
        if (directory[i].kind == kind) {
            *count = directory[i].count;
            return metadata + directory[i].offset;
        }
    *count = 0;
    return 0;
}

static const char *meta_string(const u8 *strings, u32 length, u32 offset)
{
    if (!strings || offset >= length)
        return 0;
    for (u32 i = offset; i < length; i++)
        if (!strings[i])
            return (const char *)(strings + offset);
    return 0;
}

static const struct zxe_proc_module *find_process_module(
    struct process *process, const char *name)
{
    for (u32 i = 0; i < process->zxe_module_count; i++) {
        const struct zxe_proc_module *record = &process->zxe_modules[i];
        const char *declared = (const char *)(uintptr_t)record->name_va;
        if (record->base && declared && strcmp(declared, name) == 0)
            return record;
    }
    return 0;
}

static u32 meta_minor(const u8 *metadata, u32 kind, u32 symbol)
{
    u32 count = 0;
    const struct zxe_version_row *rows =
        (const struct zxe_version_row *)meta_table(metadata, kind, &count);
    for (u32 i = 0; rows && i < count; i++)
        if (rows[i].symbol_index == symbol)
            return rows[i].abi_minor;
    return 0;
}

/* Resolve a data import of a dlopen()ed module against the loaded set. */
static int resolve_dl_import(struct process *process,
                             const struct zxe_module *module, u32 index,
                             u64 *value, int *weak_missing)
{
    const struct zxe_import *imports =
        (const struct zxe_import *)module->tables[ZXE_TABLE_IMPORTS];
    const struct zxe_dependency *dependencies =
        (const struct zxe_dependency *)module->tables[ZXE_TABLE_DEPENDENCIES];
    const struct zxe_import *import = &imports[index];
    const struct zxe_dependency *dependency =
        &dependencies[import->dependency_index];
    const char *dependency_name =
        module_string(module, dependency->name_offset);
    const char *wanted = module_string(module, import->name_offset);
    const struct zxe_proc_module *library =
        find_process_module(process, dependency_name);
    *value = 0;
    *weak_missing = 0;
    if (!library)
        return -1;
    const u8 *metadata = (const u8 *)(uintptr_t)library->metadata_va;
    u32 export_count = 0, string_count = 0;
    const struct zxe_export *exports =
        (const struct zxe_export *)meta_table(metadata, ZXE_TABLE_EXPORTS,
                                              &export_count);
    const u8 *strings = meta_table(metadata, ZXE_TABLE_STRINGS, &string_count);
    u32 wanted_minor = version_minor(module, ZXE_TABLE_IMPORT_VERSIONS, index);
    for (u32 i = 0; exports && i < export_count; i++) {
        if (exports[i].abi_major != import->abi_major ||
            meta_minor(metadata, ZXE_TABLE_EXPORT_VERSIONS, i) <
                wanted_minor)
            continue;
        const char *name =
            meta_string(strings, string_count, exports[i].name_offset);
        if (name && strcmp(name, wanted) == 0) {
            *value = library->base + exports[i].value_rva;
            return 0;
        }
    }
    if (import->flags & ZXE_IMPORT_WEAK) {
        *weak_missing = 1;
        return 0;
    }
    return -1;
}

/* Map one dlopen()ed module and apply its data relocations.  Function
 * (JUMP_SLOT) bindings stay for dlsym-style calls through the dlopen handle. */
static int map_dl_module(struct process *process, struct zxe_module *module)
{
    struct zxe_context *ctx = kzalloc(sizeof(*ctx));
    if (!ctx)
        return -1;
    ctx->process = process;
    ctx->module_count = 1;
    ctx->modules[0] = *module;
    if (map_modules(ctx) != 0) {
        kfree(ctx);
        return -1;
    }
    kfree(ctx);

    const struct zxe_relocation *relocs =
        (const struct zxe_relocation *)module->tables[ZXE_TABLE_RELOCATIONS];
    for (u32 i = 0; i < module->counts[ZXE_TABLE_RELOCATIONS]; i++) {
        const struct zxe_relocation *r = &relocs[i];
        if (r->type == ZXE_RELOC_JUMP_SLOT)
            continue;
        u64 result;
        if (r->type == ZXE_RELOC_RELATIVE) {
            result = module->base + (u64)r->addend;
        } else {
            u64 symbol = 0;
            int weak = 0;
            if (resolve_dl_import(process, module, r->symbol_index,
                                  &symbol, &weak) != 0)
                return -1;
            result = r->type == ZXE_RELOC_64 ? symbol + (u64)r->addend
                                             : symbol;
            if (weak && r->type == ZXE_RELOC_64)
                result = (u64)r->addend;
        }
        if (process_user_write(process, module->base + r->target_rva,
                               &result, sizeof(result)) != 0)
            return -1;
    }
    return 0;
}

/* dlopen(path): map one shared ZXE into the current process, apply its data
 * relocations and append it to the process module table. */
int zxe_dlopen(struct process *process, const char *path,
               struct zxe_ld_module *out)
{
    if (!process || !process->space || !path || !out)
        return -ZXE_ERR_EXEC;
    if (process->zxe_module_count >= 24)
        return -ZXE_ERR_NOMEM;
    u8 *image = NULL;
    u64 size = 0;
    if (vfs_read_all(path, &image, &size) != 0)
        return -ZXE_ERR_NOENT;

    struct zxe_module module;
    memset(&module, 0, sizeof(module));
    module.image = image;
    module.file_size = size;
    for (u32 i = 0; path[i] && i + 1 < sizeof(module.path); i++)
        module.path[i] = path[i];
    if (parse_module(&module, 1) != 0) {
        kfree(image);
        return -ZXE_ERR_LIBBAD;
    }

    u64 span = ALIGN_UP(module.header->image_size, 0x10000ULL);
    u32 low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    u64 rng = ((u64)high << 32) | low;
    rng ^= process->pid * 0x9E3779B97F4A7C15ULL;
    if (!rng)
        rng = 0xD1B54A32D192ED03ULL;
    u64 base = 0;
    for (u32 attempt = 0; attempt < 64 && !base; attempt++) {
        rng ^= rng >> 12;
        rng ^= rng << 25;
        rng ^= rng >> 27;
        u64 slots = (ZXE_IMAGE_WINDOW - span) / 0x10000ULL + 1;
        u64 candidate = ZXE_USER_BASE +
                        ((rng * 0x2545F4914F6CDD1DULL) % slots) * 0x10000ULL;
        if (candidate + span > ZXE_USER_END)
            continue;
        int overlap = 0;
        for (u32 i = 0; i < process->zxe_module_count; i++) {
            const struct zxe_proc_module *record = &process->zxe_modules[i];
            if (!record->base)
                continue;
            u64 end = record->base +
                      ALIGN_UP(record->image_size, 0x10000ULL);
            if (candidate < end && record->base < candidate + span)
                overlap = 1;
        }
        if (!overlap)
            base = candidate;
    }
    if (!base) {
        kfree(image);
        return -ZXE_ERR_NOMEM;
    }
    module.base = base;
    if (map_dl_module(process, &module) != 0) {
        kfree(image);
        return -ZXE_ERR_LIBBAD;
    }

    if (!process->zxe_metadata_cursor)
        process->zxe_metadata_cursor = ZXE_HANDSHAKE_VA + 0x10000ULL;
    u64 metadata = process->zxe_metadata_cursor;
    u64 copy = module.metadata_size;
    if (copy > module.file_size)
        copy = module.file_size;
    const char *name = NULL;
    if (module.counts[ZXE_TABLE_SONAME])
        name = (const char *)module.tables[ZXE_TABLE_SONAME];
    if (!name || !name[0])
        name = path;
    u32 name_length = 0;
    while (name[name_length] && name_length < ZXE_MAX_SONAME)
        name_length++;
    name_length++;
    struct zxe_context temp;
    memset(&temp, 0, sizeof(temp));
    temp.process = process;
    if (map_readonly_copy(&temp, metadata, image, copy) != 0 ||
        map_readonly_copy(&temp, metadata + copy, (const u8 *)name,
                          name_length) != 0) {
        kfree(image);
        return -ZXE_ERR_NOMEM;
    }

    u32 index = process->zxe_module_count++;
    struct zxe_proc_module *record = &process->zxe_modules[index];
    record->base = module.base;
    record->image_size = module.header->image_size;
    record->metadata_va = metadata;
    record->metadata_size = copy;
    record->name_va = metadata + copy;
    record->flags = ZXE_MODULE_SHARED;
    record->closable = 1;
    process->zxe_metadata_cursor =
        metadata + ALIGN_UP(copy + name_length, PAGE_SIZE);

    out->base = module.base;
    out->image_size = module.header->image_size;
    out->metadata_va = metadata;
    out->metadata_size = copy;
    out->entry = 0;
    out->name_va = metadata + copy;
    out->flags = ZXE_MODULE_SHARED;
    out->reserved = 0;
    kfree(image);
    return (int)index;
}

int zxe_dlclose(struct process *process, u32 handle)
{
    if (!process || handle >= process->zxe_module_count)
        return -ZXE_ERR_EXEC;
    struct zxe_proc_module *record = &process->zxe_modules[handle];
    if (!record->base || !record->closable)
        return -ZXE_ERR_EXEC;
    for (u64 va = record->base;
         va < record->base + record->image_size; va += PAGE_SIZE)
        process_unmap_page(process, va);
    u64 metadata_bytes = record->metadata_size + ZXE_MAX_SONAME + 1;
    for (u64 va = record->metadata_va;
         va < record->metadata_va + metadata_bytes; va += PAGE_SIZE)
        process_unmap_page(process, va);
    memset(record, 0, sizeof(*record));
    return 0;
}

int zxe_load_image(struct process *process, const u8 *image, u64 image_size,
                   const char *path, u64 *entry_out)
{
    struct zxe_context *ctx = kzalloc(sizeof(*ctx));
    if (!ctx)
        return -1;
    ctx->process = process;
    ctx->module_count = 1;
    struct zxe_module *main = &ctx->modules[0];
    main->image = image;
    main->file_size = image_size;
    if (path) {
        u32 i = 0;
        while (path[i] && i + 1 < sizeof(main->path)) {
            main->path[i] = path[i];
            i++;
        }
        if (path[i]) {
            release_context(ctx);
            return -1;
        }
    }
    if (parse_module(main, 0) != 0 ||
        load_dependencies(ctx, 0) != 0) {
        release_context(ctx);
        return -1;
    }
    u32 interp_index = 0;
    int hybrid = main->version == ZXE_VERSION_V11;
    if (hybrid &&
        (load_interp(ctx, 0, &interp_index) != 0 ||
         load_dependencies(ctx, interp_index) != 0)) {
        release_context(ctx);
        return -1;
    }
    if (assign_bases(ctx) != 0 || map_modules(ctx) != 0 ||
        apply_relocations(ctx) != 0) {
        release_context(ctx);
        return -1;
    }
    if (hybrid && build_handshake(ctx, interp_index) != 0) {
        release_context(ctx);
        return -1;
    }
    /* The program break starts after the highest mapped module, so a brk
     * heap can never overlap an ASLR-placed dependency. */
    u64 heap = 0;
    for (u32 i = 0; i < ctx->module_count; i++) {
        u64 end = ctx->modules[i].base +
                  ALIGN_UP(ctx->modules[i].header->image_size, 0x10000ULL);
        if (end > heap)
            heap = end;
    }
    heap = ALIGN_UP(heap, PAGE_SIZE);
    ctx->process->brk_start = heap;
    ctx->process->brk_current = heap;
    u64 limit = heap + 0x10000000ULL;      /* 256 MiB heap ceiling */
    ctx->process->brk_limit =
        limit < ZXE_USER_END ? limit : ZXE_USER_END;

    if (hybrid)
        *entry_out = ctx->modules[interp_index].base +
                     ctx->modules[interp_index].header->entry_rva;
    else
        *entry_out = ctx->modules[0].base +
                     ctx->modules[0].header->entry_rva;
    release_context(ctx);
    return 0;
}
