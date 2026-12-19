#!/usr/bin/env bash
# Check out RTEMS at a pinned commit, apply rtems/riscv-tlm-bsp.patch (the riscvtlm64/riscvtlm32
# BSP variants for the embedded profile) and build the BSPs of rtems/config.ini with their tests.
#
# Usage: ci/build-rtems.sh <toolchain prefix> [BSP...]
#   BSP: rv64imafdc, rv32imac (linux profile), riscvtlm64, riscvtlm32 (embedded profile);
#   default: all four.
# Environment:
#   RTEMS_COMMIT  RTEMS commit (default: the one below)
#   WORK_DIR      where RTEMS is cloned (default: build/rtems); the BSPs build in
#                 $WORK_DIR/build/riscv/<BSP>
set -euo pipefail

TOOLS=$(realpath "$1")
shift
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RTEMS_COMMIT=${RTEMS_COMMIT:-38f018690d58df2ce6d9574cdd35294d4f12a3e1}
WORK=${WORK_DIR:-$ROOT/build/rtems}
BSPS=("$@")
[ ${#BSPS[@]} -gt 0 ] || BSPS=(rv64imafdc rv32imac riscvtlm64 riscvtlm32)

if [ ! -d "$WORK/.git" ]; then
    git clone -q https://gitlab.rtems.org/rtems/rtos/rtems.git "$WORK"
fi
cd "$WORK"
# A fresh tree at the pinned commit, with the patch
git checkout -q --force "$RTEMS_COMMIT"
git clean -qfd -e build
git apply "$ROOT/rtems/riscv-tlm-bsp.patch"

# Only the requested BSPs of rtems/config.ini
config=$WORK/config.ini
python3 - "$ROOT/rtems/config.ini" "$config" "${BSPS[@]}" << 'PY'
import configparser, sys
src = configparser.ConfigParser()
src.optionxform = str
src.read(sys.argv[1])
out = configparser.ConfigParser()
out.optionxform = str
out["DEFAULT"] = src["DEFAULT"]
for bsp in sys.argv[3:]:
    section = "riscv/" + bsp
    if section not in src:
        sys.exit(f"unknown BSP {bsp}")
    out[section] = src[section]
with open(sys.argv[2], "w") as f:
    out.write(f)
PY

export PATH=$TOOLS/bin:$PATH
./waf configure --rtems-config="$config" --rtems-tools="$TOOLS" --prefix="$WORK/install"
./waf build -j"$(nproc)"
