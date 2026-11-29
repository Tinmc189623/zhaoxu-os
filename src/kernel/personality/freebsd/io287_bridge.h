#ifndef ZHAOXU_FREEBSD_IO287_BRIDGE_H
#define ZHAOXU_FREEBSD_IO287_BRIDGE_H

#include "core_abi.h"

/* Register the personality's block/display drivers with IO/287 and run the
 * match.  Called from the port entry before mi_startup(): the device table is
 * the personality's own, created from IO/287 nodes. */
int zx_io287_bridge_attach(const struct zx_io287_ops *ops);
zx_u32 zx_io287_bridge_count(void);

#endif
