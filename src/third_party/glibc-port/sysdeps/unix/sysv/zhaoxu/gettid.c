/* gettid() for the Zhaoxu port: one SYS_GETTID (90) call. */
#include <unistd.h>
#include <sysdep.h>

pid_t
__gettid (void)
{
    return (pid_t) INLINE_SYSCALL_CALL (gettid);
}
libc_hidden_def (__gettid)
weak_alias (__gettid, gettid)

/* libc-start calls this through a weak reference that Linux leaves
 * undefined; at the Zhaoxu 1 TiB base an unresolved PC-relative call
 * overflows, so provide the no-op the weak path would have skipped. */
void
__pthread_initialize_minimal (void)
{
}
