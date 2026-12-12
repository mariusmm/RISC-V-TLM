#!/usr/bin/env bash
# Build and run riscv-tests (p environment) on RISCV_TLM.
#
# Usage: ci/run-riscv-tests.sh <RISCV_TLM binary> <riscv-tests dir> <32|64> [suite...]
#   suites default to: ui um ua uc mi
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/riscv-tests)
#   PROFILE       simulator profile: embedded (default) or linux. With linux the tests
#                 are linked at 0x80000000 (its RAM base), with the upstream link script
#   VM_SUITES     suites to run also in the "v" environment (virtual memory on, tests in
#                 U-mode), e.g. "ui um ua uc"; needs the linux profile. Named rv<XLEN><suite>-v-<test>
#   MAX_NS        simulated-time limit per test in ns (default 50000000)
#
# Tests in ci/riscv-tests/local/rv<XLEN><suite>/ (same format, this repo's own)
# run with the suite and are named rv<XLEN><suite>-local-<name>.
# Each test passes when the simulator exits with code 0 (tohost == 1).
# ci/riscv-tests/xfail-rv<XLEN>.txt lists tests that are known to fail.
# The script fails when a test outside that list fails, and when a test
# on that list passes (remove it from the list in the same change).
set -uo pipefail

SIM=$(realpath "$1")
TESTS_DIR=$(realpath "$2")
XLEN=$3
shift 3
if [ $# -gt 0 ]; then SUITES=("$@"); else SUITES=(ui um ua uc mi); fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/riscv-tests}/${PROFILE:-embedded}/rv$XLEN
MAX_NS=${MAX_NS:-50000000}
PROFILE=${PROFILE:-embedded}
if [ "$PROFILE" = embedded ]; then
    XFAIL_FILE=$ROOT/ci/riscv-tests/xfail-rv$XLEN.txt
else
    XFAIL_FILE=$ROOT/ci/riscv-tests/xfail-$PROFILE-rv$XLEN.txt
fi

if [ "$XLEN" = 64 ]; then ABI=lp64; else ABI=ilp32; fi
if [ "$PROFILE" = embedded ]; then
    LINK_SCRIPT=$ROOT/ci/riscv-tests/link.ld          # RAM at 0x0
else
    LINK_SCRIPT=$TESTS_DIR/env/p/link.ld              # RAM at 0x80000000
fi
read -r -a VM_LIST <<< "${VM_SUITES:-}"

mkdir -p "$WORK"
passed=(); failed=(); xpass=(); xfail=()
xfails=$(grep -v '^\s*#' "$XFAIL_FILE" 2>/dev/null | awk 'NF {print $1}')

is_xfail() { grep -qx "$1" <<< "$xfails"; }

# run_one <name> <log> <elf>: run a built test and record the result
run_one() {
    local name=$1 log=$2 elf=$3 result rc tohost
    "${PREFIX}objcopy" -O ihex "$elf" "$elf.hex"
    tohost=$("${PREFIX}nm" "$elf" | awk '$3 == "tohost" {print $1}')
    timeout 120 "$SIM" -c -P "$PROFILE" -R "$XLEN" -H "$tohost" -M "$MAX_NS" -f "$elf.hex" >> "$log" 2>&1 < /dev/null
    rc=$?
    if [ $rc -eq 0 ]; then result=PASS; else result=FAIL; echo "exit code $rc" >> "$log"; fi
    record "$name" "$log" $result
}

# record <name> <log> <PASS|FAIL>
record() {
    local name=$1 log=$2 result=$3
    if [ "$result" = PASS ]; then
        if is_xfail "$name"; then xpass+=("$name"); echo "XPASS $name"; else passed+=("$name"); echo "PASS  $name"; fi
    else
        if is_xfail "$name"; then xfail+=("$name"); echo "XFAIL $name"; else failed+=("$name"); echo "FAIL  $name ($(tail -1 "$log"))"; fi
    fi
}

march_for() {
    # The C extension tests need compressed instructions; the others are built without them
    case $1 in
        uc) echo rv${XLEN}imac_zicsr_zifencei ;;
        *)  echo rv${XLEN}ima_zicsr_zifencei ;;
    esac
}

for suite in "${SUITES[@]}"; do
    MARCH=$(march_for "$suite")
    for src in "$TESTS_DIR"/isa/rv${XLEN}${suite}/*.S "$ROOT"/ci/riscv-tests/local/rv${XLEN}${suite}/*.S; do
        [ -f "$src" ] || continue
        case $src in
            "$ROOT"/ci/*) name=rv${XLEN}${suite}-local-$(basename "$src" .S) ;;
            *)            name=rv${XLEN}${suite}-p-$(basename "$src" .S) ;;
        esac
        elf=$WORK/$name.elf
        log=$WORK/$name.log
        if ! "${PREFIX}gcc" -march=$MARCH -mabi=$ABI -static -mcmodel=medany \
                -fvisibility=hidden -nostdlib -nostartfiles \
                -I"$TESTS_DIR/env/p" -I"$TESTS_DIR/isa/macros/scalar" \
                -T"$LINK_SCRIPT" "$src" -o "$elf" > "$log" 2>&1; then
            echo "build error" >> "$log"; record "$name" "$log" FAIL
        else
            run_one "$name" "$log" "$elf"
        fi
    done
done

# "v" environment: the same user-mode tests with virtual memory on (built as in riscv-tests' Makefile)
for suite in "${VM_LIST[@]}"; do
    # vm.c reads the encoding of an FP instruction (never executed) to tell FP tests apart:
    # it assembles only with F in -march. The ABI stays soft-float, so no FP code is generated
    MARCH=$(march_for "$suite" | sed 's/^\(rv[0-9]*ima\)/\1f/')
    for src in "$TESTS_DIR"/isa/rv${XLEN}${suite}/*.S; do
        [ -f "$src" ] || continue
        name=rv${XLEN}${suite}-v-$(basename "$src" .S)
        elf=$WORK/$name.elf
        log=$WORK/$name.log
        entropy=0x$(echo "$name" | md5sum | cut -c 1-7)
        if ! "${PREFIX}gcc" -march=$MARCH -mabi=$ABI -static -mcmodel=medany \
                -fvisibility=hidden -nostdlib -nostartfiles -DENTROPY=$entropy -std=gnu99 -O2 \
                -I"$TESTS_DIR/env/v" -I"$TESTS_DIR/isa/macros/scalar" \
                -T"$TESTS_DIR/env/v/link.ld" "$TESTS_DIR/env/v/entry.S" "$TESTS_DIR"/env/v/*.c \
                "$src" -o "$elf" > "$log" 2>&1; then
            echo "build error" >> "$log"; record "$name" "$log" FAIL
        else
            run_one "$name" "$log" "$elf"
        fi
    done
done

echo "-----------------------------------------"
echo "rv$XLEN ($PROFILE): ${#passed[@]} passed, ${#xfail[@]} expected failures, ${#failed[@]} failed, ${#xpass[@]} unexpectedly passed"
status=0
if [ ${#failed[@]} -gt 0 ]; then
    echo "New failures (logs in $WORK):"; printf '  %s\n' "${failed[@]}"; status=1
fi
if [ ${#xpass[@]} -gt 0 ]; then
    echo "These tests now pass; remove them from $XFAIL_FILE:"; printf '  %s\n' "${xpass[@]}"; status=1
fi
exit $status
