/* Zhaoxu wrapper for ldsodefs.h.
 *
 * The generic header defines PROCINFO_CLASS to EXTERN and then #undefs
 * EXTERN at the end.  dl-support.c includes dl-procruntime.c again after
 * that point, so the stale PROCINFO_CLASS would expand to the literal token
 * EXTERN.  Clearing both macros here lets the later include define them. */
#ifndef ZHAOXU_LDSODEFS_WRAPPER_H
#define ZHAOXU_LDSODEFS_WRAPPER_H 1

/* The Linux configure fragment normally sets this: the kernel passes an
 * auxiliary vector, so libc-start must call _dl_aux_init to learn AT_PHDR
 * and locate PT_TLS.  It must be visible before the generic header's own
 * conditionals are parsed. */
#ifndef HAVE_AUX_VECTOR
# define HAVE_AUX_VECTOR 1
#endif

#include_next <ldsodefs.h>

#undef PROCINFO_CLASS
#undef PROCINFO_DECL

#endif
