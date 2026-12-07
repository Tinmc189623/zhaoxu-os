/* Old-style Unix parameters and limits.  Zhaoxu version.
 * The Linux header reads <linux/limits.h> and <linux/param.h>; the port
 * states the values directly (4 KiB pages, 128 KiB argv/env block). */
#ifndef _SYS_PARAM_H
#error "Never use <bits/param.h> directly; include <sys/param.h> instead."
#endif

#ifndef ARG_MAX
# define ARG_MAX 131072
#endif

#define EXEC_PAGESIZE 4096
#define MAXSYMLINKS   20
#define NOFILE        256
#define NCARGS        131072
