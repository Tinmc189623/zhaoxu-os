#!/bin/sh
# Zhaoxu OS - build Fedora 45's mkfs.btrfs for the host.
#
# The vendored tarball (third_party/fedora/45/btrfs-progs) is extracted into
# build/btrfs-progs and configured without the optional libraries this project
# does not vendor.  libuuid and libblkid come from tools/btrfs-host so
# a host without util-linux development headers can still build the tool.
#
# autoconf expands PKG_CONFIG/CFLAGS without quoting, so every generated path
# is staged under /tmp where the repository's spaces cannot break it.
#
# usage:
#   sh tools/btrfs-host/build.sh            # configure and build
#   sh tools/btrfs-host/build.sh --clean    # remove prior build products
#
# Prints the absolute path of the resulting mkfs.btrfs on success.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
TAR="$HERE/../../third_party/fedora/45/btrfs-progs/btrfs-progs-v7.1.tar.xz"
SRC="$HERE/../../build/btrfs-progs"
STAGE=${TMPDIR:-/tmp}/zhaoxu-btrfs-host
CC=${CC:-cc}

if [ "${1:-}" = "--clean" ]; then
    rm -rf "$STAGE"
    [ -f "$SRC/Makefile" ] && make -C "$SRC" clean >/dev/null 2>&1 || true
fi

if [ ! -f "$SRC/mkfs/main.c" ]; then
    if [ ! -f "$TAR" ]; then
        echo "btrfs-source-missing: $TAR" >&2
        exit 1
    fi
    rm -rf "$SRC"
    mkdir -p "$SRC"
    tar -xf "$TAR" -C "$SRC" --strip-components=1
fi

rm -rf "$STAGE"
mkdir -p "$STAGE"
cp -R "$HERE/include" "$STAGE/include"
$CC -O2 -fPIC -I"$STAGE/include" -c "$HERE/uuid.c" -o "$STAGE/uuid.o"
$CC -O2 -fPIC -I"$STAGE/include" -c "$HERE/blkid.c" -o "$STAGE/blkid.o"
ar rcs "$STAGE/libuuid.a" "$STAGE/uuid.o"
ar rcs "$STAGE/libblkid.a" "$STAGE/blkid.o"
cp "$HERE/pkg-config-shim" "$STAGE/pkg-config"
chmod +x "$STAGE/pkg-config"

BTRFS_HOST_DIR="$STAGE" \
PKG_CONFIG="$STAGE/pkg-config" \
CFLAGS="-O2 -I$STAGE/include" \
UUID_CFLAGS="-I$STAGE/include" UUID_LIBS="$STAGE/libuuid.a" \
BLKID_CFLAGS="-I$STAGE/include" BLKID_LIBS="$STAGE/libblkid.a" \
    sh -c 'cd "$1" && ./configure \
        --disable-zstd --disable-lzo --disable-libudev --disable-python \
        --disable-convert --disable-documentation --disable-backtrace \
        --disable-shared' sh "$SRC"

rm -f "$SRC/mkfs.btrfs" "$SRC/btrfs"
make -C "$SRC" -j"${JOBS:-4}" mkfs.btrfs btrfs
echo "$SRC/mkfs.btrfs"
