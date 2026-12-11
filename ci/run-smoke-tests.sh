#!/usr/bin/env bash
# Build the example programs in tests/ and run them on RISCV_TLM.
#
# Usage: ci/run-smoke-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix, with newlib (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/smoke)
#
# The examples do not report pass/fail themselves, so a test passes when:
#   - the simulator does not crash (exit code 0 = stopped, 3 = time limit reached), and
#   - every expected pattern (extended regex) appears in the output.
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/smoke}
mkdir -p "$WORK"

BARE="-O0 -nostdlib -march=rv32i_zicsr -mabi=ilp32 --entry main"
NEWLIB="-O0 -static -march=rv32imac_zicsr -mabi=ilp32 --specs=nosys.specs -w"
T=$ROOT/tests

# name | compiler flags and sources | simulated-time limit (ns) | expected patterns, separated by ';'
TESTS=(
  "trace|$BARE $T/C/trace/trace.c|1000000|^He"
  "trace2|$BARE $T/C/trace2/trace2.c|1000000|abcdefghij"
  "trace3|$BARE $T/C/trace3/trace3.c|1000000|^abcde"
  "malloc_test|$NEWLIB $T/C/malloc_test/malloc_test.c $T/C/malloc_test/helper_functions.c|100000000|Malloc Test;Test were OK"
  "dhrystone|$NEWLIB $T/C/dhrystone/dhrystone.c $T/C/dhrystone/helper_functions.c|2000000000|Execution starts;Execution ends;Int_Glob: +5"
  "freertos|$NEWLIB -I$T/FreeRTOS $T/FreeRTOS/*.c $T/FreeRTOS/portasm.S|2000000000|Starting FreeRTOS test;Task 1 starts;T1: Tick [0-9]{3}"
)

status=0
for entry in "${TESTS[@]}"; do
    IFS='|' read -r name flags max_ns patterns <<< "$entry"
    elf=$WORK/$name.elf
    log=$WORK/$name.log
    # shellcheck disable=SC2086 # flags and source globs are split on purpose
    if ! "${PREFIX}gcc" $flags -o "$elf" > "$log" 2>&1; then
        echo "FAIL  $name (build error, see $log)"; status=1; continue
    fi
    "${PREFIX}objcopy" -O ihex "$elf" "$elf.hex"
    timeout 300 "$SIM" -c -M "$max_ns" -f "$elf.hex" >> "$log" 2>&1 < /dev/null
    rc=$?
    if [ $rc -ne 0 ] && [ $rc -ne 3 ]; then
        echo "FAIL  $name (simulator exit code $rc, see $log)"; status=1; continue
    fi
    missing=""
    IFS=';' read -r -a pats <<< "$patterns"
    for p in "${pats[@]}"; do
        grep -Eq -- "$p" "$log" || missing="$missing '$p'"
    done
    if [ -n "$missing" ]; then
        echo "FAIL  $name (missing output:$missing, see $log)"; status=1
    else
        echo "PASS  $name"
    fi
done
exit $status
