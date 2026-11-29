#ifndef ZHAOXU_FREEBSD_IO287_NEWBUS_H
#define ZHAOXU_FREEBSD_IO287_NEWBUS_H

#include "core_abi.h"

/* Hand IO/287's v7 operation table to the newbus bridge.  The bridge is a
 * nexus-attached bus driver: identify creates io287bus0 and attach builds
 * real device_t children from the IO/287 device tree, so FreeBSD probes the
 * children instead of the personality walking a private shadow table. */
void zx_io287_newbus_bind(const struct zx_io287_ops *ops);

#endif
