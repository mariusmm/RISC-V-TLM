# Test results

CI runs these tests on every pull request (`.github/workflows/ci.yml`). The tables give the results of `master` with
the F and D extensions (#45), from a local run of every suite with GCC, Clang and ASan + UBSan builds. The three builds
give the same results. The FP suites run with `-F fd` (F and D); `uf` also passes with `-F f` (F only). The
riscv-tests, ACT4 and Linux figures are from the RVA20 change (Zicclsm, Svade and the property extensions: #110,
#111, #116, GCC build); the bit-manipulation tests from the Zba, Zbb, Zbs and Zicond change (#106).

The test suites are pinned in the workflow file:
- riscv-tests: `61d7d4863db26c864aeeb84c8381b614b762085e`;
- ACT4 (riscv-arch-test, branch `act4`): `a18ce57de7f0f7dc4686c0376ef2b993a9ddc5c8`, with Sail 0.17.1.

## Results

"Pass" counts the tests that pass. "Known failures" are listed, with the reason, in `ci/riscv-tests/xfail-*.txt` and
`ci/act4/*/xfail.txt`; `doc/SPEC_COMPLIANCE.md` (section 5) explains them.

### `embedded` profile (M-mode only)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi uf ud` + local tests) | 111 | 1 | 141 | 1 |
| riscv-tests `uf` with `-F f` | 11 | 0 | 11 | 0 |
| ACT4 (with F, D, Zba, Zbb, Zbs, Zicond, Zicclsm; no interrupt tests, see below) | 387 | 2 | 450 | 2 |

Example programs: 6 of 6 (`trace`, `trace2`, `trace3`, `malloc_test`, `dhrystone`, `freertos`). FreeRTOS runs at
about 7 million instructions per second.

### `linux` profile (M/S/U modes, MMU)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi si uf ud` + `v` variants of `ui um ua uc uf ud` + local tests) | 200 | 1 | 259 | 1 |
| riscv-tests `uf` with `-F f` | 11 | 0 | 11 | 0 |
| ACT4 (with F, D, Zba, Zbb, Zbs, Zicond, Zicclsm, Svade) | 494 | 2 | 561 | 2 |

Other tests:
- loader and device tree: 14 of 14;
- UART: 8 of 8 (both profiles, polled and with interrupts);
- Timer (`embedded`): 2 of 2 (RV32, RV64);
- bit manipulation and Zicond (`ci/run-bitmanip-tests.sh`, `embedded`): RV32 82 416 checks, RV64 121 200 checks, all
  pass with `-X b,zicond`; without `-X` the first instruction is an illegal instruction (RV32 and RV64);
- GDB server: 6 of 6 sessions, including the FP registers;
- Zephyr v4.5.0 (`ci/run-zephyr-tests.sh`, boards `riscv_tlm_rv32` and `riscv_tlm_rv64`): RV32 15 of 15, RV64 16 of 16;
- Linux (RV64): OpenSBI 1.8.1 and Linux 6.12 boot to `/init` and power off, and the shell test passes; with `-F fd`
  the kernel uses the FPU and the `fpu` test (D registers in user space, kept across a context switch) passes; with
  `-X b,zicond` the kernel lists `zicond`, `zba`, `zbb` and `zbs` in `/proc/cpuinfo` and the `bitmanip` test passes;
  with Svade the kernel sets the A and D bits in its page-fault handler (the boot to `/init` still takes about 0.8 s);
- Linux user space (RV64, nightly): the Buildroot `rv64gc` (hard float) user space boots to `login:` with `-F fd`, and
  the login test passes.

### ACT4 (architectural certification tests)

The current riscv-arch-test framework (ACT4, branch `act4`, commit pinned in `.github/workflows/ci.yml`) generates
self-checking tests for each configuration in `ci/act4`, with the results expected by the Sail reference model
(release 0.17.1). A configuration describes the simulator: privileged specification 1.11, RV32/RV64 IMAFDC (Zcd, and
Zcf on RV32), Zicsr, Zifencei, Zicntr, Zihpm, Zihintpause, Zicond, Zba, Zbb, Zbs, Zicclsm (misaligned loads and
stores in main memory), and in the `linux` profile S, U, Sv32/Sv39 and Svade (Svade in the Sail configuration only:
UDB defines it from Sm 1.12).
The simulator runs them with `-F fd -X b,zicond`. `ci/act4/make-configs.py` writes the UDB and
Sail files of the four configurations.

The `embedded` configurations declare no interrupts: the legacy timer (mtime in ns at `0x40004000`) is not a CLINT, so
Sail cannot model it. The known failures, grouped by cause in `ci/act4/*/xfail.txt`, are simulator bugs found by these
tests: `mstatus` and `xtvec` keep values they should not, counters, an SC that traps still writes `rd`, `xtval` of
illegal compressed instructions, and EBREAK in the `embedded` profile.

## Running the tests

The scripts use the `riscv-none-elf-` toolchain by default (xPack GCC, with newlib). Set `RISCV_PREFIX` to use
another toolchain, and `PROFILE=linux` for the `linux` profile.

```sh
# riscv-tests
git clone https://github.com/riscv-software-src/riscv-tests.git && git -C riscv-tests submodule update --init env
ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64
PROFILE=linux VM_SUITES="ui um ua uc uf ud" ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64 ui um ua uc mi si uf ud
FP=f ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64 uf   # the F suite on a hart without D

# ACT4: needs sail_riscv_sim on PATH and the framework in an activated venv (see ci/run-act4.sh)
git clone https://github.com/riscv-non-isa/riscv-arch-test.git act4
python3 -m venv act4-venv && . act4-venv/bin/activate
pip install -e act4/framework -e act4/generators/testgen -e act4/generators/coverage
ci/run-act4.sh build/RISCV_TLM act4 riscv-tlm-linux-rv64
# After a simulator change, run the tests already generated again (about a second)
STEP=run ci/run-act4.sh build/RISCV_TLM act4 riscv-tlm-linux-rv64

# Loader, UART and example programs
ci/run-loader-tests.sh build/RISCV_TLM
ci/run-uart-tests.sh build/RISCV_TLM
ci/run-timer-tests.sh build/RISCV_TLM
ci/run-smoke-tests.sh build/RISCV_TLM

# Zephyr: a Zephyr workspace (west), and the Zephyr SDK with the riscv64-zephyr-elf toolchain
ci/run-zephyr-tests.sh build/RISCV_TLM ~/zephyrproject                     # linux profile boards
PROFILE=embedded ci/run-zephyr-tests.sh build/RISCV_TLM ~/zephyrproject    # embedded profile boards

# Linux (see the README, section "Linux")
ci/linux/build.sh build/linux
ci/linux/boot-test.sh build/RISCV_TLM build/linux
ROOTFS=buildroot ci/linux/build.sh build/linux-buildroot
ci/linux/login-test.sh build/RISCV_TLM build/linux-buildroot
```

Each script prints one line per test, and a summary. It ends with an error on a new failure, and also when a test in a
known-failure list passes: remove that test from the list in the same change.

