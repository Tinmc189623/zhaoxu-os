/* Internal getrandom hooks for Zhaoxu.
 *
 * fork.h and pthread_create.c call these through call_function_static_weak,
 * so the prototypes must exist even though the implementation has no vDSO
 * state (see the matching no-ops in getrandom.c). */
#ifndef _GETRANDOM_INTERNAL_H
#define _GETRANDOM_INTERNAL_H

#include <pthreadP.h>

extern void __getrandom_early_init (_Bool) attribute_hidden;
extern void __getrandom_fork_subprocess (void) attribute_hidden;
extern void __getrandom_vdso_release (struct pthread *curp) attribute_hidden;
extern void __getrandom_reset_state (struct pthread *curp) attribute_hidden;

#endif
