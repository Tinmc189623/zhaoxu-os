/*
 * Zhaoxu OS - clone() threads (SYS_CLONE).
 *
 * The scheduler already runs several kernel threads per address space; this
 * file supplies the user-visible call.  Only the glibc NPTL combination
 * (CLONE_THREAD + CLONE_VM and the related sharing flags) is accepted; a
 * fork-style clone keeps using SYS_FORK.  The child returns to Ring3 at the
 * instruction after the caller's int 0x80 with rax = 0 and the requested
 * stack, exactly like a pthread start routine expects.
 */
#include <kprintf.h>
#include <mem.h>
#include <string.h>
#include <thread.h>
#include <types.h>

#include "linux_abi.h"
#include "process_internal.h"

#define CLONE_VM             0x00000100ULL
#define CLONE_FS             0x00000200ULL
#define CLONE_FILES          0x00000400ULL
#define CLONE_SIGHAND        0x00000800ULL
#define CLONE_THREAD         0x00010000ULL
#define CLONE_SYSVSEM        0x00040000ULL
#define CLONE_SETTLS         0x00080000ULL
#define CLONE_PARENT_SETTID  0x00100000ULL
#define CLONE_CHILD_CLEARTID 0x00200000ULL
#define CLONE_CHILD_SETTID   0x01000000ULL

#define CLONE_SUPPORTED                                                    \
    (CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD |    \
     CLONE_SYSVSEM | CLONE_SETTLS | CLONE_PARENT_SETTID |                  \
     CLONE_CHILD_CLEARTID | CLONE_CHILD_SETTID)

#define USER_LIMIT 0x0000018000000000ULL

#define EINVAL_CODE 22
#define ENOMEM_CODE 12
#define ENOSYS_CODE 38
#define EFAULT_CODE 14

struct clone_request {
    struct user_context context;
    struct process *process;
    u64 child_tid;
    u64 tls;
    u32 flags;
    u32 pad;
};

/* Implemented in arch/x86_64/user.S. */
void user_enter_context(const struct user_context *context);

/* Child thread body: publish the tid word, install TLS, then enter Ring3. */
static void clone_thread_entry(void *argument)
{
    struct clone_request *request = (struct clone_request *)argument;
    struct thread *thread = sched_current();
    u64 child_tid = request->child_tid;
    u64 tls = request->tls;
    u32 flags = request->flags;
    struct user_context context = request->context;
    struct process *process = request->process;

    kfree(request);

    __atomic_add_fetch(&process->thread_count, 1, __ATOMIC_ACQ_REL);
    if ((flags & CLONE_SETTLS) && tls)
        thread_set_fs_base(thread, tls);
    if ((flags & CLONE_CHILD_CLEARTID) && child_tid)
        thread->clear_child_tid = child_tid;
    if ((flags & CLONE_CHILD_SETTID) && child_tid) {
        u32 tid = thread->tid;
        process_user_write(process, child_tid, &tid, sizeof(tid));
    }

    user_enter_context(&context);
    process_exit_current(-1);
}

long sys_clone(struct process *process, struct interrupt_frame *frame,
               u64 flags, u64 child_stack, u64 parent_tid, u64 child_tid,
               u64 tls)
{
    if (!process || !frame || !process->space)
        return -EINVAL_CODE;
    if (flags & ~CLONE_SUPPORTED)
        return -ENOSYS_CODE;
    if (!(flags & CLONE_THREAD) || !(flags & CLONE_VM))
        return -ENOSYS_CODE;
    if (!child_stack || (child_stack & 0xF) || child_stack >= USER_LIMIT)
        return -EINVAL_CODE;
    if (user_range_ok(process, child_stack - 256, 256) != 1)
        return -EFAULT_CODE;
    if ((flags & CLONE_PARENT_SETTID) &&
        user_range_ok(process, parent_tid, sizeof(u32)) != 1)
        return -EFAULT_CODE;
    if ((flags & (CLONE_CHILD_SETTID | CLONE_CHILD_CLEARTID)) &&
        user_range_ok(process, child_tid, sizeof(u32)) != 1)
        return -EFAULT_CODE;
    if ((flags & CLONE_SETTLS) && (!tls || tls >= USER_LIMIT))
        return -EINVAL_CODE;

    struct clone_request *request = kzalloc(sizeof(*request));
    if (!request)
        return -ENOMEM_CODE;
    request->process = process;
    request->child_tid = child_tid;
    request->tls = tls;
    request->flags = (u32)flags;
    request->context.rbx = frame->rbx;
    request->context.rbp = frame->rbp;
    request->context.r12 = frame->r12;
    request->context.r13 = frame->r13;
    request->context.r14 = frame->r14;
    request->context.r15 = frame->r15;
    request->context.rip = frame->rip;
    request->context.rflags = frame->rflags | 0x200;
    request->context.rsp = child_stack;

    struct thread *thread = kthread_create_ctx(
        "clone", clone_thread_entry, request, -1, process->space->cr3,
        process->space, process);
    if (!thread) {
        kfree(request);
        return -ENOMEM_CODE;
    }

    u32 tid = thread->tid;
    if (flags & CLONE_PARENT_SETTID)
        process_user_write(process, parent_tid, &tid, sizeof(tid));
    return (long)tid;
}
