#!/usr/bin/env bash
# Test the UART console (linux profile): ci/uart/echo.S prints a prompt, reads a
# line from stdin through the UART and prints it back in upper case.
#
# Usage: ci/run-uart-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/uart)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/uart}
mkdir -p "$WORK"

status=0
for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    elf=$WORK/echo_rv$xlen.elf
    log=$WORK/echo_rv$xlen.log
    if ! "${PREFIX}gcc" -march=rv${xlen}i_zicsr -mabi=$abi -static -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link.ld" "$ROOT/ci/uart/echo.S" -o "$elf" > "$log" 2>&1; then
        echo "FAIL  rv$xlen-echo (build error, see $log)"; status=1; continue
    fi
    printf 'hello, uart\n' | timeout 60 "$SIM" -c -P linux -R $xlen -M 100000000 -f "$elf" > "$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        echo "FAIL  rv$xlen-echo (exit code $rc, see $log)"; status=1
    elif ! grep -q "UART echo ready" "$log" || ! grep -q "HELLO, UART" "$log"; then
        echo "FAIL  rv$xlen-echo (missing output, see $log)"; status=1
    else
        echo "PASS  rv$xlen-echo"
    fi
done
exit $status
