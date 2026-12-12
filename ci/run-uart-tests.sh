#!/usr/bin/env bash
# Test the UART console (linux profile): the programs print a prompt, read a line
# from stdin through the UART and print it back in upper case.
#   echo:     polls the line status register
#   echo_irq: reads in the interrupt handler (UART -> PLIC -> machine external interrupt)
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
for prog in echo echo_irq; do
  for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    name=rv$xlen-$prog
    elf=$WORK/$name.elf
    log=$WORK/$name.log
    if ! "${PREFIX}gcc" -march=rv${xlen}i_zicsr -mabi=$abi -static -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link.ld" "$ROOT/ci/uart/$prog.S" -o "$elf" > "$log" 2>&1; then
        echo "FAIL  $name (build error, see $log)"; status=1; continue
    fi
    printf 'hello, uart\n' | timeout 60 "$SIM" -c -P linux -R $xlen -M 100000000 -f "$elf" > "$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        echo "FAIL  $name (exit code $rc, see $log)"; status=1
    elif ! grep -q "echo ready" "$log" || ! grep -q "HELLO, UART" "$log"; then
        echo "FAIL  $name (missing output, see $log)"; status=1
    else
        echo "PASS  $name"
    fi
  done
done
exit $status
