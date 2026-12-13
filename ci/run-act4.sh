#!/usr/bin/env bash
# Build the RISC-V architectural certification tests (ACT4 framework) for one RISCV_TLM
# configuration and run them on the simulator.
#
# Usage: ci/run-act4.sh <RISCV_TLM binary> <riscv-arch-test (ACT4) checkout> <config>
#   config: a directory of ci/act4, e.g. riscv-tlm-linux-rv64
# Environment:
#   WORK_DIR  build/output directory (default build/act4)
#   JOBS      parallel jobs (default: the number of CPUs)
#   MAX_NS    simulated-time limit per test in ns (default 2000000000)
#   STEP      build: only generate the ELFs; run: only run the ELFs already in WORK_DIR (the
#             ACT4 checkout, Sail and the framework are then not needed); default: both
#
# Needs on PATH: riscv-none-elf-gcc, sail_riscv_sim (the release ACT4 pins) and make; and either
# uv, or an activated venv with the framework installed:
#   python3 -m venv venv && . venv/bin/activate
#   pip install -e <act4>/framework -e <act4>/generators/testgen -e <act4>/generators/coverage
# The tests are self-checking: each prints RVCP-SUMMARY and writes tohost (1 = pass).
# ci/act4/<config>/xfail.txt lists the tests that are known to fail; the script fails on a new
# failure and on a listed test that now passes.
set -uo pipefail

# Internal: run one test (called through xargs) and print "<exit code> <test>"
if [ "${1:-}" = --run-one ]; then
    sim=$2 max_ns=$3 args=$4 elf=$5 log=${5%.elf}.log
    read -ra sim_args <<< "$args"
    timeout 300 "$sim" "${sim_args[@]}" -c -M "$max_ns" -f "$elf" > "$log" 2>&1
    rc=$?
    # A pass needs the test's own verdict too (exit 4 otherwise)
    if [ $rc = 0 ] && ! grep -q 'RVCP-SUMMARY: TEST PASSED' "$log"; then rc=4; fi
    echo "$rc $(basename "$elf" .elf)"
    exit 0
fi

SIM=$(realpath -m "$1")
ACT4=$(realpath -m "$2")
CONFIG=$3
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CFG_DIR=$ROOT/ci/act4/$CONFIG
WORK=$(realpath -m "${WORK_DIR:-$ROOT/build/act4}")
JOBS=${JOBS:-$(nproc)}
MAX_NS=${MAX_NS:-2000000000}
STEP=${STEP:-all}

[ -f "$CFG_DIR/test_config.yaml" ] || { echo "no configuration $CFG_DIR" >&2; exit 2; }
SIM_ARGS=$(cat "$CFG_DIR/sim-args")   # the simulator options of this configuration

if [ "$STEP" != run ]; then
    echo "Building the tests for $CONFIG"
    mkdir -p "$(dirname "$WORK")"
    if ! COLUMNS=200 make -C "$ACT4" -j"$JOBS" CONFIG_FILES="$CFG_DIR/test_config.yaml" WORKDIR="$WORK" \
            > "$WORK-$CONFIG-build.log" 2>&1; then
        grep -v '[│╭╰]' "$WORK-$CONFIG-build.log" | grep -v '^\s*$' | tail -40
        echo "the test build failed (log: $WORK-$CONFIG-build.log)" >&2
        exit 2
    fi
fi

ELFS=$WORK/$CONFIG/elfs
mapfile -t elfs < <(find "$ELFS" -name '*.elf' | sort)
[ ${#elfs[@]} -gt 0 ] || { echo "no tests built in $ELFS" >&2; exit 2; }
if [ "$STEP" = build ]; then
    echo "$CONFIG: ${#elfs[@]} tests built in $ELFS"
    exit 0
fi

results=$(printf '%s\n' "${elfs[@]}" | xargs -P "$JOBS" -n 1 "$(realpath "$0")" --run-one "$SIM" "$MAX_NS" "$SIM_ARGS" | sort -k2)

xfails=$(grep -v '^\s*#' "$CFG_DIR/xfail.txt" 2>/dev/null | awk 'NF {print $1}')
is_xfail() { grep -qx "$1" <<< "$xfails"; }

passed=0; failed=(); xpass=(); xfail=()
while read -r rc name; do
    if [ "$rc" = 0 ]; then
        passed=$((passed + 1))
        is_xfail "$name" && xpass+=("$name")
    elif is_xfail "$name"; then
        xfail+=("$name")
    else
        failed+=("$name (exit $rc)")
    fi
done <<< "$results"

echo "$CONFIG: ${#elfs[@]} tests, $passed passed, ${#xfail[@]} known failures, ${#failed[@]} new failures, ${#xpass[@]} now passing"
for t in "${failed[@]}"; do
    echo "FAIL  $t"
    log=$(find "$ELFS" -name "${t%% *}.log")
    grep -m6 'RVCP: \(Test Info\|Failure\|Bad Value\|Expected\|Actual\)' "$log" | sed 's/^/      /'
done
for t in "${xpass[@]}"; do echo "XPASS $t (remove it from ci/act4/$CONFIG/xfail.txt)"; done
[ ${#failed[@]} -eq 0 ] && [ ${#xpass[@]} -eq 0 ]
