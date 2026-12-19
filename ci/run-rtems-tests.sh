#!/usr/bin/env bash
# Run the RTEMS testsuite on the simulator with rtems-test, and compare the result with
# rtems/expected-failures.txt: the script fails on any other failure, timeout or invalid result,
# and reports a listed test that passes.
#
#   linux profile:    the generic BSPs rv64imafdc (-P linux -R 64 -F fd) and rv32imac (-R 32)
#   embedded profile: the riscvtlm64 (-R 64 -F fd) and riscvtlm32 (-R 32) BSP variants
#
# Usage: ci/run-rtems-tests.sh <RISCV_TLM binary> <toolchain prefix> <RTEMS build dir> [32] [64]
#   The RTEMS build dir is the one with riscv/<BSP>/testsuites (ci/build-rtems.sh: build/rtems/build).
# Environment:
#   PROFILE   linux (default) or embedded
#   WORK_DIR  output directory for the logs (default build/rtems-test)
#   TESTS     space-separated test paths relative to riscv/<BSP>/testsuites, such as
#             "samples/hello.exe sptests/sp01.exe" or "psxtests" (default: the whole testsuite)
#   JOBS      parallel tests (default: nproc)
#   TIMEOUT   seconds per test (default 300)
set -uo pipefail

SIM=$(realpath "$1")
TOOLS=$(realpath "$2")
BUILD=$(realpath "$3")
shift 3
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${WORK_DIR:-$ROOT/build/rtems-test}
PROFILE=${PROFILE:-linux}
JOBS=${JOBS:-$(nproc)}
TIMEOUT=${TIMEOUT:-300}
XLENS=("$@")
[ ${#XLENS[@]} -gt 0 ] || XLENS=(32 64)
mkdir -p "$WORK"

# rtems-test finds a BSP configuration only in its own directory (--user-config alone is not
# enough): one riscv_tlm_<BSP>.ini there per BSP
BSP_DIR=$TOOLS/share/rtems/tester/rtems/testing/bsps
[ -d "$BSP_DIR" ] || { echo "No rtems-test in $TOOLS"; exit 2; }

status=0
for xlen in "${XLENS[@]}"; do
    case $PROFILE-$xlen in
        linux-64) bsp=rv64imafdc; opts="-P linux -R 64 -F fd" ;;
        linux-32) bsp=rv32imac; opts="-P linux -R 32" ;;
        embedded-64) bsp=riscvtlm64; opts="-R 64 -F fd" ;;
        embedded-32) bsp=riscvtlm32; opts="-R 32" ;;
        *) echo "PROFILE must be linux or embedded, XLEN 32 or 64"; exit 2 ;;
    esac
    name=riscv_tlm_$bsp
    # -M: a test that waits for input stops after 600 s of simulated time
    cat > "$BSP_DIR/$name.ini" << EOF
[$name]
bsp          = $bsp
arch         = riscv
tester       = %{_rtscripts}/run.cfg
bsp_run_cmd  = $SIM
bsp_run_opts = $opts -M 600000000000 -f
EOF

    paths=()
    if [ -n "${TESTS:-}" ]; then
        for t in $TESTS; do paths+=("$BUILD/riscv/$bsp/testsuites/$t"); done
    else
        paths=("$BUILD/riscv/$bsp")
    fi

    log=$WORK/$bsp.log
    echo "=== RTEMS $bsp ($PROFILE profile, RV$xlen)"
    "$TOOLS/bin/rtems-test" --rtems-bsp="$name" --rtems-tools="$TOOLS" --log="$log" \
        --timeout="$TIMEOUT" --jobs="$JOBS" "${paths[@]}" > "$WORK/$bsp.out" 2>&1
    sed -n '/^Passed:/,/^Total:/p' "$WORK/$bsp.out"

    python3 - "$log" "$ROOT/rtems/expected-failures.txt" "$PROFILE" "${TESTS:-}" << 'PY' || status=1
import re, sys
log, expected_file, profile, subset = sys.argv[1:]

# The lists of the summary at the end of the log: "Failures:", "Timeouts:", ...
bad_sections = {"Failures", "Timeouts", "Test too long", "Invalid", "Indeterminate",
                "Wrong Version", "Wrong Build", "Wrong Tools", "Wrong Header"}
bad = {}
section = None
for line in open(log, errors="replace"):
    line = line.rstrip("\n")
    m = re.match(r"^([A-Z][A-Za-z ]+):\s*$", line)
    if m:
        section = m.group(1)
        continue
    m = re.match(r"^ (\S+)\.exe$", line)
    if m and section in bad_sections:
        bad[m.group(1)] = section
    elif not line.startswith(" "):
        section = None

expected = set()
for line in open(expected_file):
    line = line.split("#", 1)[0].split()
    if len(line) == 2 and line[1] in ("all", profile):
        expected.add(line[0])

unexpected = {t: s for t, s in bad.items() if t not in expected}
for t in sorted(unexpected):
    print(f"UNEXPECTED: {t} ({unexpected[t]})")
for t in sorted(expected - set(bad) if not subset else ()):
    print(f"NOTE: {t} is in rtems/expected-failures.txt but did not fail")
print(f"{len(bad)} failed, {len(bad) - len(unexpected)} of them expected")
sys.exit(1 if unexpected else 0)
PY
done
exit $status
