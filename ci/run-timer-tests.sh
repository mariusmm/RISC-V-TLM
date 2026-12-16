#!/usr/bin/env bash
# Test the legacy Timer of the embedded profile (ci/timer/timer.S, #104): 4- and 8-byte
# accesses to mtime and mtimecmp, and the interrupt whatever half of mtimecmp is written last.
#
# Usage: ci/run-timer-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/timer)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/timer}
mkdir -p "$WORK"

status=0
for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    name=rv$xlen-timer
    elf=$WORK/$name.elf
    log=$WORK/$name.log
    if ! "${PREFIX}gcc" -march=rv${xlen}i_zicsr -mabi=$abi -static -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link-embedded.ld" "$ROOT/ci/timer/timer.S" -o "$elf" > "$log" 2>&1; then
        echo "FAIL  $name (build error, see $log)"; status=1; continue
    fi
    timeout 60 "$SIM" -c -R $xlen -M 100000000 -f "$elf" < /dev/null > "$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        echo "FAIL  $name (exit code $rc, see $log)"; status=1
    elif ! grep -q "timer ok" "$log"; then
        echo "FAIL  $name ($(grep -ao 'timer FAIL [0-9]' "$log" || echo 'no result'), see $log)"; status=1
    else
        echo "PASS  $name"
    fi
done
exit $status
