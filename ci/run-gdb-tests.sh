#!/usr/bin/env bash
# Test the GDB server on RV32 and RV64 with two GDB sessions:
#   embedded (ci/gdb/session.gdb, prog.c): breakpoints, registers, backtrace, finish, memory
#     writes, watchpoints, stepping, CSRs, a device register read, Ctrl-C and kill
#   linux (ci/gdb/mmu.gdb, mmu.S): device registers through the bus in M-mode, then memory
#     at virtual addresses in S-mode with paging on, and an unmapped address
#   fp (ci/gdb/fp.gdb, fp.c; -F fd): float and double arguments and results in the f registers,
#     NaN-boxing, fflags and mstatus.FS, writes to an f register
#
# Usage: ci/run-gdb-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/gdb)
#   GDB_PORT      TCP port for the GDB server (default 1234)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
GDB=${PREFIX}gdb
WORK=${WORK_DIR:-$ROOT/build/gdb}
PORT=${GDB_PORT:-1234}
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
# run_session reads these arrays by name
# shellcheck disable=SC2016,SC2034
EMBEDDED_EXPECTED=(
    'Breakpoint 1, add \(a=0, b=0\)'
    '^#1 .* in main \(\)'
    '^\$3 = 1$'
    '^\$4 = 0x12345678$'
    'Breakpoint 1, add \(a=3, b=3\)'
    '^\$5 = 3$'
    'Value returned is \$6 = 6'
    '^\$7 = 1000$'
    '<acc>:[[:space:]]+1000$'
    '^Hardware watchpoint 2: acc$'
    '^Old value = 1000$'
    '^New value = 6$'
    '^Hardware read watchpoint 3: acc$'
    '^Value = 6$'
    'received: "0018'
    '^mstatus +0x1800'
    '^0x40004000:[[:space:]]+0x00000000$'
    'Program received signal SIGINT'
    '^\$8 = 1$'
    'Remote target\) killed'
)
# run_session reads these arrays by name
# shellcheck disable=SC2016,SC2034
LINUX_EXPECTED=(
    '^0x10000005:[[:space:]]+0x60$'
    '^0x10000007:[[:space:]]+0x00$'
    '^0xc000000:[[:space:]]+0x00000000$'
    '^mhartid +0x0'
    'Breakpoint 1, s_loop \(\)'
    '^\$1 = 0x12345678$'
    '^0x40000000:[[:space:]]+0x12345678$'
    '^\$2 = 1$'
    'Cannot access memory at address 0x10000005'
)

# run_session reads these arrays by name
# shellcheck disable=SC2016,SC2034
FP_EXPECTED=(
    'Breakpoint 1, scale \(x=1\.5, y=2\)'
    '^fa0 +\{float = 0, double = 1\.5\}'
    '^fa1 +\{float = 2, double = .*\(raw 0xffffffff40000000\)'
    'Value returned is \$3 = 3$'
    '^fflags +0x0'
    'Breakpoint 1, scale \(x=3, y=2\)'
    'Value returned is \$4 = 0\.010000000149011612$'
    '^fflags +0x1'
    '^\$5 = \{float = 0, double = 2\.5\}'
    '^mstatus +0x8.* FS:3 '
    'Remote target\) killed'
)

# run_session <name> <elf> <session.gdb> <interrupt: yes|no> <expected array name> <simulator args...>
run_session() {
    local name=$1 elf=$2 session=$3 interrupt=$4
    local -n expected=$5
    shift 5
    local simlog=$WORK/$name-sim.log
    local gdblog=$WORK/$name-gdb.log
    : > "$simlog"; : > "$gdblog"

    "$SIM" "$@" -g "$PORT" -f "$elf" > "$simlog" 2>&1 &
    local sim_pid=$!
    if ! wait_for "grep -q 'Waiting for GDB' '$simlog'" 10; then
        echo "FAIL  $name (the simulator did not wait for GDB, see $simlog)"
        kill $sim_pid 2>/dev/null; wait $sim_pid 2>/dev/null; return 1
    fi

    "$GDB" -q -batch -ex "target remote :$PORT" -x "$session" "$elf" > "$gdblog" 2>&1 &
    local gdb_pid=$!
    # The embedded session ends with a continue that only Ctrl-C stops: GDB sends it on SIGINT
    if [ "$interrupt" = yes ] && wait_for "grep -q '=== interrupt' '$gdblog'" 30; then
        sleep 1
        kill -INT $gdb_pid 2>/dev/null
    fi
    if ! wait_for "! kill -0 $gdb_pid 2>/dev/null" 30; then
        echo "FAIL  $name (GDB did not finish, see $gdblog)"
        kill $gdb_pid $sim_pid 2>/dev/null; wait $gdb_pid $sim_pid 2>/dev/null; return 1
    fi
    wait $gdb_pid 2>/dev/null

    # kill ends the simulation
    if ! wait_for "! kill -0 $sim_pid 2>/dev/null" 10; then
        echo "FAIL  $name (the simulator did not end after kill, see $simlog)"
        kill $sim_pid 2>/dev/null; wait $sim_pid 2>/dev/null; return 1
    fi
    wait $sim_pid
    local sim_rc=$? failed=0

    for re in "${expected[@]}"; do
        if ! grep -Eq "$re" "$gdblog"; then
            echo "      missing: $re"; failed=1
        fi
    done
    if [ $sim_rc -ne 0 ]; then
        echo "      simulator exit code $sim_rc"; failed=1
    fi
    if [ $failed -ne 0 ]; then
        echo "FAIL  $name (see $gdblog and $simlog)"; return 1
    fi
    echo "PASS  $name"
}

status=0
for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi

    name=rv$xlen-gdb
    elf=$WORK/$name.elf
    if ! "${PREFIX}gcc" -g -O0 -march=rv${xlen}i -mabi=$abi -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/gdb/link.ld" "$ROOT/ci/gdb/start.S" "$ROOT/ci/gdb/prog.c" -o "$elf" > "$WORK/$name-build.log" 2>&1; then
        echo "FAIL  $name (build error, see $WORK/$name-build.log)"; status=1
    else
        run_session "$name" "$elf" "$ROOT/ci/gdb/session.gdb" yes EMBEDDED_EXPECTED -R $xlen || status=1
    fi

    name=rv$xlen-gdb-linux
    elf=$WORK/$name.elf
    if ! "${PREFIX}gcc" -g -march=rv${xlen}i_zicsr -mabi=$abi -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link.ld" "$ROOT/ci/gdb/mmu.S" -o "$elf" > "$WORK/$name-build.log" 2>&1; then
        echo "FAIL  $name (build error, see $WORK/$name-build.log)"; status=1
    else
        run_session "$name" "$elf" "$ROOT/ci/gdb/mmu.gdb" no LINUX_EXPECTED -P linux -R $xlen || status=1
    fi

    name=rv$xlen-gdb-fp
    elf=$WORK/$name.elf
    if ! "${PREFIX}gcc" -g -O0 -march=rv${xlen}imafd -mabi=${abi}d -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/gdb/link.ld" "$ROOT/ci/gdb/start.S" "$ROOT/ci/gdb/fp.c" -o "$elf" > "$WORK/$name-build.log" 2>&1; then
        echo "FAIL  $name (build error, see $WORK/$name-build.log)"; status=1
    else
        run_session "$name" "$elf" "$ROOT/ci/gdb/fp.gdb" no FP_EXPECTED -R $xlen -F fd || status=1
    fi
done
exit $status
