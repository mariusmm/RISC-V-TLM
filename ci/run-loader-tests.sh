#!/usr/bin/env bash
# Test the program loaders and the boot registers (linux profile):
#   - an ELF program (-f), a HEX program (-f) and a raw binary (-l with -s);
#   - raw binaries loaded with -l file@address;
#   - a0 = 0 and a1 = the -d address at reset;
#   - without -d, the generated device tree: a1 points to it, and dtc (needed) decodes it
#     without warnings.
#
# Usage: ci/run-loader-tests.sh <RISCV_TLM binary>
# Environment:
#   RISCV_PREFIX  toolchain prefix (default riscv-none-elf-)
#   WORK_DIR      build/output directory (default build/loader)
set -uo pipefail

SIM=$(realpath "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${RISCV_PREFIX:-riscv-none-elf-}
WORK=${WORK_DIR:-$ROOT/build/loader}
mkdir -p "$WORK"

# Raw binaries: the program checks the first word of each
printf '\x78\x56\x34\x12' > "$WORK/blob1.bin"
printf '\xfe\xca\xad\x0b' > "$WORK/blob2.bin"
LOADS=(-d 82000000 -l "$WORK/blob1.bin@82000000" -l "$WORK/blob2.bin@82200004")

status=0
check() {
    local name=$1 log=$2
    shift 2
    timeout 60 "$SIM" -c -P linux -M 1000000 "$@" > "$log" 2>&1 < /dev/null
    local rc=$?
    if [ $rc -eq 0 ]; then echo "PASS  $name"; else echo "FAIL  $name (exit code $rc, see $log)"; status=1; fi
}

for xlen in 32 64; do
    if [ $xlen = 64 ]; then abi=lp64; else abi=ilp32; fi
    elf=$WORK/boot_args_rv$xlen.elf
    log=$WORK/boot_args_rv$xlen.build.log
    if ! "${PREFIX}gcc" -march=rv${xlen}i_zicsr -mabi=$abi -static -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link.ld" "$ROOT/ci/loader/boot_args.S" -o "$elf" > "$log" 2>&1; then
        echo "FAIL  rv$xlen (build error, see $log)"; status=1; continue
    fi
    "${PREFIX}objcopy" -O ihex "$elf" "$elf.hex"
    "${PREFIX}objcopy" -O binary "$elf" "$elf.bin"
    tohost=$("${PREFIX}nm" "$elf" | awk '$3 == "tohost" {print $1}')

    # ELF: entry point and tohost come from the file
    check "rv$xlen-elf" "$WORK/rv$xlen-elf.log" -R $xlen -f "$elf" "${LOADS[@]}"
    check "rv$xlen-hex" "$WORK/rv$xlen-hex.log" -R $xlen -H "$tohost" -f "$elf.hex" "${LOADS[@]}"
    # Raw image: no entry point, so -s; objcopy -O binary leaves out .bss (the RAM starts at zero)
    check "rv$xlen-raw" "$WORK/rv$xlen-raw.log" -R $xlen -H "$tohost" -s 80000000 \
        -l "$elf.bin@80000000" "${LOADS[@]}"

    # Generated device tree (-O writes a copy, -i adds an initrd)
    elf=$WORK/fdt_check_rv$xlen.elf
    log=$WORK/rv$xlen-dtb.log
    if ! "${PREFIX}gcc" -march=rv${xlen}i_zicsr -mabi=$abi -static -mcmodel=medany -nostdlib -nostartfiles \
            -T"$ROOT/ci/loader/link.ld" "$ROOT/ci/loader/fdt_check.S" -o "$elf" > "$log" 2>&1; then
        echo "FAIL  rv$xlen-dtb (build error, see $log)"; status=1; continue
    fi
    dtb=$WORK/rv$xlen.dtb
    rm -f "$dtb"
    check "rv$xlen-dtb" "$log" -R $xlen -f "$elf" -O "$dtb" -i "$WORK/blob1.bin" -A "console=ttyS0 test=$xlen"
    if [ $xlen = 64 ]; then mmu=sv39; else mmu=sv32; fi
    if ! dtc -I dtb -O dts -o "$WORK/rv$xlen.dts" "$dtb" > "$WORK/rv$xlen-dtc.log" 2>&1 \
            || [ -s "$WORK/rv$xlen-dtc.log" ]; then
        echo "FAIL  rv$xlen-dtc (dtc errors or warnings, see $WORK/rv$xlen-dtc.log)"; status=1
    else
        missing=""
        for pattern in "riscv,$mmu" "rv${xlen}imac" 'compatible = "ns16550a"' "riscv,plic0" "riscv,clint0" \
                "test=$xlen" "linux,initrd-start" "riscv,cpu-intc" "memory@80000000"; do
            grep -qF -- "$pattern" "$WORK/rv$xlen.dts" || missing="$missing '$pattern'"
        done
        if [ -n "$missing" ]; then
            echo "FAIL  rv$xlen-dtc (missing:$missing, see $WORK/rv$xlen.dts)"; status=1
        else
            echo "PASS  rv$xlen-dtc"
        fi
    fi

    # With the FPU (-F fd) the ISA string and the extension list name F and D. fdtget reads the
    # properties from the blob, whatever the dtc version prints.
    dtb=$WORK/rv$xlen-fd.dtb
    rm -f "$dtb"
    check "rv$xlen-dtb-fd" "$WORK/rv$xlen-dtb-fd.log" -R $xlen -F fd -f "$elf" -O "$dtb"
    isa=$(fdtget -t s "$dtb" /cpus/cpu@0 riscv,isa 2>&1)
    extensions=$(fdtget -t s "$dtb" /cpus/cpu@0 riscv,isa-extensions 2>&1)
    if [ "$isa" = "rv${xlen}imafdc_zicntr_zicsr_zifencei_zihintpause_zihpm_zkt_svade" ] \
            && [ "$extensions" = "i m a f d c zicntr zicsr zifencei zihintpause zihpm zkt svade" ]; then
        echo "PASS  rv$xlen-dtc-fd"
    else
        echo "FAIL  rv$xlen-dtc-fd (riscv,isa: '$isa', riscv,isa-extensions: '$extensions')"; status=1
    fi
done
exit $status
