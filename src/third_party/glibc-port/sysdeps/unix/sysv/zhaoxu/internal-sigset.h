/* Internal sigset_t helpers for the Zhaoxu NPTL port.
 *
 * Zhaoxu's kernel sigset is the native glibc sigset_t, so the internal
 * operations are thin wrappers over sigsetops.h. */
#ifndef _INTERNAL_SIGSET_H
#define _INTERNAL_SIGSET_H 1

#include <signal.h>
#include <sigsetops.h>

typedef sigset_t internal_sigset_t;

static inline void
internal_sigset_from_sigset (internal_sigset_t *dst, const sigset_t *src)
{
  *dst = *src;
}

static inline void
internal_sigemptyset (internal_sigset_t *set)
{
  __sigemptyset (set);
}

static inline void
internal_sigfillset (internal_sigset_t *set)
{
  __sigfillset (set);
}

static inline void
internal_sigaddset (internal_sigset_t *set, int sig)
{
  __sigaddset (set, sig);
}

static inline void
internal_sigdelset (internal_sigset_t *set, int sig)
{
  __sigdelset (set, sig);
}

static inline int
internal_sigismember (const internal_sigset_t *set, int sig)
{
  return __sigismember (set, sig);
}

static inline int
internal_sigisemptyset (const internal_sigset_t *set)
{
  return __sigisemptyset (set);
}

static inline void
internal_sigandset (internal_sigset_t *dest, const internal_sigset_t *left,
                    const internal_sigset_t *right)
{
  __sigandset (dest, left, right);
}

static inline void
internal_sigorset (internal_sigset_t *dest, const internal_sigset_t *left,
                   const internal_sigset_t *right)
{
  __sigorset (dest, left, right);
}

#endif
