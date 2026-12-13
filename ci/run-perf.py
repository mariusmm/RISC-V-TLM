#!/usr/bin/env python3
"""Measure the simulator's speed and compare it with an earlier run.

Usage: ci/run-perf.py <RISCV_TLM binary> [--previous perf.json] [--output perf.json]
                      [--linux-dir build/linux] [--no-cachegrind]

Metrics:
  dhrystone_mips, freertos_mips   simulated instructions per host second (best of 3 runs);
                                  depends on the host and its load
  dhrystone_host_ipi              host instructions per simulated instruction for Dhrystone,
                                  counted by valgrind (cachegrind): the same on any host, so
                                  the metric to watch for regressions
  linux_boot_s                    host seconds for OpenSBI and Linux to boot to /init and power
                                  off (best of 2), when --linux-dir holds fw_jump.bin and Image

With --previous, a metric that is worse by more than 10 % prints a GitHub warning annotation.
The exit code is 0 unless a measurement could not be made.
Environment: RISCV_PREFIX (default riscv-none-elf-), WORK_DIR (default build/perf),
GITHUB_STEP_SUMMARY (a Markdown table is appended to it when set).
"""
import argparse
import json
import os
import re
import subprocess  # nosec B404: runs the simulator, the cross-compiler and valgrind, no shell
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NEWLIB = ["-O0", "-static", "-march=rv32imac_zicsr", "-mabi=ilp32", "--specs=nosys.specs", "-w"]
THRESHOLD = 0.10

# name: (unit, True if higher is better, description)
METRICS = {
    "dhrystone_mips": ("M instr/s", True, "Dhrystone, simulated instructions per second"),
    "freertos_mips": ("M instr/s", True, "FreeRTOS, simulated instructions per second"),
    "dhrystone_host_ipi": ("host instr", False, "Dhrystone, host instructions per simulated instruction"),
    "linux_boot_s": ("s", False, "Linux boot to /init and power off"),
}


def run(cmd, **kwargs):
    # Argument lists built by this script (no shell): the simulator, the cross-compiler, valgrind
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,  # nosec B603
                          errors="replace", check=False, **kwargs)


def build(prefix, work, name, sources):
    elf = work / f"{name}.elf"
    result = run([f"{prefix}gcc", *NEWLIB, *sources, "-o", str(elf)])
    if result.returncode != 0:
        sys.exit(f"build of {name} failed:\n{result.stdout}")
    run([f"{prefix}objcopy", "-O", "ihex", str(elf), f"{elf}.hex"])
    return Path(f"{elf}.hex")


def mips(output):
    match = re.search(r"Simulated (\d+) instr/sec", output)
    return int(match.group(1)) / 1e6 if match else None


def best_mips(sim, program, max_ns, runs=3):
    values = []
    for _ in range(runs):
        value = mips(run([sim, "-c", "-M", str(max_ns), "-f", str(program)], timeout=600).stdout)
        if value is None:
            sys.exit(f"no speed reported for {program}")
        values.append(value)
    return max(values)


def host_ipi(sim, program, work):
    out = work / "cachegrind.out"
    result = run(["valgrind", "--tool=cachegrind", "--cache-sim=no", f"--cachegrind-out-file={out}",
                  sim, "-c", "-M", "2000000000", "-f", str(program)], timeout=1800)
    guest = re.search(r"# instructions executed: (\d+)", result.stdout)
    host = re.search(r"^summary: (\d+)", out.read_text() if out.exists() else "", re.M)
    if not guest or not host:
        sys.exit(f"cachegrind run failed:\n{result.stdout[-2000:]}")
    return int(host.group(1)) / int(guest.group(1))


def linux_boot(sim, linux_dir):
    times = []
    for _ in range(2):
        result = run([sim, "-c", "-P", "linux", "-R", "64", "-s", "80000000",
                      "-l", f"{linux_dir}/fw_jump.bin@80000000", "-l", f"{linux_dir}/Image@80200000",
                      "-M", "60000000000", "-A", "console=ttyS0 earlycon=sbi loglevel=4"],
                     stdin=subprocess.DEVNULL, timeout=900)
        match = re.search(r"Total elapsed time: ([0-9.]+)s", result.stdout)
        if result.returncode != 0 or "Power off" not in result.stdout or not match:
            sys.exit(f"Linux boot failed:\n{result.stdout[-2000:]}")
        times.append(float(match.group(1)))
    return min(times)


def compare(results, previous):
    """Rows for the table, and the warnings for metrics worse by more than THRESHOLD."""
    rows, warnings = [], []
    for name, value in results.items():
        unit, higher_better, description = METRICS[name]
        old = previous.get(name)
        change = ""
        if old:
            delta = (value - old) / old
            change = f"{delta:+.1%}"
            worse = -delta if higher_better else delta
            if worse > THRESHOLD:
                warnings.append(f"{description}: {value:.2f} {unit}, was {old:.2f} ({change})")
        rows.append(f"| {description} | {value:.2f} {unit} | {f'{old:.2f}' if old else '-'} | {change or '-'} |")
    return rows, warnings


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("sim")
    parser.add_argument("--previous")
    parser.add_argument("--output")
    parser.add_argument("--linux-dir")
    parser.add_argument("--no-cachegrind", action="store_true")
    args = parser.parse_args()

    sim = str(Path(args.sim).resolve())
    prefix = os.environ.get("RISCV_PREFIX", "riscv-none-elf-")
    work = Path(os.environ.get("WORK_DIR", ROOT / "build" / "perf")).resolve()
    work.mkdir(parents=True, exist_ok=True)
    tests = ROOT / "tests"

    dhrystone = build(prefix, work, "dhrystone",
                      [str(tests / "C/dhrystone/dhrystone.c"), str(tests / "C/dhrystone/helper_functions.c")])
    freertos = build(prefix, work, "freertos",
                     [f"-I{tests / 'FreeRTOS'}", *map(str, sorted((tests / "FreeRTOS").glob("*.c"))),
                      str(tests / "FreeRTOS/portasm.S")])

    results = {
        "dhrystone_mips": best_mips(sim, dhrystone, 2000000000),
        "freertos_mips": best_mips(sim, freertos, 200000000),
    }
    if not args.no_cachegrind:
        results["dhrystone_host_ipi"] = host_ipi(sim, dhrystone, work)
    if args.linux_dir and (Path(args.linux_dir) / "Image").exists():
        results["linux_boot_s"] = linux_boot(sim, args.linux_dir)

    previous = {}
    if args.previous and Path(args.previous).exists():
        previous = json.loads(Path(args.previous).read_text())
    rows, warnings = compare(results, previous)

    table = "\n".join(["| Metric | Now | Previous | Change |", "|---|---|---|---|", *rows])
    print(table)
    for warning in warnings:
        print(f"::warning title=Performance regression::{warning}")
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
            summary.write("## Simulator performance\n\n" + table + "\n\n")
            if warnings:
                summary.write("**Worse by more than 10 %:**\n\n" + "\n".join(f"- {w}" for w in warnings) + "\n\n")
            summary.write("M instr/s depends on the runner; host instructions per simulated instruction "
                          "(valgrind) does not.\n")
    if args.output:
        Path(args.output).write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
