# Test results

CI runs these tests on every pull request (`.github/workflows/ci.yml`). The tables give the results of `master` with
the `WFI` change (#44), from a local run of every suite with GCC, Clang and ASan + UBSan builds. The three builds give
the same results.

The test suites are pinned in the workflow file:
- riscv-tests: `61d7d4863db26c864aeeb84c8381b614b762085e`;
- ACT4 (riscv-arch-test, branch `act4`): `a18ce57de7f0f7dc4686c0376ef2b993a9ddc5c8`, with Sail 0.17.1.

## Results

"Pass" counts the tests that pass. "Known failures" are listed, with the reason, in `ci/riscv-tests/xfail-*.txt` and
`ci/act4/*/xfail.txt`; `doc/SPEC_COMPLIANCE.md` (section 5) explains them.

### `embedded` profile (M-mode only)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi` + local tests) | 87 | 2 | 115 | 2 |
| ACT4 (no interrupt tests, see below) | 145 | 2 | 180 | 2 |

Example programs: 6 of 6 (`trace`, `trace2`, `trace3`, `malloc_test`, `dhrystone`, `freertos`). FreeRTOS runs at
about 7 million instructions per second.

### `linux` profile (M/S/U modes, MMU)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi si` + `v` variants of `ui um ua uc` + local tests) | 154 | 3 | 209 | 3 |
| ACT4 | 250 | 2 | 289 | 2 |

Other tests:
- loader and device tree: 10 of 10;
- UART: 4 of 4;
- Linux (RV64): OpenSBI 1.8.1 and Linux 6.12 boot to `/init` and power off, and the shell test passes;
- Linux user space (RV64, nightly): the Buildroot user space boots to `login:` in about 30 s, and the login test passes.

### ACT4 (architectural certification tests)

The current riscv-arch-test framework (ACT4, branch `act4`, commit pinned in `.github/workflows/ci.yml`) generates
self-checking tests for each configuration in `ci/act4`, with the results expected by the Sail reference model
(release 0.17.1). A configuration describes the simulator: privileged specification 1.11, RV32/RV64 IMAC, Zicsr,
Zifencei, Zicntr, Zihpm, and in the `linux` profile S, U and Sv32/Sv39. `ci/act4/make-configs.py` writes the UDB and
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
PROFILE=linux VM_SUITES="ui um ua uc" ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64 ui um ua uc mi si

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
ci/run-smoke-tests.sh build/RISCV_TLM

# Linux (see the README, section "Linux")
ci/linux/build.sh build/linux
ci/linux/boot-test.sh build/RISCV_TLM build/linux
ROOTFS=buildroot ci/linux/build.sh build/linux-buildroot
ci/linux/login-test.sh build/RISCV_TLM build/linux-buildroot
```

Each script prints one line per test, and a summary. It ends with an error on a new failure, and also when a test in a
known-failure list passes: remove that test from the list in the same change.

