#!/usr/bin/env bash
# Build the RTEMS 7 RISC-V toolchain (riscv-rtems7: binutils, GCC, newlib, GDB, rtems-tools with
# rtems-test) with the RTEMS Source Builder, at a pinned commit, and strip it (from about 6.4 GB
# to 1.6 GB). It takes about 1.5 h on 12 cores.
#
# Usage: ci/build-rtems-toolchain.sh <install prefix>
# Environment:
#   RSB_COMMIT  RTEMS Source Builder commit (default: the one below)
#   JOBS        parallel jobs (default: nproc)
#   WORK_DIR    where RSB is cloned and builds (default: build/rtems-rsb)
set -euo pipefail

PREFIX=$(realpath -m "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RSB_COMMIT=${RSB_COMMIT:-52ba0f63e18436af4a1525356bb54b8a9df29d28}
JOBS=${JOBS:-$(nproc)}
WORK=${WORK_DIR:-$ROOT/build/rtems-rsb}

if [ -x "$PREFIX/bin/riscv-rtems7-gcc" ] && [ -x "$PREFIX/bin/rtems-test" ]; then
    echo "The toolchain is already in $PREFIX"
    exit 0
fi

if [ ! -d "$WORK/.git" ]; then
    git clone -q https://gitlab.rtems.org/rtems/tools/rtems-source-builder.git "$WORK"
fi
git -C "$WORK" checkout -q "$RSB_COMMIT"

cd "$WORK/rtems"
../source-builder/sb-check
../source-builder/sb-set-builder --prefix="$PREFIX" --jobs="$JOBS" --log="$WORK/rsb.log" 7/rtems-riscv

# Strip the host programs and the debug information of the target libraries
find "$PREFIX/bin" "$PREFIX/libexec" -type f -perm -u+x -print0 \
    | while IFS= read -r -d '' f; do
        if file -b "$f" | grep -q '^ELF'; then strip "$f"; fi
    done
find "$PREFIX/lib/gcc" "$PREFIX/riscv-rtems7/lib" -name '*.a' -print0 \
    | xargs -0 "$PREFIX/bin/riscv-rtems7-strip" --strip-debug
du -sh "$PREFIX"
