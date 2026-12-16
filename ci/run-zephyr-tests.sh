#!/usr/bin/env bash
# Build Zephyr samples and tests for the boards in zephyr/ (this repository as a Zephyr module)
# and run them on the simulator: riscv_tlm_rv32/rv64 with the linux profile, or
# riscv_tlm_embedded_rv32/rv64 with the embedded profile. A case passes when its expected line
# appears on the console (ztest suites: "PROJECT EXECUTION SUCCESSFUL"); the simulator is then
# stopped.
#
# Usage: ci/run-zephyr-tests.sh <RISCV_TLM binary> <Zephyr workspace> [32] [64]
#   The workspace is the directory with zephyr/ (west init/update); west and the Zephyr SDK must
#   be installed (ZEPHYR_SDK_INSTALL_DIR, or the SDK registered with CMake).
# Environment:
#   PROFILE   linux (default) or embedded
#   WORK_DIR  build/output directory (default build/zephyr)
#   CASES     space-separated case names to run (default: all)
#   TIMEOUT   host seconds per case (default 600)
set -uo pipefail

SIM=$(realpath "$1")
ZWS=$(realpath "$2")
shift 2
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${WORK_DIR:-$ROOT/build/zephyr}
TIMEOUT=${TIMEOUT:-600}
PROFILE=${PROFILE:-linux}
case $PROFILE in
    linux) BOARD=riscv_tlm; PROFILE_ARGS=(-P linux) ;;
    # -c: the Trace peripheral (unused) writes to stdout instead of opening an xterm
    embedded) BOARD=riscv_tlm_embedded; PROFILE_ARGS=(-c) ;;
    *) echo "PROFILE must be linux or embedded"; exit 2 ;;
esac
XLENS=("$@")
[ ${#XLENS[@]} -gt 0 ] || XLENS=(32 64)
mkdir -p "$WORK"

# name | application | expected line (ERE, no "|") | simulator options | text typed on the UART |
# extra CMake options | twister test whose multi_line regexes the output must also match | XLENs
CASES_ALL=(
  "hello|samples/hello_world|^Hello World! riscv_tlm_|||||32 64"
  "synchronization|samples/synchronization|thread_b: Hello World from cpu 0|||||32 64"
  "philosophers|samples/philosophers|Philosopher [0-9] .* EATING|||||32 64"
  "echo_bot|samples/drivers/uart/echo_bot|^Echo: hello tlm||hello tlm\\r|||32 64"
  "kernel-common|tests/kernel/common|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-context|tests/kernel/context|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-sleep|tests/kernel/sleep|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-timer_api|tests/kernel/timer/timer_api|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-thread_apis|tests/kernel/threads/thread_apis|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-semaphore|tests/kernel/semaphore/semaphore|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-mutex_api|tests/kernel/mutex/mutex_api|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "kernel-fpu_sharing|tests/kernel/fpu_sharing/generic|PROJECT EXECUTION SUCCESSFUL|-F fd||||32 64"
  "arch-interrupt|tests/arch/common/interrupt|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "arch-riscv-atomic|tests/arch/riscv/atomic|PROJECT EXECUTION SUCCESSFUL|||||32 64"
  "arch-riscv-fpu_sharing|tests/arch/riscv/fpu_sharing|PROJECT EXECUTION SUCCESSFUL|-F fd||||32 64"
  "arch-riscv-fatal|tests/arch/riscv/fatal|Halting system|||-DCONFIG_FRAME_POINTER=n -DCONFIG_TEST_RISCV_FATAL_PANIC=y|arch.riscv64.fatal.panic_sp|64"
)

# The lines of a twister multi_line console test that are missing from a log
missing_regexes() {   # tests.yaml, test id, log
    python3 - "$@" << 'EOF'
import re, sys, yaml
tests = yaml.safe_load(open(sys.argv[1]))["tests"]
log = open(sys.argv[3], errors="replace").read()
for regex in tests[sys.argv[2]]["harness_config"]["regex"]:
    if not re.search(regex, log):
        print(regex)
EOF
}

status=0
passed=0
failed=0
run_case() {   # xlen name app expect simopts input cmake twister
    local xlen=$1 name=$2 app=$3 expect=$4 simopts=$5 input=$6 cmake=$7 twister=$8
    local id=$name-$PROFILE-rv$xlen
    local dir=$WORK/$id log=$WORK/$id.log
    # shellcheck disable=SC2086
    if ! (cd "$ZWS" && west build -p always -b "${BOARD}_rv$xlen" -d "$dir" "zephyr/$app" \
            -- -DZEPHYR_EXTRA_MODULES="$ROOT" $cmake) > "$WORK/$id.build.log" 2>&1; then
        echo "FAIL  $id (build error, see $WORK/$id.build.log)"; status=1; failed=$((failed + 1)); return
    fi
    local fifo=$WORK/$id.in
    rm -f "$fifo"
    mkfifo "$fifo"
    # shellcheck disable=SC2086
    "$SIM" "${PROFILE_ARGS[@]}" -R "$xlen" $simopts -f "$dir/zephyr/zephyr.elf" < "$fifo" > "$log" 2>&1 &
    local sim=$!
    exec 3> "$fifo"
    if [ -n "$input" ]; then
        sleep 2
        printf '%b' "$input" >&3
    fi
    # ztest suites cause fatal errors on purpose: there, only the suite result counts
    local errors="PROJECT EXECUTION FAILED|Extension not implemented|Floating-point instruction"
    [ "$expect" = "PROJECT EXECUTION SUCCESSFUL" ] || [ -n "$twister" ] || errors="$errors|ZEPHYR FATAL ERROR"
    local start=$SECONDS result=""
    while [ -z "$result" ]; do
        if grep -aqE -- "$expect" "$log"; then
            result=PASS
        elif grep -aqE -- "$errors" "$log"; then
            result="FAIL  $id (error on the console"
        elif ! kill -0 $sim 2> /dev/null; then
            result="FAIL  $id (the simulator ended"
        elif [ $((SECONDS - start)) -ge "$TIMEOUT" ]; then
            result="FAIL  $id (no result after $TIMEOUT s"
        else
            sleep 1
        fi
    done
    kill $sim 2> /dev/null
    wait $sim 2> /dev/null
    exec 3>&-
    rm -f "$fifo"
    if [ "$result" = PASS ] && [ -n "$twister" ]; then
        local missing
        missing=$(missing_regexes "$ZWS/zephyr/$app/tests.yaml" "$twister" "$log")
        [ -z "$missing" ] || result="FAIL  $id (missing on the console: $missing"
    fi
    if [ "$result" = PASS ]; then
        echo "PASS  $id ($((SECONDS - start)) s)"
        passed=$((passed + 1))
    else
        echo "$result, see $log)"
        status=1
        failed=$((failed + 1))
    fi
}

for xlen in "${XLENS[@]}"; do
    for spec in "${CASES_ALL[@]}"; do
        IFS='|' read -r name app expect simopts input cmake twister xlens <<< "$spec"
        [[ " $xlens " == *" $xlen "* ]] || continue
        [ -z "${CASES:-}" ] || [[ " $CASES " == *" $name "* ]] || continue
        run_case "$xlen" "$name" "$app" "$expect" "$simopts" "$input" "$cmake" "$twister"
    done
done
echo "Zephyr ($PROFILE profile): $passed passed, $failed failed"
exit $status
