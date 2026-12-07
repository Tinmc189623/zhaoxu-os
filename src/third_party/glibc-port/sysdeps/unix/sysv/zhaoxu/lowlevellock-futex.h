/* Zhaoxu wrapper: make CLOCK_REALTIME/CLOCK_MONOTONIC visible before the
   generic futex macros that test them are parsed. */
#ifndef ZHAOXU_LOWLEVELLOCK_FUTEX_WRAPPER_H
#define ZHAOXU_LOWLEVELLOCK_FUTEX_WRAPPER_H 1

#ifndef __ASSEMBLER__
#include <time.h>
#endif
#include_next <lowlevellock-futex.h>

#endif
