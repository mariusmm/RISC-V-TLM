#!/usr/bin/env bash
# Build and run riscv-arch-test on RISCV_TLM and compare the signatures with
# the reference signatures of the suite.
#
# Usage: ci/run-arch-test.sh <RISCV_TLM binary> <riscv-arch-test dir> <32|64> [device...]
#   devices default to: I M C Zifencei privilege
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/arch-test)
#   PROFILE       simulator profile: embedded (default) or linux
#   MAX_NS        simulated-time limit per test in ns (default 200000000)
#
# The suite must be the pinned commit (see .github/workflows/ci.yml) with
# ci/arch-test/arch_test_jalr_x0.patch applied (needed by recent binutils).
# A missing signature counts as a failure.
# ci/arch-test/xfail-rv<XLEN>.txt lists tests that are known to fail; the
# script fails on a new failure and on a listed test that now passes.
set -uo pipefail

SIM=$(realpath "$1")
SUITE_ROOT=$(realpath "$2")
XLEN=$3
shift 3
if [ $# -gt 0 ]; then DEVICES=("$@"); else DEVICES=(I M C Zifencei privilege); fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/arch-test}/${PROFILE:-embedded}/rv$XLEN
MAX_NS=${MAX_NS:-200000000}
TARGET=$ROOT/doc/riscv-arch-test/RISCV_TLM
PROFILE=${PROFILE:-embedded}
if [ "$PROFILE" = embedded ]; then
    XFAIL_FILE=$ROOT/ci/arch-test/xfail-rv$XLEN.txt
else
    XFAIL_FILE=$ROOT/ci/arch-test/xfail-$PROFILE-rv$XLEN.txt
fi

if [ "$XLEN" = 64 ]; then ABI=lp64; else ABI=ilp32; fi

# The target link script puts the test at 0x0 (embedded RAM); the linux profile has its RAM at 0x80000000
mkdir -p "$WORK"
LINK_SCRIPT=$TARGET/link.ld
if [ "$PROFILE" != embedded ]; then
    LINK_SCRIPT=$WORK/link.ld
    sed 's/^\( *\. = \)0x00000000;/\10x80000000;/' "$TARGET/link.ld" > "$LINK_SCRIPT"
    grep -q '0x80000000' "$LINK_SCRIPT" || { echo "could not rebase $TARGET/link.ld" >&2; exit 2; }
fi

passed=(); failed=(); xpass=(); xfail=()
xfails=$(grep -v '^\s*#' "$XFAIL_FILE" 2>/dev/null | awk 'NF {print $1}')
is_xfail() { grep -qx "$1" <<< "$xfails"; }

for dev in "${DEVICES[@]}"; do
    DEFS=""
    case $dev in
        M)         MARCH=rv${XLEN}im_zicsr ;;
        C)         MARCH=rv${XLEN}ic_zicsr ;;
        Zifencei)  MARCH=rv${XLEN}i_zicsr_zifencei ;;
        privilege) MARCH=rv${XLEN}i_zicsr; DEFS="-Drvtest_mtrap_routine=True" ;;
        *)         MARCH=rv${XLEN}i_zicsr ;;
    esac
    SUITE=$SUITE_ROOT/riscv-test-suite/rv${XLEN}i_m/$dev
    OUT=$WORK/$dev
    mkdir -p "$OUT"
    for src in "$SUITE"/src/*.S; do
        stub=$(basename "$src" .S)
        name=rv${XLEN}i_m/$dev/$stub
        elf=$OUT/$stub.elf
        log=$OUT/$stub.log
        sig=$OUT/$stub.signature.output
        ref=$SUITE/references/$stub.reference_output
        rm -f "$sig"
        result=FAIL
        if ! "${PREFIX}gcc" -march=$MARCH -mabi=$ABI -DXLEN=$XLEN $DEFS -static \
                -mcmodel=medany -fvisibility=hidden -nostdlib -nostartfiles \
                -I"$SUITE_ROOT/riscv-test-suite/env" -I"$TARGET" -T"$LINK_SCRIPT" \
                "$src" -o "$elf" > "$log" 2>&1; then
            echo "build error" >> "$log"
        else
            "${PREFIX}objcopy" -O ihex "$elf" "$elf.hex"
            # The simulator writes <name>.signature.output in the current directory
            (cd "$OUT" && timeout 300 "$SIM" -c -T -P "$PROFILE" -R "$XLEN" -M "$MAX_NS" -f "$elf.hex" >> "$log" 2>&1 < /dev/null)
            if [ ! -f "$sig" ]; then
                echo "no signature written" >> "$log"
            elif [ ! -f "$ref" ]; then
                echo "no reference signature" >> "$log"
            elif diff --ignore-case --ignore-trailing-space --strip-trailing-cr \
                    <(grep -o '^[^#]*' "$ref") "$sig" > "$OUT/$stub.diff" 2>&1; then
                result=PASS
            else
                echo "signature differs (see $stub.diff)" >> "$log"
            fi
        fi

        if [ $result = PASS ]; then
            if is_xfail "$name"; then xpass+=("$name"); echo "XPASS $name"; else passed+=("$name"); echo "PASS  $name"; fi
        else
            if is_xfail "$name"; then xfail+=("$name"); echo "XFAIL $name"; else failed+=("$name"); echo "FAIL  $name ($(tail -1 "$log"))"; fi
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
