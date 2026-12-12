#!/usr/bin/env bash
# Run the Linux stack built by ci/linux/build.sh interactively: OpenSBI, then Linux, then
# the small shell of /init on the UART console (type "poweroff" to end).
#
# Usage: ci/linux/run.sh <RISCV_TLM binary> [build directory (default build/linux)] [simulator options...]
# Example: ci/linux/run.sh build/RISCV_TLM build/linux -A "console=ttyS0 earlycon=sbi tlm.shell loglevel=4"
set -euo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIR=$(realpath "${2:-$ROOT/build/linux}")
shift $(($# >= 2 ? 2 : 1))
ARGS=("$@")
if [ ${#ARGS[@]} -eq 0 ]; then
    ARGS=(-A "console=ttyS0 earlycon=sbi tlm.shell")
fi

exec "$SIM" -c -P linux -R 64 -s 80000000 \
    -l "$DIR/fw_jump.bin@80000000" -l "$DIR/Image@80200000" "${ARGS[@]}"
