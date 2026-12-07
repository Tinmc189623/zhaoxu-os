# Zhaoxu sysdeps build fragments.
#
# Linux builds these helpers from per-file Makefile entries in
# sysdeps/unix/sysv/linux; the port keeps a single not_cancel.c and the
# setvmaname helper, so it adds them to the subdirs that reference them.

ifeq ($(subdir),io)
sysdep_routines += not_cancel
endif

ifeq ($(subdir),misc)
sysdep_routines += setvmaname
sysdep_routines += gettid
endif

# The x86 tunable callbacks (set_hwcaps and friends) are referenced by
# cpu-features.c but the Linux sysdeps Makefile entry is not in this port's
# source list, so compile the implementation explicitly.  dl-rseq-symbols
# places __rseq_size/__rseq_offset in .data.rel.ro where NPTL can update
# them; the Linux build only adds it to ld.so.
ifeq ($(subdir),elf)
sysdep_routines += cpu-tunables
sysdep_routines += rseq_symbols
endif
