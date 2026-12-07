/* Zhaoxu OS - clone() thread regression (SYS_CLONE, SYS_EXIT).
 *
 * Two CLONE_THREAD threads share this address space, each bumps an atomic
 * word and leaves through SYS_EXIT; the main thread waits for both and checks
 * that the kernel cleared each CLONE_CHILD_CLEARTID word.
 */
#include "userlib.h"

#define CLONE_VM              0x00000100
#define CLONE_FS              0x00000200
#define CLONE_FILES           0x00000400
#define CLONE_SIGHAND         0x00000800
#define CLONE_THREAD          0x00010000
#define CLONE_SYSVSEM         0x00040000
#define CLONE_PARENT_SETTID   0x00100000
#define CLONE_CHILD_CLEARTID  0x00200000
#define CLONE_CHILD_SETTID    0x01000000

#define CLONE_FLAGS (CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | \
                     CLONE_THREAD | CLONE_SYSVSEM | CLONE_PARENT_SETTID | \
                     CLONE_CHILD_CLEARTID | CLONE_CHILD_SETTID)

#define THREAD_STACK_BYTES 16384

long raw_clone(unsigned long flags, void *stack, int *parent_tid,
               int *child_tid, unsigned long tls);

void clone_thread_body(long argument);

__asm__(
    ".text\n"
    ".global raw_clone\n"
    ".type raw_clone,@function\n"
    "raw_clone:\n"
    "    movq %rcx, %r10\n"      /* 4th C argument -> kernel's r10 */
    "    movl $147, %eax\n"      /* SYS_CLONE */
    "    int $0x80\n"
    "    testq %rax, %rax\n"
    "    jz 1f\n"
    "    ret\n"
    "1:\n"
    "    xorl %edi, %edi\n"
    "    call clone_thread_body\n"
    "    ud2\n"
    ".size raw_clone, .-raw_clone\n");

static unsigned int g_done;
static unsigned int g_release;
static int g_parent_tid_a;
static int g_parent_tid_b;
static int g_child_tid_a;
static int g_child_tid_b;
static unsigned char g_stack_a[THREAD_STACK_BYTES] __attribute__((aligned(16)));
static unsigned char g_stack_b[THREAD_STACK_BYTES] __attribute__((aligned(16)));

void clone_thread_body(long argument)
{
    (void)argument;
    while (!__atomic_load_n(&g_release, __ATOMIC_SEQ_CST))
        __asm__ volatile("pause");
    __atomic_add_fetch(&g_done, 1, __ATOMIC_SEQ_CST);
    syscall3(SYS_EXIT, 0, 0, 0);
    for (;;)
        ;
}

static int fail(const char *reason)
{
    u_puts("[clone] FAIL: ");
    u_puts(reason);
    u_puts("\n");
    return 1;
}

int user_main(long *stack)
{
    (void)stack;

    long first = raw_clone(CLONE_FLAGS, g_stack_a + sizeof(g_stack_a),
                           &g_parent_tid_a, &g_child_tid_a, 0);
    if (first <= 0)
        return fail("clone-a");
    long second = raw_clone(CLONE_FLAGS, g_stack_b + sizeof(g_stack_b),
                            &g_parent_tid_b, &g_child_tid_b, 0);
    if (second <= 0)
        return fail("clone-b");
    if (first == second)
        return fail("unique-tids");
    if (g_parent_tid_a != (int)first || g_parent_tid_b != (int)second)
        return fail("parent-tid");

    struct zos_timespec nap;
    nap.seconds = 0;
    nap.nanoseconds = 1000000;

    /* The child writes its CHILD_SETTID word when its kernel entry runs, so
     * the parent waits for both words instead of assuming an order.  The
     * workers spin on g_release, so neither can clear its word yet. */
    long waited = 0;
    while ((g_child_tid_a != (int)first || g_child_tid_b != (int)second) &&
           waited < 2000) {
        sys_nanosleep(&nap, 0);
        waited++;
    }
    if (g_child_tid_a != (int)first || g_child_tid_b != (int)second)
        return fail("child-tid");
    u_puts("[clone] created PASS\n");

    /* Let both workers run their bodies; the main thread must stay alive
     * until they leave, because exit_group() teardown with live threads is
     * still an open gap. */
    __atomic_store_n(&g_release, 1, __ATOMIC_SEQ_CST);
    waited = 0;
    while (__atomic_load_n(&g_done, __ATOMIC_SEQ_CST) < 2 && waited < 2000) {
        sys_nanosleep(&nap, 0);
        waited++;
    }
    if (__atomic_load_n(&g_done, __ATOMIC_SEQ_CST) != 2)
        return fail("threads-ran");
    u_puts("[clone] threads PASS\n");

    /* CLONE_CHILD_CLEARTID: the kernel zeroes each word when its thread
     * leaves, which is what glibc's futex-based join waits on. */
    waited = 0;
    while ((g_child_tid_a || g_child_tid_b) && waited < 2000) {
        sys_nanosleep(&nap, 0);
        waited++;
    }
    if (g_child_tid_a || g_child_tid_b)
        return fail("clear-child-tid");
    u_puts("[clone] clear-tid PASS\n");

    u_puts("[clone] CLONE_TEST exit 0\n");
    return 0;
}
