#ifndef ZHAOXU_PROCESS_INTERNAL_H
#define ZHAOXU_PROCESS_INTERNAL_H

#include <process.h>
#include <types.h>
#include <vfs.h>
#include <zfd.h>
#include <zsignal.h>

struct address_space;

#define USER_MAX_PAGES 65536
#define USER_MAP_INITIAL_CAPACITY 64

enum process_state {
    PROC_UNUSED = 0,
    PROC_RUNNING,
    PROC_ZOMBIE
};

struct user_mapping {
    u64 virtual_address;
    u64 physical_address;
    u64 flags;   /* page flags, so fork() can rebuild W^X exactly */
};

/* User register state a fork() child must resume with.  The layout is also
 * consumed by user_enter_context in arch/x86_64/user.S. */
struct user_context {
    u64 rbx;
    u64 rbp;
    u64 r12;
    u64 r13;
    u64 r14;
    u64 r15;
    u64 rip;
    u64 rflags;
    u64 rsp;
};

struct process {
    int used;
    u64 pid;
    u64 parent_pid;
    int state;
    int exit_code;
    int thread_reaped;
    int block_cap;   /* trusted block I/O (syscalls 38..42) */
    /* Live kernel threads sharing this address space (clone()); SYS_EXIT
     * ends the process only when the last one leaves. */
    int thread_count;
    int exiting;     /* exit_group() in progress */
    int display_cap; /* trusted KMS scanout pages (/bin/display) */
    int mmio_cap;    /* trusted device MMIO map (/bin/drivers/<name>.udrv) */
    u64 stub_cursor; /* ZXE v1.1 lazy-stub window hand-out address */
    /* ZXE v1.1 modules of this process: startup modules plus dlopen() ones.
     * Kept for /proc/<pid>/zxemaps and for dlopen name lookup. */
    u64 zxe_metadata_cursor;
    u32 zxe_module_count;
    struct zxe_proc_module {
        u64 base;
        u64 image_size;
        u64 metadata_va;
        u64 metadata_size;
        u64 name_va;
        u32 flags;
        u32 closable;
    } zxe_modules[24];
    struct address_space *space;
    int mapping_count;
    int mapping_capacity;
    struct user_mapping *mappings;
    u64 entry;
    u64 user_stack;
    /* TLS base inherited by fork(); each thread keeps its own live copy. */
    u64 fs_base;
    /* Program break: the heap starts after the last loaded segment and may
     * grow up to brk_limit without colliding with the module window. */
    u64 brk_start;
    u64 brk_current;
    u64 brk_limit;
    /* Anonymous mappings live in a dedicated VA window and are tracked as
     * regions so munmap/mprotect do not scan the whole page list. */
#define ANON_MAX_REGIONS 128
    struct anon_region {
        u64 start;
        u64 end;
        u32 prot;
        u32 pad;
    } anon_regions[ANON_MAX_REGIONS];
    int anon_count;
    u64 anon_cursor;
    /* POSIX signal state.  One kernel thread per process keeps this flat. */
    struct zos_sigaction sig_actions[ZOS_NSIG];
    u64 sig_blocked;
    u64 sig_pending;
    struct zfd_entry fds[ZFD_MAX];
    /* POSIX stdio redirection: -1 means the default console/tty, otherwise
     * the zfd number that fd 0/1/2 resolves to after dup2. */
    int stdio[3];
    /* Per-process open files (descriptors 3..VFS_FD_BASE+VFS_MAX_FILES-1).
     * fork() copies the table, so parent and child keep independent offsets. */
    struct vfs_file vfs_files[VFS_MAX_FILES];
    /* Working directory, inherited across fork and exec (Linux ABI). */
    char cwd[VFS_PATH_MAX];
    /* PR_SET_NAME thread name (16 bytes, NUL-terminated). */
    char name[16];
    /* umask(): the VFS has no permission model, but the call keeps the
     * process-visible value and returns the previous one. */
    u32 umask_value;
    /* sigaltstack(): handler stack and its SS_* state. */
    u64 altstack_sp;
    u64 altstack_size;
    u32 altstack_flags;
    u32 pad_alignment;
};

int user_range_ok(struct process *process, u64 pointer, u64 length);
int copy_path_from_user(struct process *process, char *destination,
                        usize capacity, u64 source);

struct process *process_alloc(void);
struct process *process_lookup(u64 pid);
void process_release_pages(struct process *process);
u64 process_brk(struct process *process, u64 requested);
void process_unmap_page(struct process *process, u64 virtual_address);
long process_anon_mremap(struct process *process, u64 old_address,
                         u64 old_size, u64 new_size, u32 flags,
                         u64 new_address);
long process_anon_mmap(struct process *process, u64 address, u64 length,
                       u32 prot, u32 flags);
long process_anon_munmap(struct process *process, u64 address, u64 length);
long process_anon_mprotect(struct process *process, u64 address, u64 length,
                           u32 prot);
long process_anon_madvise(struct process *process, u64 address, u64 length,
                          int advice);
int process_prepare_image(struct process *process, const u8 *image,
                          u64 image_size, const char *path, int argc,
                          const char **argv);

u64 process_map_page(struct process *process, u64 virtual_address,
                     u64 page_flags);
/* One-shot user-write tracer for TLS bring-up; the page faults once. */
void process_watch_page(struct process *process, u64 address);
int zxe_load_image(struct process *process, const u8 *image, u64 image_size,
                   const char *path, u64 *entry_out);
int process_user_write(struct process *process, u64 virtual_address,
                        const void *source, u64 length);
struct process *process_current(void);
void process_exit_current(int status) __attribute__((noreturn));

#endif
