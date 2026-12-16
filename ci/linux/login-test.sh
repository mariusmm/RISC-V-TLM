#!/usr/bin/env bash
# Boot the Buildroot user space built by "ROOTFS=buildroot ci/linux/build.sh" on RISCV_TLM
# (RV64, linux profile, with the F and D extensions: the user space is rv64gc, hard float),
# log in as root at the console, type a few commands (each one after the shell prompt appears),
# check their output, and power off with busybox's poweroff (the simulator must end with exit
# code 0).
#
# Usage: ci/linux/login-test.sh <RISCV_TLM binary> [build directory (default build/linux-buildroot)]
# Environment:
#   MAX_NS   simulated-time limit (default 120000000000, 120 s)
#   TIMEOUT  host-time limit in seconds (default 1800)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIR=$(realpath "${2:-$ROOT/build/linux-buildroot}")
MAX_NS=${MAX_NS:-120000000000}
TIMEOUT=${TIMEOUT:-1800}

log=$DIR/login.log
fifo=$DIR/login.in
rm -f "$fifo" "$log"
mkfifo "$fifo"
timeout "$TIMEOUT" "$SIM" -c -P linux -R 64 -F fd -M "$MAX_NS" -s 80000000 \
    -l "$DIR/fw_jump.bin@80000000" -l "$DIR/Image@80200000" -A "console=ttyS0 earlycon=sbi" \
    < "$fifo" > "$log" 2>&1 &
sim=$!
exec 3> "$fifo"

wait_for() {   # pattern, count: wait until the log holds count matches of pattern
    local deadline=$((SECONDS + TIMEOUT))
    while [ "$(grep -aoE -- "$1" "$log" | wc -l)" -lt "$2" ]; do
        kill -0 $sim 2> /dev/null || return 1
        [ $SECONDS -lt $deadline ] || return 1
        sleep 1
    done
}

prompts=0
send() {   # command: wait for the next shell prompt, then type the command
    prompts=$((prompts + 1))
    wait_for "^# " "$prompts" || return 1
    printf '%s\n' "$1" >&3
}

if wait_for "login: " 1; then
    printf 'root\n' >&3
    # busybox awk computes in double precision (with the D extension, in hardware); it has no libm
    for command in "uname -a" "cat /proc/cpuinfo" "echo hello from busybox" "ls /" \
                   "awk 'BEGIN { printf \"fp: %.12f\\n\", 22 / 7 * 1.5 }'" "poweroff"; do
        send "$command" || break
    done
fi
exec 3>&-
wait $sim
rc=$?
rm -f "$fifo"

missing=""
for pattern in "^OpenSBI v" "Linux version" "Welcome to RISC-V TLM" "login: root" \
               "^Linux riscv-tlm 6\.[0-9.]+ .* riscv64 GNU/Linux" "mmu[[:space:]]+: sv39" \
               "^isa[[:space:]]+: rv64imafdc" "^hello from busybox" "^fp: 4\.714285714286" \
               "reboot: Power down" "^Power off"; do
    grep -aqE -- "$pattern" "$log" || missing="$missing '$pattern'"
done
if [ $rc -ne 0 ] || [ -n "$missing" ]; then
    echo "FAIL  login (exit code $rc, missing:$missing, see $log)"
    exit 1
fi
echo "PASS  login ($(grep -a "Total elapsed time" "$log"))"
