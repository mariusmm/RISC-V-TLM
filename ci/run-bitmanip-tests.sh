#!/usr/bin/env bash
# Test the bit-manipulation and Zicond extensions (#106) on the embedded profile, RV32 and RV64:
# ci/bitmanip runs every Zba, Zbb, Zbs and Zicond instruction on edge values and pseudo-random
# operands and compares it with a reference built without the extensions.
#   - with -X b,zicond the program must print "bitmanip ok" and exit with code 0;
#   - without -X its first such instruction must be an illegal instruction (exit code 1).
#
# Usage: ci/run-bitmanip-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/bitmanip)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/bitmanip}
SRC=$ROOT/ci/bitmanip
mkdir -p "$WORK"
status=0

for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    name=rv$xlen-bitmanip
    elf=$WORK/$name.elf
    log=$WORK/$name.log
    common=(-mabi=$abi -O2 -mcmodel=medany -ffreestanding -nostdlib -nostartfiles -I"$SRC")
    # The reference and the output (with the trap handler) without the extensions, the
    # instructions under test with them
    if ! { "${PREFIX}gcc" "${common[@]}" -march=rv${xlen}imac_zicsr -c "$SRC/reference.c" -o "$WORK/$name-ref.o" &&
           "${PREFIX}gcc" "${common[@]}" -march=rv${xlen}imac_zicsr -c "$SRC/report.c" -o "$WORK/$name-report.o" &&
           "${PREFIX}gcc" "${common[@]}" -march=rv${xlen}imac_zicsr_zicond_zba_zbb_zbs \
               -T"$ROOT/ci/loader/link-embedded.ld" "$SRC/start.S" "$SRC/bitmanip.c" "$WORK/$name-ref.o" \
               "$WORK/$name-report.o" -lgcc -o "$elf"; } > "$log" 2>&1; then
        echo "FAIL  $name (build error, see $log)"; status=1; continue
    fi

    timeout 300 "$SIM" -c -R $xlen -X b,zicond -M 20000000000 -f "$elf" < /dev/null > "$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ] || ! grep -aq "bitmanip ok" "$log"; then
        echo "FAIL  $name (exit code $rc, see $log)"; status=1
    else
        echo "PASS  $name ($(grep -ao 'bitmanip ok [0-9]*' "$log" | sed 's/bitmanip ok //') checks)"
    fi

    # Without -X: an illegal instruction, reported by the program's trap handler
    log_off=$WORK/$name-off.log
    timeout 60 "$SIM" -c -R $xlen -M 100000000 -f "$elf" < /dev/null > "$log_off" 2>&1
    rc=$?
    if [ $rc -ne 1 ] || ! grep -aq "bitmanip: illegal instruction" "$log_off"; then
        echo "FAIL  $name-off (exit code $rc, expected an illegal instruction, see $log_off)"; status=1
    else
        echo "PASS  $name-off (illegal instruction without -X)"
    fi
done
exit $status
