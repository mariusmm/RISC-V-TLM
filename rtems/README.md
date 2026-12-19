# RTEMS on RISC-V-TLM

[RTEMS](https://www.rtems.org/) runs on both profiles of the simulator (#117):

| Profile | RTEMS BSP | Run |
| --- | --- | --- |
| `linux` | the generic `riscv/rv64imafdc` and `riscv/rv32imac`, unmodified | `RISCV_TLM -P linux -R 64 -F fd -f <test>.exe` (`-R 32` for `rv32imac`) |
| `embedded` | `riscv/riscvtlm64` and `riscv/riscvtlm32`, added by `riscv-tlm-bsp.patch` | `RISCV_TLM -R 64 -F fd -f <test>.exe` (`-R 32` for `riscvtlm32`) |

## Files

| File | Contents |
| --- | --- |
| `config.ini` | the `waf` configuration of the four BSPs, with the testsuite and the POSIX API |
| `riscv-tlm-bsp.patch` | the `riscvtlm64`/`riscvtlm32` variants of the RTEMS `riscv` BSP family (RTEMS 7, `38f018690d58`) |
| `expected-failures.txt` | the tests that are known to fail, with the reason |

The scripts are in `ci/`:

| Script | What it does |
| --- | --- |
| `ci/build-rtems-toolchain.sh <prefix>` | builds the `riscv-rtems7` toolchain with the RTEMS Source Builder at a pinned commit (about 1.5 h on 12 cores), and strips it |
| `ci/build-rtems.sh <prefix> [BSP...]` | clones RTEMS at the pinned commit, applies the patch and builds the BSPs with their tests into `build/rtems/build/riscv/<BSP>` |
| `ci/run-rtems-tests.sh <RISCV_TLM> <prefix> build/rtems/build [32] [64]` | runs the testsuite with `rtems-test` (`PROFILE=linux` or `embedded`, `TESTS` for a subset) and checks the result against `expected-failures.txt` |

`.github/workflows/rtems.yml` runs the whole testsuite for both profiles, RV32 and RV64.

## The `linux` profile

The simulator passes its device tree in `a1`. The generic BSP finds everything it needs there:
- `/chosen/stdout-path`, an `ns16550a` UART;
- the CLINT (`riscv,clint0`) and the PLIC (`riscv,plic0`);
- the timebase (10 MHz);
- `sifive,test0`, which `bsp_reset()` uses to power off.

## The `embedded` profile: what the patch adds

The `embedded` profile has neither a CLINT nor a PLIC, and passes no device tree. The patch adds the
`RISCV_ENABLE_RISCV_TLM_SUPPORT` option, enabled by the two variants:

- **Built-in device tree** (`bsps/riscv/riscv/dts/riscv-tlm.dts`, `bsp/riscv-tlm-dtb.h`). It describes:
  - RAM: 16 MiB at 0;
  - a timebase of 1 GHz;
  - a `riscv,machine-timer` node, with `mtime` at 0x40004000 and `mtimecmp` at 0x40004008;
  - the NS16550A UART at 0x40008000, without interrupts.

  `BSP_START_COPY_FDT_FROM_U_BOOT` is off.
- **Machine timer without a CLINT** (`riscv-fdt-irq.c`, `irq.c`, `clockdrv.c`). The clock driver and the CPU counter read
  `mtime` through a pointer (`riscv_mtime_get()`), instead of the CLINT layout. The boot processor's `mtimecmp` comes
  from the `riscv,machine-timer` node.
- **No PLIC:** a device tree without a PLIC is accepted.
- **Polled console:** a UART without an `interrupts` property uses the polled `ns16550` handler, instead of `bsp_fatal()`.
- **Power off through `tohost`** (`bsp_fatal_halt.c`). The simulator ends the run on that write:
  - `1` after `exit(0)`: exit status 0;
  - `(code << 1) | 1` otherwise.
- **Test states** (`tstriscvtlm.yml`): `tm27` and `validation-intr` are excluded. They raise a machine software
  interrupt, and the platform has none (no `msip`).

## Known failures

`psxsem01` and `psxclockrealtime01` fail on both profiles because of an RTEMS bug, not a simulator one. When the
semaphore count is zero, `sem_timedwait()` calls `_Semaphore_Wait_timed_clock()` with interrupts already disabled. The
thread then blocks with `mstatus.MIE` = 0, and the robust thread dispatch check stops the system with
`INTERNAL_ERROR_BAD_THREAD_DISPATCH_ENVIRONMENT`.
