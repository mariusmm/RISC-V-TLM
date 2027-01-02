# RISC-V-TLM: compliance with the RISC-V specifications

This document says what the simulator implements, how it differs from the RISC-V specifications, and how this is tested.
It describes `master` as of December 2026. The reference is *The RISC-V Instruction Set Manual*: Volume I
(unprivileged) and Volume II (privileged), ratified versions.

---

## 1. Profiles

The simulator has two profiles, selected with `-P`:

| | `embedded` (default) | `linux` |
| --- | --- | --- |
| Use | bare-metal programs, RTOS (FreeRTOS, Zephyr), tests | OpenSBI and Linux, Zephyr |
| ISA | RV32IMAC / RV64IMAC + Zicsr + Zifencei; F and D optional (`-F f`, `-F fd`); Zba, Zbb, Zbs and Zicond optional (`-X`) | the same |
| Privilege modes | M only | M, S, U |
| Address translation | none | Sv32 (RV32), Sv39 (RV64) |
| Main memory | 16 MiB at 0x00000000 | 128 MiB at 0x80000000 |
| Devices | Trace, legacy Timer, NS16550A UART (on MEIP, no PLIC) | CLINT, PLIC, NS16550A UART, test device (power off) |
| End of simulation | `ECALL`, an access at or above 0x90000000, `tohost`, or (without a trap handler) `EBREAK` | power off (test device), `tohost` |
| `time` CSR | nanoseconds | 10 MHz (the CLINT `mtime`) |

