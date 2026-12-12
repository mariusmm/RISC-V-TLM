#!/usr/bin/env bash
# Boot the Linux test stack built by ci/linux/build.sh on RISCV_TLM (RV64, linux profile):
#   1. boot: /init prints its marker, /proc/cpuinfo and /proc/interrupts, and powers off
#      (the simulator must end with exit code 0);
#   2. shell: with "tlm.shell" on the kernel command line, type commands at the /init shell
#      through the UART (each one after the prompt appears) and check their output.
#
# Usage: ci/linux/boot-test.sh <RISCV_TLM binary> [build directory (default build/linux)]
# Environment:
#   MAX_NS   simulated-time limit per boot (default 20000000000, 20 s)
#   TIMEOUT  host-time limit per boot in seconds (default 900)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIR=$(realpath "${2:-$ROOT/build/linux}")
MAX_NS=${MAX_NS:-20000000000}
TIMEOUT=${TIMEOUT:-900}
BOOT=(-c -P linux -R 64 -M "$MAX_NS" -s 80000000 -l "$DIR/fw_jump.bin@80000000" -l "$DIR/Image@80200000")
status=0

expect_in() {   # log, patterns...
    local log=$1 missing=""
    shift
    for pattern in "$@"; do
        grep -aqE -- "$pattern" "$log" || missing="$missing '$pattern'"
    done
    echo "$missing"
}

# 1. Boot and power off
log=$DIR/boot.log
timeout "$TIMEOUT" "$SIM" "${BOOT[@]}" < /dev/null > "$log" 2>&1
rc=$?
missing=$(expect_in "$log" "^OpenSBI v" "Linux version" "RISCV-TLM init: started" "mmu[[:space:]]+: sv39" \
          "ttyS0" "reboot: Power down" "^Power off")
if [ $rc -ne 0 ] || [ -n "$missing" ]; then
    echo "FAIL  boot (exit code $rc, missing:$missing, see $log)"; status=1
else
    echo "PASS  boot ($(grep -a "Total elapsed time" "$log"))"
fi

# 2. Shell: commands are sent only when the prompt is there (input sent earlier would be lost)
log=$DIR/shell.log
fifo=$DIR/shell.in
rm -f "$fifo" "$log"
mkfifo "$fifo"
timeout "$TIMEOUT" "$SIM" "${BOOT[@]}" -A "console=ttyS0 earlycon=sbi tlm.shell" < "$fifo" > "$log" 2>&1 &
sim=$!
exec 3> "$fifo"
send() {   # command: wait for prompt number $prompts, then type the command
    local deadline=$((SECONDS + TIMEOUT))
    while [ "$(grep -ao 'tlm# ' "$log" | wc -l)" -lt "$prompts" ]; do
        kill -0 $sim 2> /dev/null || return 1
        [ $SECONDS -lt $deadline ] || return 1
        sleep 1
    done
    printf '%s\n' "$1" >&3
    prompts=$((prompts + 1))
}
prompts=1
for command in "uname" "echo hello from the console" "interrupts" "cat /proc/version" "sleep 2" "poweroff"; do
    send "$command" || break
done
exec 3>&-
wait $sim
rc=$?
rm -f "$fifo"
missing=$(expect_in "$log" "^Linux 6\.[0-9.]+ riscv64" "^hello from the console" \
          "SiFive PLIC +10 .*ttyS0" "^Linux version" "^Power off")
# "sleep 2" takes 2 s of simulated time (the timer interrupt ends it; the CPU waits in WFI)
slept=$(grep -aoE "^sleep (start|end): [0-9.]+" "$log" | awk '{print $3}' | paste -sd' ')
if ! awk -v t="$slept" 'BEGIN { n = split(t, v, " "); d = v[2] - v[1]; exit !(n == 2 && d >= 1.99 && d < 2.2) }'; then
    missing="$missing sleep 2 took 2 s (uptimes: $slept)"
fi
if [ $rc -ne 0 ] || [ -n "$missing" ]; then
    echo "FAIL  shell (exit code $rc, missing:$missing, see $log)"; status=1
else
    echo "PASS  shell ($(grep -a "Total elapsed time" "$log"))"
fi
exit $status
