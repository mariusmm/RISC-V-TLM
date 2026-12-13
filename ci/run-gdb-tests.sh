#!/usr/bin/env bash
# Test the GDB server (-D) on RV32 and RV64: GDB runs ci/gdb/session.gdb against a small
# program and the output is checked for breakpoints, registers, backtrace, finish, memory
# writes, stepping, a CSR read, Ctrl-C and kill.
#
# Usage: ci/run-gdb-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/gdb)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
GDB=${PREFIX}gdb
WORK=${WORK_DIR:-$ROOT/build/gdb}
mkdir -p "$WORK"

# Waits up to $2 seconds for the command in $1 to succeed
wait_for() {
    local deadline=$((SECONDS + $2))
    until eval "$1"; do
        [ $SECONDS -ge $deadline ] && return 1
        sleep 0.1
    done
}

# Expected lines in the GDB output (extended regular expressions: the $ are literal)
# shellcheck disable=SC2016
EXPECTED=(
    'Breakpoint 1, add \(a=0, b=0\)'
    '^#1 .* in main \(\)'
    '^\$3 = 1$'
    '^\$4 = 0x12345678$'
    'Breakpoint 1, add \(a=3, b=3\)'
    '^\$5 = 3$'
    'Value returned is \$6 = 6'
    '^\$7 = 1000$'
    '<acc>:[[:space:]]+1000$'
    'received: "0018'
    'Program received signal SIGINT'
    '^\$8 = 1$'
    'Remote target\) killed'
)

status=0
for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    name=rv$xlen-gdb
    elf=$WORK/$name.elf
    simlog=$WORK/$name-sim.log
    gdblog=$WORK/$name-gdb.log
    : > "$simlog"; : > "$gdblog"

    if ! "${PREFIX}gcc" -g -O0 -march=rv${xlen}i -mabi=$abi -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/gdb/link.ld" "$ROOT/ci/gdb/start.S" "$ROOT/ci/gdb/prog.c" -o "$elf" > "$gdblog" 2>&1; then
        echo "FAIL  $name (build error, see $gdblog)"; status=1; continue
    fi

    "$SIM" -D -R $xlen -f "$elf" > "$simlog" 2>&1 &
    sim_pid=$!
    if ! wait_for "grep -q 'Waiting for GDB' '$simlog'" 10; then
        echo "FAIL  $name (the simulator did not wait for GDB, see $simlog)"; status=1
        kill $sim_pid 2>/dev/null; wait $sim_pid 2>/dev/null; continue
    fi

    "$GDB" -q -batch -x "$ROOT/ci/gdb/session.gdb" "$elf" > "$gdblog" 2>&1 &
    gdb_pid=$!
    # The session ends with a continue that only Ctrl-C stops: GDB sends it on SIGINT
    if wait_for "grep -q '=== interrupt' '$gdblog'" 30; then
        sleep 1
        kill -INT $gdb_pid 2>/dev/null
    fi
    if ! wait_for "! kill -0 $gdb_pid 2>/dev/null" 30; then
        echo "FAIL  $name (GDB did not finish, see $gdblog)"; status=1
        kill $gdb_pid $sim_pid 2>/dev/null; wait $gdb_pid $sim_pid 2>/dev/null; continue
    fi
    wait $gdb_pid 2>/dev/null

    # kill ends the simulation
    if ! wait_for "! kill -0 $sim_pid 2>/dev/null" 10; then
        echo "FAIL  $name (the simulator did not end after kill, see $simlog)"; status=1
        kill $sim_pid 2>/dev/null; wait $sim_pid 2>/dev/null; continue
    fi
    wait $sim_pid; sim_rc=$?

    failed=0
    for re in "${EXPECTED[@]}"; do
        if ! grep -Eq "$re" "$gdblog"; then
            echo "      missing: $re"; failed=1
        fi
    done
    if [ $sim_rc -ne 0 ]; then
        echo "      simulator exit code $sim_rc"; failed=1
    fi
    if [ $failed -ne 0 ]; then
        echo "FAIL  $name (see $gdblog and $simlog)"; status=1
    else
        echo "PASS  $name"
    fi
done
exit $status
