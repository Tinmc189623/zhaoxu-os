/* getrandom() for Zhaoxu.
 *
 * The Linux file wires a vDSO fast path; Zhaoxu has no vDSO, and the kernel
 * implements SYS_GETRANDOM (98) directly, so the wrapper is one syscall. */
#include <sys/random.h>
#include <errno.h>
#include <sysdep.h>

ssize_t
__getrandom (void *buffer, size_t length, unsigned int flags)
{
  return INLINE_SYSCALL_CALL (getrandom, buffer, length, flags);
}
libc_hidden_def (__getrandom)
weak_alias (__getrandom, getrandom)

/* NPTL's thread/fork bookkeeping calls these when the build defines
 * HAVE_GETRANDOM_VSYSCALL.  Zhaoxu has no vDSO state to reset, so they are
 * deliberate no-ops that keep the per-thread hooks linkable. */
struct pthread;
void
__getrandom_early_init (_Bool initial)
{
  (void) initial;
}
void
__getrandom_reset_state (struct pthread *curp)
{
  (void) curp;
}
void
__getrandom_vdso_release (struct pthread *curp)
{
  (void) curp;
}
void
__getrandom_fork_subprocess (void)
{
}