`misa` reports `I`, `M`, `A` and `C`, plus `S` and `U` in the `linux` profile, `F` (and `D`) with `-F`, and `B` when
Zba, Zbb and Zbs are all enabled (`-X b`). `MXL` is 1
on RV32 and 2 on RV64. The `linux` profile generates a device tree that describes this platform. The ISA string is
`rv64imac_zicntr_zicsr_zifencei_zihintpause_zihpm_zkt_svade` (or `rv32imac_...`), with `f` or `fd` after `a` when
the FPU is enabled, and the multi-letter extensions of `-X` in canonical order
(`rv64imafdc_zicntr_zicond_zicsr_zifencei_zihintpause_zihpm_zba_zbb_zbs_zkt_svade` with `-F fd -X b,zicond`).
`riscv,isa-extensions` lists the same. See [RISC-V profiles](#7-risc-v-profiles) for the extensions that are properties of
the platform.

---

## 2. Unprivileged ISA

| Extension | Status |
| --- | --- |
| RV32I / RV64I | Implemented. `FENCE` is a no-op (one hart, in-order memory). Misaligned loads and stores work in main memory (Zicclsm), also across a page boundary: both pages are translated first, so a page fault on either (`xtval` = the misaligned address) leaves no effect. A misaligned access to a device raises an address-misaligned exception. |
| Zihintpause | `PAUSE` is a hint, executed as a `FENCE` (a no-op). |
| Zkt | Every instruction takes the same simulated time whatever its operands. |
| M | Implemented, including the division corner cases (by zero, `INT_MIN / -1`, `DIVW`/`REMW` overflow). |
| A | Implemented: `LR`/`SC` and the AMOs, 32-bit and 64-bit (`.D` on RV64). `aq`/`rl` are accepted (one hart). Misaligned AMOs raise an address-misaligned exception. |
| C | Implemented. The floating-point loads and stores need the FPU: `C.FLD`, `C.FSD`, `C.FLDSP`, `C.FSDSP` (Zcd) with D, and on RV32 `C.FLW`, `C.FSW`, `C.FLWSP`, `C.FSWSP` (Zcf) with F; otherwise they are illegal instructions. |
| Zicsr | Implemented. `CSRRS`/`CSRRC` with `rs1 = x0` (or a zero immediate) do not write the CSR. On `mip`/`sip`, the set and clear forms modify only the software-writable bits. |
| Zifencei | Implemented (`FENCE.I` is a no-op: there is no instruction cache). |
| Zicntr | `cycle`, `time`, `instret` (and the `h` halves on RV32). `mcycle` counts one cycle per instruction and `minstret` the instructions that retire; both are writable. `time` is nanoseconds (embedded) or the CLINT `mtime` (linux), which is writable. |
| F, D | Implemented, optional (`-F f`: F, FLEN = 32; `-F fd`: F and D, FLEN = 64). IEEE 754 arithmetic with [Berkeley SoftFloat 3](https://github.com/ucb-bar/berkeley-softfloat-3) (RISC-V specialisation): the five rounding modes (static and dynamic; a reserved mode is an illegal instruction), the five exception flags in `fflags`, the canonical NaN, the RISC-V results of out-of-range and NaN conversions, `FMIN`/`FMAX` as in version 2.2 (minimumNumber/maximumNumber), and NaN-boxing of single-precision values with D. FP loads and stores follow the integer ones, misaligned ones included. |
| Zba, Zbb, Zbs | Implemented, optional (`-X zba`, `-X zbb`, `-X zbs`, or `-X b` for the three): all the instructions of the three extensions, with the `.uw` and `w` forms on RV64. Each extension can be enabled alone; the encodings of a disabled one are illegal instructions. |
| Zicond | Implemented, optional (`-X zicond`): `czero.eqz`, `czero.nez`. |
| Q, Zfh, Zfa, V, Zbc, K, ... | Not implemented. |

---

## 3. Privileged architecture

### 3.1 Modes, traps and interrupts
- M-mode in both profiles. S-mode and U-mode in the `linux` profile.
- Trap entry and return follow the specification: `MRET`, `SRET`, `mstatus` (`MIE`/`MPIE`/`MPP`, `SIE`/`SPIE`/`SPP`),
  `mepc`/`sepc`, `mcause`/`scause`, `mtval`/`stval`, and `mtvec`/`stvec` in direct and vectored modes.
- Delegation with `medeleg` and `mideleg`. `sstatus`, `sie` and `sip` are views of the machine registers.
- Interrupt priority: MEI, MSI, MTI, SEI, SSI, STI. An interrupt is taken between instructions.
- `mip`: `MTIP` and `MSIP` come from the CLINT, `MEIP` and `SEIP` from the PLIC, as levels. `SSIP` and `STIP` are
  written by software, and `SEIP` too, ORed with the PLIC line.
- `WFI`: stops fetching until an interrupt is pending and enabled in `mie`, whatever the global enable bits are. With
  `mie = 0` it is a no-op. In the `linux` profile the idle time runs at the host's pace.
- `mstatus.TW`, `TVM` and `TSR` are implemented, and so are `MPRV`, `SUM` and `MXR`. `XS` is read-only zero.
- `mstatus.FS` (and `sstatus.FS`): read-only zero without the FPU. With `-F` it has the four states; an FP instruction
  or an access to `fflags`, `frm` or `fcsr` is illegal while it is Off. Writing an f register or `fcsr`, or an FP
  instruction that sets an exception flag (even one already set), makes it Dirty, and `SD` shows it. It starts as
  Initial in the `embedded` profile, so bare-metal programs can use the FPU at once, and Off in the `linux` profile,
  where the firmware and the kernel manage it.
- `URET` is an illegal instruction: the N extension was removed from the specification.
- `ECALL` raises the environment call from the current mode. In the `embedded` profile, when there is no trap
  handler (`mtvec` = 0), it also prints the register state.

### 3.2 CSR access
- Accessing a CSR that is not implemented raises an illegal-instruction exception. So does accessing a CSR above the
  current mode, or writing a read-only CSR.
- The counters are also checked against `mcounteren` and `scounteren`, and `satp` against `mstatus.TVM`.
- Fields are WARL: an illegal value keeps the field legal.
- `mhpmcounter3`–`31` and `mhpmevent3`–`31` read as zero, and so do `hpmcounter3`–`31` (Zihpm).
- PMP: `pmpcfg*` and `pmpaddr*` can be read and written, but **the checks are not modelled**. Every access is allowed,
  as with PMP disabled in M-mode.

### 3.3 Virtual memory
- Sv32 (RV32) and Sv39 (RV64), with megapages and gigapages.
- Svade: an access through a leaf PTE with `A` = 0, or a store with `D` = 0, raises the page fault of the access
  (instruction, load or store/AMO). The MMU never writes a PTE: software sets `A` and `D` (Linux does, in its
  page-fault handler). Svadu (hardware update) is not implemented.
- `SFENCE.VMA` flushes every translation, whatever the address and ASID operands.
- Page faults set `stval`/`mtval` to the faulting virtual address. A 32-bit instruction that crosses a page boundary is
  translated page by page.
- Accesses to addresses where nothing answers raise access faults.

---

## 4. Platform

### 4.1 `embedded` profile

| Address | Device | Notes |
| --- | --- | --- |
| 0x00000000 | Memory | 16 MiB by default (`-m`) |
| 0x40000000 | Trace | writes a byte to an xterm or stdout (`-c`) |
| 0x40004000 | Timer | `mtime` (+0x0, nanoseconds, read-only in effect: it is the simulated time) and `mtimecmp` (+0x8), 64 bits each; 4-byte accesses (one half) and 8-byte accesses; machine timer interrupt |
| 0x40008000 | UART | the same NS16550A as in the `linux` profile; its interrupt is the machine external interrupt (`mip.MEIP`), level-triggered, without a PLIC. The console starts at the program's first access to it |
| 0x90000000 and above | - | any access ends the simulation |

`mie` has `MTIE` and `MEIE` writable; the other bits are zero.

### 4.2 `linux` profile

| Address | Device | Notes |
| --- | --- | --- |
| 0x00100000 | Test device | `sifive,test0` and `syscon`, as on QEMU `virt`: 0x5555 powers off (exit code 0), 0x3333 fails (exit code 1), 0x7777 resets (ends the simulation) |
| 0x02000000 | CLINT | `msip`, `mtimecmp`, `mtime` at 10 MHz (ACLINT-compatible) |
| 0x0C000000 | PLIC | 31 sources, priorities 0–7; context 0 = M-mode, context 1 = S-mode; level gateways |
| 0x10000000 | UART | NS16550A, 8-bit registers, 16-byte receive FIFO, loopback; console on stdin/stdout; PLIC source 10 |
| 0x80000000 | Memory | 128 MiB by default (`-m`) |

Every memory access is decoded by address range. An address with nothing on it gets a TLM address error, which the
CPU turns into an access fault.

---

## 5. Known deviations

These are the tests that fail today. They are listed in `ci/riscv-tests/xfail-*.txt` and `ci/act4/*/xfail.txt`,
and CI fails if one of them starts to pass without being removed from the list.

| Deviation | Profiles | Tests |
| --- | --- | --- |
| No trigger module (`tselect`, `tdata1`–`3`) | both | `rv*mi-p-breakpoint` |
| Interrupt priority with `mideleg`: the M-level and the delegated interrupt are taken in a different order than in the reference run. The tests depend on interrupt timing (Sail itself fails the final ELF); not investigated further (#84) | `linux` | ACT4 `Interrupts_Sm_priority_mideleg_S`, `_U` |
| `mie.MTIE` and `mie.MEIE` are writable (the legacy timer and the UART interrupts exist), but the ACT4 configuration cannot declare them: Sail expects a CLINT `mtime`, and the tests a way to raise the external interrupt | `embedded` | ACT4 `Sm_mcsr_access`, `Sm_mcsr_walk-01` |
| PMP checks are not modelled | both | (no failing test) |

In the `embedded` profile, a program that has not installed a trap handler (`mtvec` = 0) stops at an `EBREAK` or an
unknown instruction, as bare-metal programs and debuggers expect. Once `mtvec` is set, and always in the `linux`
profile, `EBREAK` raises a breakpoint exception and an unknown instruction an illegal-instruction exception.

---

## 6. Verification

Every pull request runs `.github/workflows/ci.yml`. The test scripts are in `ci/`, and `doc/passed_tests.md` has the
current results.

| Suite | What it checks |
| --- | --- |
| riscv-tests (`ci/run-riscv-tests.sh`) | `ui`, `um`, `ua`, `uc`, `mi`, `uf`, `ud` on RV32 and RV64, in both profiles (the FP suites with `-F fd`, and `uf` also with `-F f`). In the `linux` profile also `si` and the virtual-memory (`v`) variants. |
| Local tests (`ci/riscv-tests/local/`) | privilege modes, delegation, CSR access, MMU, access faults, CLINT (and `WFI`), PLIC, UART, the `mip` read-modify-write |
| ACT4 (`ci/run-act4.sh`) | the architectural certification tests of riscv-arch-test (`act4` branch) for both profiles, RV32 and RV64, with F and D (`-F fd`) and Zba, Zbb, Zbs and Zicond (`-X b,zicond`), checked against the Sail reference model |
| Loader, UART and Timer tests | ELF and raw loading, boot registers, the generated device tree (checked with `dtc`), UART echo with and without interrupts in both profiles, the `embedded` Timer with 4- and 8-byte accesses (`ci/run-timer-tests.sh`) |
| Example programs (`ci/run-smoke-tests.sh`) | the programs in `tests/`, including FreeRTOS and Dhrystone |
| Bit manipulation (`ci/run-bitmanip-tests.sh`) | every Zba, Zbb, Zbs and Zicond instruction, RV32 and RV64, on edge values and pseudo-random operands, compared with a reference built without the extensions; without `-X` the first one is an illegal instruction |
| Linux (`ci/linux/`) | OpenSBI 1.8.1 and Linux 6.12 boot to `/init` and power off. Commands are typed at the `/init` shell, and `sleep 2` takes 2 s of simulated time. The same kernel boots with `-F fd`, and the `/init` `fpu` command uses the D registers in user space; and with `-X b,zicond`, where it lists the extensions in `/proc/cpuinfo` and uses its Zbb string functions. |
| Zephyr (`ci/run-zephyr-tests.sh`) | Zephyr v4.5.0 samples and kernel and arch tests (threads, timers, semaphores, mutexes, interrupts, UART receive interrupts, FPU sharing, the fatal-error register dump), built for the boards in `zephyr/`: `riscv_tlm_rv32`/`rv64` (`linux` profile) and `riscv_tlm_embedded_rv32`/`rv64` (`embedded` profile) |
| Linux user space (nightly) | A Buildroot `rv64gc` (hard float) user space (busybox, glibc) boots to `login:` with `-F fd`. `root` logs in, runs commands (including double-precision arithmetic in `awk`), and `poweroff` ends the simulation. |
| Sanitizers | the suites above on an ASan + UBSan build |

---

## 7. RISC-V profiles

The RISC-V profiles are ratified sets of extensions that software can rely on. The simulator meets RVI20 and RVA20;
RVA22 needs #112 to #115 (Sstc, #107, is optional in RVA22).

| Profile | Simulator options | State |
| --- | --- | --- |
| RVI20U32 | `-R 32`, either profile | met |
| RVI20U64 | `-R 64`, either profile | met |
| RVA20U64, RVA20S64 | `-P linux -R 64 -F fd` | met |
| RVA22U64, RVA22S64 | | not yet: priv 1.12, CMO, Zfhmin, Svpbmt, Svinval missing |

### 7.1 RVI20

RVI20U32 and RVI20U64 are the generic unprivileged profiles: RV32I or RV64I, and nothing else is mandatory. They
describe what a user-mode program may assume; the privileged side is the execution environment's. Every configuration
of the simulator meets them, in both profiles and with either XLEN.

| Extension | RVI20 | State | Test |
| --- | --- | --- | --- |
| RV32I / RV64I | mandatory | implemented | riscv-tests `ui`; ACT4 |
| M | optional | implemented | riscv-tests `um`; ACT4 |
| A | optional | implemented | riscv-tests `ua`; ACT4 |
| F, D | optional | implemented, with `-F f` / `-F fd` | riscv-tests `uf`, `ud`; ACT4 |
| C | optional | implemented | riscv-tests `uc`; ACT4 |
| Zifencei | optional | implemented | riscv-tests `fence_i`; ACT4 |
| Zicntr | optional | implemented | ACT4 |
| Zihpm | optional | `hpmcounter3`–`31` read zero | local `hints` |

RVI20 does not require misaligned loads and stores; the simulator supports them in main memory anyway (Zicclsm).

### 7.2 RVA20

The `linux` profile on RV64 with `-F fd` (`RISCV_TLM -P linux -R 64 -F fd`) implements every mandatory extension of
RVA20U64 and RVA20S64. RVA22 needs more: #107 and #112 to #115.

| Extension | RVA20 | State | Test |
| --- | --- | --- | --- |
| RV64I, M, A, C | U64 | implemented | riscv-tests `ui`, `um`, `ua`, `uc`; ACT4 |
| F, D | U64 | implemented, with `-F fd` | riscv-tests `uf`, `ud`; ACT4 |
| Zicsr, Zicntr | U64 | implemented | ACT4; local `csr_access`, `csrrs_csrrc` |
| Zihpm (optional) | U64 | `hpmcounter3`–`31` read zero | local `hints` |
| Ziccif | U64 | met: instructions are fetched from main memory, each in one access | all of them |
| Ziccrse | U64 | met: one hart, so an `LR`/`SC` sequence always succeeds | riscv-tests `ua`; ACT4 |
| Ziccamoa | U64 | met: every AMO works on main memory | riscv-tests `ua`; local `amo_extra`; ACT4 |
| Za128rs | U64 | met: the reservation is the single `LR` address | riscv-tests `ua`; ACT4 |
| Zicclsm | U64 | implemented (#111) | riscv-tests `ma_data` (`p` and `v`); local `misaligned`; ACT4 |
| Zifencei | S64 | implemented | riscv-tests `fence_i`; ACT4 |
| Ss1p11 | S64 | privileged architecture 1.11 | riscv-tests `mi`, `si`; ACT4 |
| Svbare, Sv39 | S64 | implemented | riscv-tests `v` variants; local `mmu`; ACT4 |
| Svade | S64 | implemented (#110) | local `mmu`; ACT4 (`linux` configurations) |
| Ssccptr | S64 | met: the page table walker reads main memory | local `mmu` |
| Sstvecd | S64 | met: `stvec` Direct with any 4-byte-aligned base | ACT4 |
| Sstvala | S64 | met: `stval`/`mtval` get the address on page, access and misaligned faults, and the instruction (16 bits, zero-extended, for a compressed one) on an illegal-instruction exception | local `hints`, `mmu`, `misaligned`; ACT4 checks `xtval` on every trap (Sstvala itself is not declared to ACT4: its UDB definition also needs `xtval` on hardware breakpoints, and there is no trigger module) |
| Sv48 (optional) | S64 | not implemented | |

Sscounterenw (RVA22) is met while every HPM counter is read-only zero.

