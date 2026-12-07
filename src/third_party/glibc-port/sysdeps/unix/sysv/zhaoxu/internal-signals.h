/* Special use of signals internally.  Zhaoxu version.
   Copyright (C) 2014-2026 Free Software Foundation, Inc.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.

   The GNU C Library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with the GNU C Library; if not, see
   <https://www.gnu.org/licenses/>.  */

#ifndef __INTERNAL_SIGNALS_H
# define __INTERNAL_SIGNALS_H

/* Kernel sigset width on x86_64 rt_sigprocmask. */
#ifndef __NSIG_BYTES
# define __NSIG_BYTES 8
#endif

#include <signal.h>
#include <sigsetops.h>
#include <stdbool.h>
#include <stddef.h>
#include <sysdep.h>

/* Zhaoxu reserves the first two real-time signals for NPTL, exactly like
 * the Linux port: 32 for cancellation and 33 for the set*id broadcast. */
#define SIGCANCEL       32
#define SIGTIMER        SIGCANCEL
#define SIGSETXID       33
#define RESERVED_SIGRT  2

/* siginfo.si_code value for tgkill()-generated signals (Linux ABI). */
#ifndef SI_TKILL
#define SI_TKILL (-6)
#endif

/* The kernel's rt_sigprocmask takes a fixed-width mask (8 bytes on x86_64),
 * so only the first word of glibc's sigset_t crosses the ABI. */
#define ZOS_KERNEL_SIGSET_SIZE 8

typedef sigset_t internal_sigset_t;

static inline bool
is_internal_signal (int sig)
{
  return (sig == SIGCANCEL) || (sig == SIGSETXID);
}

static inline void
clear_internal_signals (sigset_t *set)
{
  __sigdelset (set, SIGCANCEL);
  __sigdelset (set, SIGSETXID);
}

static inline int
internal_sigprocmask (int how, const internal_sigset_t *set,
		      internal_sigset_t *oldset)
{
  return INTERNAL_SYSCALL_CALL (rt_sigprocmask, how, set, oldset,
				ZOS_KERNEL_SIGSET_SIZE);
}

static inline void
internal_signal_block_all (internal_sigset_t *oset)
{
  internal_sigset_t set;
  __sigfillset (&set);
  (void) internal_sigprocmask (SIG_BLOCK, &set, oset);
}

static inline void
internal_signal_restore_set (const internal_sigset_t *set)
{
  (void) internal_sigprocmask (SIG_SETMASK, set, NULL);
}

static inline void
internal_signal_unblock_signal (int sig)
{
  internal_sigset_t set;
  __sigemptyset (&set);
  __sigaddset (&set, sig);
  (void) internal_sigprocmask (SIG_UNBLOCK, &set, NULL);
}

/* One-bit set for SIGTIMER, used by the POSIX timer thread. */
static const sigset_t sigtimer_set = {
  .__val = { [0] = __sigmask (SIGTIMER) }
};

static inline void
signal_unblock_sigtimer (void)
{
  internal_sigset_t set;
  __sigemptyset (&set);
  __sigaddset (&set, SIGTIMER);
  (void) internal_sigprocmask (SIG_UNBLOCK, &set, NULL);
}

#endif
