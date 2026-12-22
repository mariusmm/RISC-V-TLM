#!/usr/bin/env bash
# Boot the Linux test stack built by ci/linux/build.sh on RISCV_TLM (RV64, linux profile):
#   1. boot: /init prints its marker, /proc/cpuinfo and /proc/interrupts, and powers off
#      (the simulator must end with exit code 0);
#   2. shell: with "tlm.shell" on the kernel command line, type commands at the /init shell
#      through the UART (each one after the prompt appears) and check their output;
#   3. fpu: the same with the FPU (-F fd): the kernel finds F and D in the device tree, and the
#      /init "fpu" command uses the D registers in user space, also across a sleep;
#   4. bitmanip: the same with Zba, Zbb, Zbs and Zicond (-X b,zicond): the kernel lists them in
#      /proc/cpuinfo and runs its Zbb string functions (patched in at boot).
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

# shell_session <log> <extra simulator options (one word each, may be empty)> <commands...>:
# boot with the /init shell and type the commands. A command is sent only when its prompt is
# there (input sent earlier would be lost). Sets rc to the simulator's exit code
shell_session() {
    local log=$1 extra=$2 fifo=$DIR/shell.in sim prompts=1
    shift 2
    local -a extra_args
    read -r -a extra_args <<< "$extra"
    rm -f "$fifo" "$log"
    mkfifo "$fifo"
    timeout "$TIMEOUT" "$SIM" "${BOOT[@]}" "${extra_args[@]}" -A "console=ttyS0 earlycon=sbi tlm.shell" \
        < "$fifo" > "$log" 2>&1 &
    sim=$!
    exec 3> "$fifo"
    for command in "$@"; do
        local deadline=$((SECONDS + TIMEOUT)) ok=1
        while [ "$(grep -ao 'tlm# ' "$log" | wc -l)" -lt "$prompts" ]; do
            if ! kill -0 $sim 2> /dev/null || [ $SECONDS -ge $deadline ]; then ok=0; break; fi
            sleep 1
        done
        [ $ok = 1 ] || break
        printf '%s\n' "$command" >&3
        prompts=$((prompts + 1))
    done
    exec 3>&-
    wait $sim
    rc=$?
    rm -f "$fifo"
}

# 2. Shell
log=$DIR/shell.log
shell_session "$log" "" "uname" "echo hello from the console" "interrupts" "cat /proc/version" "sleep 2" "poweroff"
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

# 3. FPU: sqrt(2) and pi as IEEE 754 doubles
log=$DIR/fpu.log
shell_session "$log" "-F fd" "cpuinfo" "fpu" "poweroff"
missing=$(expect_in "$log" "^isa[[:space:]]+: rv64imafdc" "^fpu: sqrt\(2\) = 0x3ff6a09e667f3bcd" \
          "^fpu: fs0 after sleep = 0x400921fb54442d18" "^Power off")
if [ $rc -ne 0 ] || [ -n "$missing" ]; then
    echo "FAIL  fpu (exit code $rc, missing:$missing, see $log)"; status=1
else
    echo "PASS  fpu ($(grep -a "Total elapsed time" "$log"))"
fi

# 4. Bit manipulation and Zicond
log=$DIR/bitmanip.log
shell_session "$log" "-X b,zicond" "cpuinfo" "echo bit manipulation on" "cat /proc/version" "poweroff"
missing=$(expect_in "$log" "^isa[[:space:]]+: rv64.*_zicond" "^isa[[:space:]]+: rv64.*_zba" \
          "^isa[[:space:]]+: rv64.*_zbb" "^isa[[:space:]]+: rv64.*_zbs" "^bit manipulation on" "^Linux version" \
          "^Power off")
if [ $rc -ne 0 ] || [ -n "$missing" ]; then
    echo "FAIL  bitmanip (exit code $rc, missing:$missing, see $log)"; status=1
else
    echo "PASS  bitmanip ($(grep -a "Total elapsed time" "$log"))"
fi
exit $status
