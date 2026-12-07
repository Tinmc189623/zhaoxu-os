/* Zhaoxu wrapper for the generic NPTL futex helpers.
   <time.h> supplies clockid_t and CLOCK_*, which the generic stub uses but
   does not include itself (the Linux build gets them through another path). */
#ifndef ZHAOXU_FUTEX_INTERNAL_WRAPPER_H
#define ZHAOXU_FUTEX_INTERNAL_WRAPPER_H 1

#include <time.h>
#include <atomic.h>
#include <lowlevellock-futex.h>
#include_next <futex-internal.h>

#endif
