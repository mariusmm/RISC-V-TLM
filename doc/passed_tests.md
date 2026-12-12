# Test results

CI runs these tests on every pull request (`.github/workflows/ci.yml`). The tables give the results of `master` with
the `WFI` change (#44), from a local run of every suite with GCC, Clang and ASan + UBSan builds. The three builds give
the same results.

The test suites are pinned in the workflow file:
- riscv-tests: `61d7d4863db26c864aeeb84c8381b614b762085e`;
- riscv-arch-test: `6f7f47bdc61c0c51c0cbf75789678a1235eeefc2`.

## Results

"Pass" counts the tests that pass. "Known failures" are listed, with the reason, in `ci/riscv-tests/xfail-*.txt` and
`ci/arch-test/xfail-*.txt`; `doc/SPEC_COMPLIANCE.md` (section 5) explains them.

### `embedded` profile (M-mode only)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi` + local tests) | 83 | 5 | 113 | 3 |
| riscv-arch-test (`I M C Zifencei privilege`) | 83 | 7 | 106 | 10 |

Example programs: 6 of 6 (`trace`, `trace2`, `trace3`, `malloc_test`, `dhrystone`, `freertos`). FreeRTOS runs at
about 7 million instructions per second.

### `linux` profile (M/S/U modes, MMU)

| Suite | RV32 pass | RV32 known failures | RV64 pass | RV64 known failures |
| --- | --- | --- | --- | --- |
| riscv-tests (`ui um ua uc mi si` + `v` variants of `ui um ua uc` + local tests) | 152 | 4 | 208 | 3 |
| riscv-arch-test (`I M C Zifencei privilege`) | 83 | 7 | 108 | 8 |

Other tests:
- loader and device tree: 10 of 10;
- UART: 4 of 4;
- Linux (RV64): OpenSBI 1.8.1 and Linux 6.12 boot to `/init` and power off, and the shell test passes;
- Linux user space (RV64, nightly): the Buildroot user space boots to `login:` in about 30 s, and the login test passes.

## Running the tests

The scripts use the `riscv-none-elf-` toolchain by default (xPack GCC, with newlib). Set `RISCV_PREFIX` to use
another toolchain, and `PROFILE=linux` for the `linux` profile.

```sh
# riscv-tests
git clone https://github.com/riscv-software-src/riscv-tests.git && git -C riscv-tests submodule update --init env
ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64
PROFILE=linux VM_SUITES="ui um ua uc" ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 64 ui um ua uc mi si

# riscv-arch-test
git clone https://github.com/riscv-non-isa/riscv-arch-test.git
ci/run-arch-test.sh build/RISCV_TLM riscv-arch-test 32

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

`ci/run-arch-test.sh` uses the riscv-arch-test target in `doc/riscv-arch-test/RISCV_TLM` (link script, `model_test.h`
and the `Makefile.include` of each device).
