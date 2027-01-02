# Another RISC-V ISA simulator.

**This code is suitable to hard refactor at any time**


This is another RISC-V ISA simulator, this is coded in SystemC + TLM-2.
It supports RV32IMAC and RV64IMAC Instruction set (with Zicsr, Zifencei and Zicntr), and optionally the F and D
floating-point extensions (`-F f` or `-F fd`: RV32GC/RV64GC) and the Zba, Zbb, Zbs (B) and Zicond extensions
(`-X b,zicond`), in two profiles:
* `embedded` (default): M-mode only, for bare-metal programs and RTOSes such as FreeRTOS;
* `linux`: M/S/U modes, Sv32/Sv39 virtual memory, CLINT, PLIC and an NS16550A UART. OpenSBI and Linux boot on it, up to
  a Buildroot (busybox) login prompt. See [Linux](#linux).

Zephyr and RTEMS run on both profiles: see [Zephyr](#zephyr) and [RTEMS](#rtems).

Every pull request runs the RISC-V architectural certification tests (ACT4), checked against the Sail reference model,
for both profiles, RV32 and RV64. All pass except two per configuration, which are explained in
[doc/SPEC_COMPLIANCE.md](doc/SPEC_COMPLIANCE.md). See [doc/passed_tests.md](doc/passed_tests.md) for the results of
every suite.

[![CI](https://github.com/mariusmm/RISC-V-TLM/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/mariusmm/RISC-V-TLM/actions/workflows/ci.yml)
[![Codacy Badge](https://app.codacy.com/project/badge/Grade/0f7ccc8435f14ce2b241b3bfead772a2)](https://www.codacy.com/gh/mariusmm/RISC-V-TLM/dashboard?utm_source=github.com&amp;utm_medium=referral&amp;utm_content=mariusmm/RISC-V-TLM&amp;utm_campaign=Badge_Grade)
[![Coverity Scan Build Status](https://img.shields.io/coverity/scan/18772.svg)](https://scan.coverity.com/projects/mariusmm-risc-v-tlm)
[![license](https://img.shields.io/badge/license-GNU--3.0-green.svg)](https://github.com/mariusmm/RISC-V-TLM/blob/master/LICENSE)
![last commit](https://img.shields.io/github/last-commit/Mariusmm/RISC-V-TLM)
![commit activity](https://img.shields.io/github/commit-activity/w/Mariusmm/RISC-V-TLM)
[![Twitter URL](https://img.shields.io/twitter/url/http/shields.io.svg?style=social)](https://twitter.com/mariusmonton)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.7181526.svg)](https://doi.org/10.5281/zenodo.7181526)

---
Table of Contents
=================
<!--ts-->
   * [Another RISC-V ISA simulator.](./README.md#another-risc-v-isa-simulator)
   * [Table of Contents](./README.md#table-of-contents)
      * [Description](./README.md#description)
         * [Structure](./README.md#structure)
         * [Memory Map](./README.md#memory-map)
      * [TODO](./README.md#todo)
      * [Compile](./README.md#compile)
      * [Cross-compiler](./README.md#cross-compiler)
      * [Debug](./README.md#debug)
      * [Docker container](./README.md#docker-container)
         * [How to use Docker](./README.md#how-to-use-docker)
      * [Test](./README.md#test)
         * [Continuous integration](./README.md#continuous-integration)
         * [C code](./README.md#c-code)
         * [FreeRTOS](./README.md#freertos)
         * [Linux](./README.md#linux)
      * [Documentation](./README.md#documentation)
      * [Publications](./README.md#publications)
      * [Contribute](./README.md#contribute)
      * [Authors and credits](./README.md#Authors-and-credits)
      * [License](./README.md#license)

<!-- Added by: marius, at: 2019-02-11T20:15+01:00 -->

<!--te-->

## Description

Brief description of the modules:
* CPU: Top entity that includes all other modules (CPURV32 and CPURV64). It fetches, executes, takes interrupts and,
  after a `WFI`, waits for the next interrupt.
* Memory: Main memory, highly based on the TLM-2 example. It loads ELF, Intel HEX and raw binary files.
* Registers: Implements the register file, PC register & CSR registers (including the `mcycle`/`minstret` counters),
  the privilege mode, traps and interrupts
* Instruction: Decodes instruction type and keeps instruction field
* BASE_ISA: Executes Base ISA, Zifencei (FENCE.I) and Zicsr. Misaligned loads and stores, compressed and FP ones
  included, work in main memory (Zicclsm), also across a page boundary; to a device they raise an address-misaligned
  exception. `PAUSE` (Zihintpause) is a hint
  * C_extension: Decodes & Executes Compressed instructions (C extension)
  * M_extension: Decodes & Executes Multiplication and Division instructions (M extension)
  * A_extension: Decodes & Executes Atomic instructions (A extension)
  * FP_extension (`F_extension.h`): Decodes & Executes single and double precision floating point (F and D
    extensions), with [Berkeley SoftFloat 3](https://github.com/ucb-bar/berkeley-softfloat-3) for IEEE 754 rounding
    and exception flags. Optional: `-F`
  * B_extension: Decodes & Executes the bit-manipulation (Zba, Zbb, Zbs) and integer conditional (Zicond)
    instructions. Optional: `-X`
* MMU: Sv32 (RV32) and Sv39 (RV64) address translation, `linux` profile. Svade: a clear A bit, or D bit on a store,
  raises a page fault; the MMU never writes a PTE
* Simulator: Top-level entity that builds & starts the simulation
* BusCtrl: Address decoder; also the test device (power off and reboot) of the `linux` profile
* Trace: Simple trace peripheral (`embedded` profile)
* Timer: Simple IRQ programable real-time counter peripheral, mtime and mtimecmp in nanoseconds (`embedded` profile)
* CLINT: Machine timer and software interrupts (`linux` profile)
* PLIC: Platform-level interrupt controller, M-mode and S-mode contexts (`linux` profile)
* UART: NS16550A, the console on stdin/stdout (both profiles, at different addresses)
* DeviceTree: Generates the device tree of the `linux` platform
* Debug: GDB server for remote debugging (Beta)

Helper classes:
* Performance: Performance indicators stores here (singleton class)
* Logging uses [spdlog](https://github.com/gabime/spdlog).

Current performance on an AMD Ryzen 5 7530U:
* about 60.000.000 instructions / sec running FreeRTOS, and 52.000.000 running Dhrystone;
* about 38.000.000 instructions / sec booting Linux: OpenSBI and Linux reach `/init` and power off in about 0.8 s.

The CPU runs ahead of the SystemC kernel by up to one quantum (temporal decoupling, see `-Q`). With `-Q 0` it
synchronises after every instruction, at about 9.500.000 instructions / sec. The nightly CI measures these figures
(`ci/run-perf.py`, which also runs locally). Older figures: about 3.000.000 instructions / sec on an Intel Core
i5-5200<span>@</span>2.2Ghz and about 4.500.000 instructions / sec on an Intel Core i7-8550U<span>@</span>1.8Ghz.

The Trace peripheral creates an xterm window where it prints out all received data (or prints to the console when
there is no display, or with `-c`). 

### Structure
![Modules' hierarchy](doc/Hierarchy.png)


### Memory map

The main memory depends on the profile (`-P`); `-m` and `-b` change its size and base.

| Base | Module | Description |
| ---- | :----: | ---- |
| 0x00000000 | Memory | Main memory, `embedded` profile (16 MiB by default) |
| 0x00100000 | Test | `linux` profile only: power off (0x5555), failure (0x3333 + code << 16) and reboot (0x7777) end the simulation |
| 0x02000000 | CLINT | `linux` profile only: msip (+0x0), mtimecmp (+0x4000), mtime (+0xBFF8, writable); 10 MHz |
| 0x0C000000 | PLIC | `linux` profile only: 31 sources, context 0 = M-mode (MEIP), context 1 = S-mode (SEIP); UART on source 10 |
| 0x10000000 | UART | `linux` profile only: NS16550A, 8-bit registers; console on stdin/stdout |
| 0x40000000 | Trace | Output data to xterm |
| 0x40004000 | Timer | `embedded` profile only: mtime (64 bits, nanoseconds): low half at +0x0, high half at +0x4 |
| 0x40004008 | Timer | `embedded` profile only: mtimecmp (64 bits): low half at +0x8, high half at +0xC; machine timer interrupt (MTIP) |
| 0x40008000 | UART | `embedded` profile only: NS16550A, 8-bit registers; console on stdin/stdout; machine external interrupt (MEIP), no PLIC |
| 0x80000000 | Memory | Main memory, `linux` profile (128 MiB by default) |
| 0x90000000 and above | - | `embedded` profile only: any access stops the simulation (legacy end of test) |

With the `linux` profile the UART is the console: what the program writes goes to stdout, and what you type goes to the program (if stdin is a terminal it is switched to character mode, without local echo, until the simulator ends).
With the `embedded` profile the UART does the same from the program's first access to it: a program that does not use it (it prints through the Trace peripheral, for example) sees no change in the terminal or stdin.

The `embedded` Timer accepts 4-byte accesses (one half) and 8-byte accesses (the whole register, RV64). Every write to mtimecmp, of either half, sets when the interrupt comes.

With the `linux` profile the `time` CSR reads the CLINT `mtime` counter (10 MHz); with the `embedded` profile it counts nanoseconds.

An access to any other address raises an access fault (instruction 1, load 5, store/AMO 7).


## TODO
Done:
- [x] RV32IMAC and RV64IMAC, with Zicsr and Zifencei
- [x] F and D extensions (single and double precision floating point), optional (`-F`), in both profiles: RV32GC and
  RV64GC, a hard-float (`rv64gc`/`lp64d`) Linux user space ([#45](https://github.com/mariusmm/RISC-V-TLM/issues/45))
- [x] Zba, Zbb, Zbs (B) and Zicond extensions, optional (`-X`), in both profiles
  ([#106](https://github.com/mariusmm/RISC-V-TLM/issues/106))
- [x] CSRs as XLEN-wide registers, with access checks (privilege, read-only, counter enables)
- [x] Privilege modes M, S and U, trap delegation, S-mode CSRs (`linux` profile)
- [x] Virtual memory: Sv32 and Sv39, with Svade ([#110](https://github.com/mariusmm/RISC-V-TLM/issues/110))
- [x] Misaligned loads and stores in main memory, Zicclsm ([#111](https://github.com/mariusmm/RISC-V-TLM/issues/111))
- [x] Profiles RVI20 (RVI20U32 and RVI20U64, any configuration) and RVA20 (RVA20U64 and RVA20S64, with
  `-P linux -R 64 -F fd`): see the profile tables in [doc/SPEC_COMPLIANCE.md](doc/SPEC_COMPLIANCE.md#7-risc-v-profiles)
  ([#116](https://github.com/mariusmm/RISC-V-TLM/issues/116))
- [x] Interrupts: CLINT (timer, software) and PLIC (external, M and S contexts); `WFI` waits for an interrupt
- [x] Peripherals: debug/trace module similar to ARM's ITM, legacy timer, NS16550A UART, test device (power off)
- [x] ELF, Intel HEX and raw binary loading; reset PC and boot registers (hart ID, device tree)
- [x] Generated device tree
- [x] Boot Linux: OpenSBI, Linux 6.12, a small `/init`, and a Buildroot (busybox) user space with a login prompt
- [x] Two profiles: `embedded` (M-mode only) and `linux`
- [x] 64-bit architecture (RV64I)
- [x] Debug capabilities (GDB server)
- [x] Counters: `mcycle` (one cycle per instruction) and `minstret` (retired instructions), both writable; `time`
- [x] Continuous integration on every pull request: riscv-tests, ACT4 architectural tests, example programs, sanitizers, Linux boot
- [x] RISC-V architectural certification tests (ACT4) against the Sail reference model, in CI
  ([#75](https://github.com/mariusmm/RISC-V-TLM/issues/75))
- [x] Nightly CI: performance (with a warning on a drop) and static analysis
  ([#48](https://github.com/mariusmm/RISC-V-TLM/issues/48))
- [x] SystemC 3 (3.0.3)

To do:
- [ ] Zfh, Zfa and the other floating-point extensions
- [ ] Linux on RV32 (the model supports Sv32; no RV32 kernel and user space in the scripts yet)
- [ ] PMP checks (the registers exist; the checks are not modelled)
- [ ] Trigger module (`tselect`, `tdata1`–`3`) for hardware breakpoints
- [ ] More than one hart (SMP)
- [ ] Improve structure and modules hierarchy
- [ ] Add [Trace v2.0](https://github.com/riscv-non-isa/riscv-trace-spec) support

The known deviations from the specifications and the tests that show them are listed in
[doc/SPEC_COMPLIANCE.md](doc/SPEC_COMPLIANCE.md).

## Compile
In order to compile the project you need SystemC installed in your system (the CI and the Docker image use SystemC 3.0.3, the latest release), and Boost Library Headers.

The quickest way, on Debian or Ubuntu (what the CI does):
```sh
sudo apt install cmake ninja-build g++ libboost-dev libspdlog-dev device-tree-compiler
# SystemC, built with CMake and C++17
curl -sSL https://github.com/accellera-official/systemc/archive/refs/tags/3.0.3.tar.gz | tar xz
cmake -S systemc-3.0.3 -B systemc-3.0.3/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=17 \
      -DCMAKE_INSTALL_PREFIX=$HOME/systemc-3.0.3
cmake --build systemc-3.0.3/build && cmake --install systemc-3.0.3/build
export SYSTEMC_HOME=$HOME/systemc-3.0.3
# The simulator
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/RISCV_TLM -c -f program.elf
# Build and run the example programs in tests/ (needs the cross-compiler, see below)
ci/run-smoke-tests.sh build/RISCV_TLM
```
Without `SYSTEMC_HOME`, CMake also finds a SystemC build in `systemc-<version>/build` inside the source tree.
`device-tree-compiler` is only needed by the loader tests.

CMake downloads [Berkeley SoftFloat 3](https://github.com/ucb-bar/berkeley-softfloat-3) (BSD licence, a pinned
commit, checked with its SHA-256) and builds it with the simulator: the F and D extensions use it. Without network
access, give CMake a copy of that commit: `-DFETCHCONTENT_SOURCE_DIR_SOFTFLOAT=<path>`.

The older, manual way (spdlog from the git submodule):
```sh
# Following Environment are needed to configure the project
export SYSTEMC_HOME=<Path to SystemC Library Installation>
# Check the SystemC Installation path for this setting
export LD_LIBRARY_PATH=$SYSTEMC_HOME/lib-linux64
# Optional BOOST_ROOT if not specified one should have Boost Header Package Installed
export BOOST_ROOT=<Path to extracted boost library sources>
# Clone the repo with submodules initialized
git clone --recurse-submodules https://github.com/mariusmm/RISC-V-TLM.git

# If already cloned one need to run the following command to initialize the git submodule from within the RISC-V-TLM cloned directory
git submodule update --init --recursive
# Configure, Build and deploy spdlog dependency
cd spdlog
# Configure spdlog submodule
cmake -H. -B_builds -DCMAKE_INSTALL_PREFIX=install -DCMAKE_BUILD_TYPE=Release -DSPDLOG_BUILD_EXAMPLE=OFF
# Build spdlog
cmake --build _builds --config Release
# Install spdlog
cmake --build _builds --target install
cd ..
# Setup SPDLOG_HOME to point to spdlog dependency installation path for the built library, here PWD is the RISC-V-TLM project cloned directory
export SPDLOG_HOME=$PWD/spdlog/install
```

If the SystemC library is not found at run time, add its `lib` directory to `LD_LIBRARY_PATH`.

### Using cmake

It is possible to use cmake:
```sh
# Create and cd into the build directory for RISC-V-TLM project
mkdir build
cd build
# Configure the project using CMake
cmake -DCMAKE_BUILD_TYPE=Release ..
# For additional configuration one can refer the CMake documentation on additional configuration options.
make
```

note that SystemC must be compiled with cmake:
```sh
cd <systemc directory>
mkdir build
cd build
cmake ../ -DCMAKE_CXX_STANDARD=17
make
```

### Arguments
-L loglevel: 3 for detailed (INFO) log, 0 to ERROR log level

-f filename: program to run, ELF or Intel HEX (the format is detected from the content). The reset PC is the ELF entry point (or the HEX start address record); with an ELF file that has a `tohost` symbol, `-H` is not needed

`-l file@address` (address in hex): load a raw binary at a physical address, e.g. `-l Image@80200000`; can be repeated (firmware, kernel, device tree, initrd)

-s address (hex): reset PC (default: the entry point of `-f`, else the start of the RAM)

-d address (hex): device tree address. At reset a0 = 0 (hart ID) and a1 = this address, as OpenSBI and Linux expect. With the `linux` profile and no `-d`, the simulator generates the device tree from its configuration (hart and ISA, MMU type, RAM, CLINT, PLIC, UART, `timebase-frequency`, `/chosen`) and puts it 2 MiB below the end of the RAM

-A text: kernel command line in the generated device tree (default `console=ttyS0 earlycon=sbi`)

-i file: initrd, loaded just below the generated device tree and listed in `/chosen`

-O file: also write the generated device tree to a file (`dtc -I dtb -O dts file` shows it)

-D Enter in Debug mode, simulator starts gdb server on port 1234 (Beta)

-g port: as -D, on this TCP port

-R 32 or 64 to choose 32-bit or 64-bit architecture

-F fp: floating point, with either profile: `none` (default, no FPU), `f` (F extension, single precision) or `fd`
(F and D, single and double precision: RV32GC/RV64GC). `misa` and the generated device tree list the extensions. With
the `embedded` profile `mstatus.FS` starts as Initial, so a bare-metal program can use the FPU at once; with the `linux`
profile it starts Off, and the firmware and the kernel enable it. Without the FPU an FP instruction is illegal

-X list: optional extensions, comma-separated, with either profile: `zba`, `zbb`, `zbs` (`b` = the three: B, bit
manipulation) and `zicond` (integer conditional operations); `none` turns them off (the default). E.g. `-X b,zicond`
for a hart like `rv64gc_zba_zbb_zbs_zicond`. `misa` has the B bit when Zba, Zbb and Zbs are on, and the generated
device tree lists the extensions. Without them their instructions are illegal, as on an RV32IMAC/RV64IMAC hart

-m MiB: main memory size (default 16 with the embedded profile, 128 with the linux profile)

-b address (hex): main memory base address (default 0 with the embedded profile, 80000000 with the linux profile)

-P profile: the simulated platform.
* `embedded` (default): M-mode only. The model for bare-metal programs and RTOSes such as FreeRTOS; `mstatus.MPP` always reads M and `misa` has no S or U.
  A program that has not installed a trap handler (`mtvec` = 0) stops at an `EBREAK` or an unknown instruction; once
  `mtvec` is set, these trap as usual.
* `linux`: M, S and U privilege modes, Sv32/Sv39 virtual memory, CLINT, PLIC, UART and the test device, RAM at 0x80000000. OpenSBI and Linux boot on it (see [Linux](#linux)).

-T dump the signature region (signature-based test suites) at the end of the simulation

-c console mode: the Trace peripheral writes to stdout instead of an xterm, and the simulator does not wait for Enter at the end.
Without a `DISPLAY` (e.g. in CI) the Trace peripheral always writes to stdout

-H address (hex) of `tohost`: a write to it stops the simulation; the value 1 means pass, any other value means fail (riscv-tests convention)

-M ns: stop the simulation after this simulated time (timeout)

-Q ns: temporal decoupling quantum (default 1000). The CPU executes instructions ahead of the SystemC kernel for up to
this time before it lets the other processes (devices) run. The quantum also ends at the next scheduled event, such as
a timer deadline, so a timer interrupt is taken at the same instruction as without decoupling, and every access to a
device synchronises first, so devices see the CPU's time. `-Q 0` synchronises after every instruction (slower).
With `-D` (GDB) there is no decoupling

Exit codes: 0 pass (or normal end), 1 test failed (`tohost` != 1), 2 stopped without a write to `tohost` (with -H), 3 timeout

## Cross-compiler
The tests and examples use the bare-metal [xPack RISC-V GCC](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases)
(`riscv-none-elf-`, with newlib and multilibs for RV32 and RV64); just extract it and add its `bin` directory to `PATH`.
The Linux scripts use the distribution's `riscv64-linux-gnu-` toolchain (`sudo apt install gcc-riscv64-linux-gnu`).

You can also build the toolchain yourself (from https://github.com/riscv/riscv-gnu-toolchain):
~~~sh
git clone --recursive https://github.com/riscv/riscv-gnu-toolchain
cd riscv-gnu-toolchain
./configure --prefix=/opt/riscv --with-arch=rv32gc --with-abi=ilp32
make
# ...
# wait for long time ...
# ...
export PATH=$PATH:/opt/riscv/bin
~~~

The Makefiles of the example programs in `tests/` use the `riscv-none-elf-` toolchain by default; set another one with
`make RISCV_PREFIX=riscv32-unknown-elf-`.

In tests/C/long_test1/ example there is a Makefile that compiles a project with any .c files and links them against new-lib nano. 
There is a Helper_functions.c file with defiitions of all missing functions needed by the library (**_read()**, **_close()**, **_fstat_r()**, 
**_lseek_r()**, **_isatty_r()**, **_write()**). All of them are defined empty except **_write()** that is written to use the Trace perihperal. 
The definition of the function **_write()** allows developer to use printf() as usual and the stdout will be redirected to the Trace perihperal.

Programs that use floating point in hardware are built with a hard-float ABI and run with `-F`:
```sh
riscv-none-elf-gcc -O2 -march=rv32imafdc -mabi=ilp32d --specs=nosys.specs prog.c -o prog.elf -lm
build/RISCV_TLM -c -F fd -f prog.elf
riscv-none-elf-gcc -O2 -march=rv64imafc -mabi=lp64f --specs=nosys.specs prog.c -o prog.elf -lm   # F only
build/RISCV_TLM -c -R 64 -F f -f prog.elf
```

Programs built for the bit-manipulation and Zicond extensions run with `-X`:
```sh
riscv-none-elf-gcc -O2 -march=rv64imac_zicond_zba_zbb_zbs -mabi=lp64 --specs=nosys.specs prog.c -o prog.elf
build/RISCV_TLM -c -R 64 -X b,zicond -f prog.elf
```

## Debug
With `-D` the simulator starts a GDB server on TCP port 1234 (`-g <port>` for another port) and
waits for GDB before running the first instruction. Connect with any RISC-V GDB, for example the
xPack `riscv-none-elf-gdb`:

```
riscv-none-elf-gdb program.elf
(gdb) target remote :1234
```

Supported:
* breakpoints, continue (Ctrl-C stops it), step and kill;
* watchpoints (`watch`, `rwatch`, `awatch`) on loads and stores;
* the x0-x31 and pc registers, and the CSRs by name (`info registers mstatus`, `p $satp`), read
  and write: the server sends GDB a target description with the CSRs of the configuration;
* with `-F`, the floating-point registers (`p $fa0`, `set $ft0 = 1.5`) and `fflags`, `frm`, `fcsr`;
* memory, read and write, at the addresses the program sees: with the linux profile and paging
  on, the MMU translates them in the current privilege mode (without the permission checks).
  The main memory and the device registers (UART, CLINT, PLIC, legacy timer) answer; reading a
  device register has no side effects (the UART receive buffer and the PLIC claim are not
  consumed). Device registers are read-only from GDB for now: GDB runs before the simulation
  starts (#98).

RV32 and RV64, embedded and linux profiles, are tested in CI by `ci/run-gdb-tests.sh`.

The simulation ends when GDB detaches, kills the program or disconnects. SystemC time does not
advance while GDB controls the CPU: timers and interrupts do not work in a debug session (#98).

An Eclipse "C/C++ Remote Application" debug configuration (TCP, port 1234) should also work; it
has not been checked with the current server.

![Debug configuration](doc/DebugConfiguration.png)

## Docker container

The `Dockerfile` builds an image with SystemC 3.0.3, the simulator and a RISC-V cross-compiler
(`riscv64-unknown-elf-gcc`), from the source tree it is built in. CI checks that it builds on every pull request.

### How to use Docker
```sh
docker build -t riscv-tlm .
# Run a program from the host (here in the current directory)
docker run --rm -v $PWD:/work -u $UID riscv-tlm RISCV_TLM -c -f /work/program.elf
# Or work inside the container: the simulator is RISCV_TLM (on the PATH), the sources are in /usr/src/RISC-V-TLM
docker run --rm -it -v $PWD:/work -u $UID riscv-tlm bash
```
To see the Trace peripheral's xterm instead of `-c`, also pass the display:
`-e DISPLAY=$DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix:rw`.

An older image is available at https://hub.docker.com/r/mariusmm/riscv-tlm.

Performance is not affected by running the simulator inside the container

## Test
See [doc/passed_tests.md](doc/passed_tests.md) for the current results and how to run every suite.

### Continuous integration
Every pull request runs `.github/workflows/ci.yml`:

| Job | What it checks |
| --- | --- |
| Build | GCC and Clang, warnings are errors |
| riscv-tests | RV32 and RV64 `ui`, `um`, `ua`, `uc`, `mi`, `uf`, `ud` (the FP suites with `-F fd`, and `uf` also with `-F f`), with both profiles; with the linux profile also `si` and the user tests with virtual memory on (`v` environment) (`ci/run-riscv-tests.sh`) |
| ACT4 | the architectural certification tests of the current riscv-arch-test framework, with Sail as reference model, for both profiles, RV32 and RV64, with F and D (`-F fd`), Zba, Zbb, Zbs and Zicond (`-X b,zicond`) (`ci/run-act4.sh`, configurations in `ci/act4`; results in `doc/passed_tests.md`). The generated tests are cached; they are generated again, in a few minutes, only when the ACT4 commit, the Sail release, the toolchain or a configuration changes |
| Example programs | the programs in `tests/` build, run and print the expected output (`ci/run-smoke-tests.sh`) |
| Timer and UART | the `embedded` Timer, with 4- and 8-byte accesses (`ci/run-timer-tests.sh`), and the UART console, polled and with interrupts, in both profiles (`ci/run-uart-tests.sh`) |
| Bit manipulation | every Zba, Zbb, Zbs and Zicond instruction, RV32 and RV64, on edge values and pseudo-random operands against a reference built without them; and an illegal instruction without `-X` (`ci/run-bitmanip-tests.sh`) |
| Sanitizers | riscv-tests, the loader, UART, Timer and bit-manipulation tests, and ACT4 (embedded RV32, linux RV64, from the cached tests) on an ASan + UBSan build |
| Linux boot | OpenSBI and Linux boot to `/init`, which powers off; then commands are typed at its shell, also with `-F fd` and with `-X b,zicond` (`ci/linux/`) |
| Zephyr | Zephyr samples and kernel and arch tests, built for the boards of both profiles (`riscv_tlm_rv32`/`rv64` and `riscv_tlm_embedded_rv32`/`rv64`), run on the simulator (`ci/run-zephyr-tests.sh`) |
| RTEMS (separate workflow) | the whole RTEMS testsuite (about 700 tests per BSP) with `rtems-test`: the generic `rv64imafdc` and `rv32imac` BSPs on the `linux` profile, the `riscvtlm64` and `riscvtlm32` variants on the `embedded` profile (`.github/workflows/rtems.yml`, `ci/run-rtems-tests.sh`; the RTEMS toolchain is built once and cached) |
| Linux user space (nightly, separate workflow) | a Buildroot user space boots to `login:`; root logs in, runs commands and powers off (`ci/linux/login-test.sh`) |
| Docker image | the image builds from the pull request's code |

Every night, `.github/workflows/nightly.yml` also runs the checks that are too slow or too noisy for every pull request:

| Job | What it reports |
| --- | --- |
| Performance | Dhrystone and FreeRTOS speed, host instructions per simulated instruction (valgrind, the same on any host) and the Linux boot time, compared with the previous night: a warning when one is more than 10 % worse (`ci/run-perf.py`, which also runs locally) |
| Static analysis | cppcheck and clang-tidy (checks in `.clang-tidy`) findings, in the job summary |

Tests that fail today are listed in `ci/riscv-tests/xfail-*.txt` and `ci/act4/*/xfail.txt`, and known sanitizer findings in
`ci/ubsan.supp` and `ci/lsan.supp`. A job fails on a new failure, and also when a listed test passes: remove it from the list in
the same pull request.

The scripts run locally too. They use the `riscv-none-elf-` toolchain by default; set `RISCV_PREFIX` for another one, e.g.:
```sh
git clone https://github.com/riscv-software-src/riscv-tests.git && git -C riscv-tests submodule update --init env
RISCV_PREFIX=riscv64-unknown-elf- ci/run-riscv-tests.sh build/RISCV_TLM riscv-tests 32
```
The pinned commits of riscv-tests and ACT4, and the Sail release, are in the workflow file.

In the `tests/asm` directory there are some basic assembly examples. To build and run one:
```sh
riscv-none-elf-as -march=rv32i tests/asm/EternalLoop.asm -o EternalLoop.o
riscv-none-elf-ld -m elf32lriscv EternalLoop.o -o EternalLoop.elf
build/RISCV_TLM -c -f EternalLoop.elf
```
This example loops forever: press Ctrl+C to stop it.

### C code
The `tests/C` directory contains simple examples in C. Each directory contains
an example, to compile it just:
```sh
make
```
and then run the generated `.hex` file: `build/RISCV_TLM -c -f <example>.hex`.

### FreeRTOS
FreeRTOS can run in this simulator!

In the `tests/FreeRTOS/` directory there are the port files (port.c, portmacro.h, portasm.S) and main file (freertos_test.c) ported to this RISC-V model.

### Linux
With the `linux` profile the simulator boots OpenSBI and Linux (RV64, Sv39), with or without the FPU (`-F fd`). `ci/linux/build.sh` builds:
* OpenSBI `fw_jump` (`PLATFORM=generic`), loaded at 0x80000000;
* Linux (`tinyconfig` plus `ci/linux/kernel.config`), loaded at 0x80200000, with a built-in initramfs. It has FPU support,
  which it uses only when the device tree lists F and D, so the same kernel runs with and without `-F fd`; likewise its
  Zbb string functions are patched in at boot only when the device tree lists Zbb (`-X b,zicond`);
* a small `/init` (`ci/linux/init.c`, built with the kernel's nolibc for `rv64imac`, so no C library is needed). It prints
  `/proc/cpuinfo` and `/proc/interrupts`, then powers off or, with `tlm.shell` on the kernel command line, runs a small shell
  on the console. Its `fpu` command uses the D registers (run with `-F fd`).

It needs only the `riscv64-linux-gnu-` toolchain (for OpenSBI, the kernel and `/init`), `flex`, `bison` and `bc`; on Debian or
Ubuntu: `sudo apt install gcc-riscv64-linux-gnu flex bison bc`. The device tree is generated by the simulator.
```sh
ci/linux/build.sh build/linux                  # downloads and builds OpenSBI 1.8.1 and Linux 6.12 (about a minute on 12 cores)
ci/linux/run.sh build/RISCV_TLM build/linux    # interactive (with -F fd): type commands, "poweroff" to end
ci/linux/boot-test.sh build/RISCV_TLM build/linux   # what CI runs
```
The same as a command line:
```sh
build/RISCV_TLM -P linux -R 64 -F fd -s 80000000 -l build/linux/fw_jump.bin@80000000 -l build/linux/Image@80200000 \
    -A "console=ttyS0 earlycon=sbi tlm.shell"
```
The boot to `/init` takes about a second. When Linux powers off (through SBI and the `syscon-poweroff` test device at
0x100000), the simulator ends with exit code 0.

`WFI` stops fetching until an interrupt is pending and enabled in `mie` (in both profiles). In the `linux` profile the
idle time then runs at the host's pace, not faster: an idle shell hardly uses the host CPU, and `sleep 1` takes about one
second. Busy code still runs as fast as the simulator can. At the end, the simulator reports the time spent waiting in WFI, and the
`instr/sec` figure counts only the time the CPU was running, so it does not drop when the shell is left waiting.

#### Buildroot user space (login prompt)
With `ROOTFS=buildroot`, `build.sh` also builds a Buildroot 2026.02 user space (busybox, glibc, `rv64gc`/`lp64d` hard
float, so it needs `-F fd`; `ci/linux/buildroot.config`) and builds it into the kernel, with the options in `ci/linux/kernel-rootfs.config`. The
first build takes 30 to 60 minutes, because Buildroot builds its own toolchain. It also needs
`sudo apt install build-essential patch cpio unzip rsync file wget python3`.
```sh
ROOTFS=buildroot ci/linux/build.sh build/linux-buildroot
ci/linux/run.sh build/RISCV_TLM build/linux-buildroot -A "console=ttyS0 earlycon=sbi"   # log in as root, no password
ci/linux/login-test.sh build/RISCV_TLM build/linux-buildroot   # what the nightly CI job runs
```
The `login:` prompt appears after about 30 seconds. `poweroff` stops the services and ends the simulation with exit
code 0. The workflow `.github/workflows/linux-userspace.yml` runs this every night, by hand, and on pull requests that
change the Buildroot configuration.

### Zephyr
[Zephyr](https://www.zephyrproject.org/) runs on both profiles. This repository is a Zephyr module
(`-DZEPHYR_EXTRA_MODULES=<RISC-V-TLM>`) with four boards in `zephyr/`:

| Board | Profile | Platform |
| ----- | ------- | -------- |
| `riscv_tlm_rv32`, `riscv_tlm_rv64` | `-P linux` | Zephyr's `qemu_virt_riscv` SoC (the simulator's `linux` platform is the one of QEMU `virt`): CLINT, PLIC with 31 sources, NS16550 UART, 128 MiB of RAM at 0x80000000 |
| `riscv_tlm_embedded_rv32`, `riscv_tlm_embedded_rv64` | `embedded` (default) | the `riscv_tlm_embedded` SoC (`zephyr/soc`): the legacy Timer as the machine timer (1 GHz), the UART at 0x40008000 on the machine external interrupt, 16 MiB of RAM at 0 |

The device trees describe exactly the simulator (one hart, F and D). Tested with Zephyr v4.5.0 and Zephyr SDK 1.0.1.

```sh
# In a Zephyr workspace (west init / west update; the HAL modules are not needed)
west build -b riscv_tlm_rv32 zephyr/samples/hello_world -- -DZEPHYR_EXTRA_MODULES=<RISC-V-TLM>
<RISC-V-TLM>/build/RISCV_TLM -P linux -R 32 -f build/zephyr/zephyr.elf     # -R 64 for riscv_tlm_rv64

west build -b riscv_tlm_embedded_rv32 zephyr/samples/hello_world -- -DZEPHYR_EXTRA_MODULES=<RISC-V-TLM>
<RISC-V-TLM>/build/RISCV_TLM -c -R 32 -f build/zephyr/zephyr.elf          # -R 64 for riscv_tlm_embedded_rv64
```
```
*** Booting Zephyr OS build v4.5.0 ***
Hello World! riscv_tlm_rv32/qemu_virt_riscv32
```
* The console is the UART, on the simulator's stdin and stdout. Zephyr idles in `WFI` at the end: stop the simulator
  with Ctrl+C, or give it a time limit with `-M <ns>`. `sys_poweroff()` ends the simulation (the test device with
  `linux`, an access at 0x90000000 with `embedded`).
* With the `embedded` profile `WFI` does not wait for host time, so idle periods (`k_sleep`) cost almost nothing.
* `-DBOARD_ROOT=<RISC-V-TLM>/zephyr` also finds the `linux` boards, but not the SoC of the `embedded` ones: use the
  module for those.
* Programs built with `CONFIG_FPU=y` need `-F fd`.
* PMP is off in the boards (`CONFIG_RISCV_PMP=n`): the simulator does not check PMP yet
  ([#102](https://github.com/mariusmm/RISC-V-TLM/issues/102)).
* The images built for Zephyr's `qemu_riscv32` and `qemu_riscv64` boards also run (with `-m 256`).

`ci/run-zephyr-tests.sh build/RISCV_TLM <Zephyr workspace>` (`PROFILE=embedded` for the `embedded` boards) builds and
runs, for RV32 and RV64, the samples
`hello_world`, `synchronization`, `philosophers` and `drivers/uart/echo_bot` (UART receive interrupts), and the tests `kernel/common`, `context`, `sleep`, `timer/timer_api`, `threads/thread_apis`, `semaphore`,
`mutex/mutex_api`, `fpu_sharing/generic`, `arch/common/interrupt`, `arch/riscv/atomic`, `arch/riscv/fpu_sharing` and
(RV64) `arch/riscv/fatal`.

### RTEMS
[RTEMS](https://www.rtems.org/) 7 runs on both profiles (`rtems/README.md` has the details):

| Profile | RTEMS BSP | Run |
| --- | --- | --- |
| `linux` | the generic `riscv/rv64imafdc` and `riscv/rv32imac`, unmodified: the simulator's device tree has everything they need | `RISCV_TLM -P linux -R 64 -F fd -f hello.exe` (`-R 32` for `rv32imac`) |
| `embedded` (default) | `riscv/riscvtlm64` and `riscv/riscvtlm32`, which `rtems/riscv-tlm-bsp.patch` adds: built-in device tree, the legacy Timer as the machine timer, polled UART console, power off through `tohost` | `RISCV_TLM -R 64 -F fd -f hello.exe` (`-R 32` for `riscvtlm32`) |

```bash
ci/build-rtems-toolchain.sh ~/rtems-tools        # riscv-rtems7 with the RTEMS Source Builder (about 1.5 h)
ci/build-rtems.sh ~/rtems-tools                   # RTEMS + patch + tests, in build/rtems/build/riscv/<BSP>
PROFILE=embedded ci/run-rtems-tests.sh build/RISCV_TLM ~/rtems-tools build/rtems/build   # or PROFILE=linux
```

Results (RTEMS `38f018690d58`, `rtems-test`):

| BSP | Passed | Failed | User input | Expected fail | Benchmark |
| --- | --- | --- | --- | --- | --- |
| `rv64imafdc`, `rv32imac` (`linux`) | 671 | 2 | 6 | 25 | 3 |
| `riscvtlm64`, `riscvtlm32` (`embedded`) | 669 | 2 | 6 | 25 | 3 |

* The 2 failures, `psxsem01` and `psxclockrealtime01`, are an RTEMS bug: `sem_timedwait()` blocks with interrupts
  disabled (`rtems/expected-failures.txt`). The expected failures are the ones RTEMS itself declares.
* The `embedded` variants have two tests fewer: `tm27` and `validation-intr` need a machine software interrupt,
  which that profile does not have.

## Documentation
* [doc/SPEC_COMPLIANCE.md](doc/SPEC_COMPLIANCE.md): what is implemented, per profile, and the known deviations from the
  RISC-V specifications.
* [doc/passed_tests.md](doc/passed_tests.md): current test results and how to run the tests.
* [doc/Hierarchy.png](doc/Hierarchy.png): the modules; it is generated from `doc/Hierarchy.dot` with Graphviz.

The code is documented with Doxygen (`doc/Doxyfile`). With Doxygen installed, CMake adds a `doc` target:
`cmake --build build --target doc` writes the HTML pages to `doc/html`.

## Contribute
There are several ways to contribute to this project:
* Test
* Pull request are welcome (see TODO list)
* Good documentation
* RTL-Level simulation


## Authors and credits
RISC-V-TLM is managed by Màrius Montón.

If you find this code useful, please consider citing:
```
@inproceedings{montonriscvtlm2020,
        title = {A {RISC}-{V} {SystemC}-{TLM} simulator},
        booktitle = {Workshop on {Computer} {Architecture} {Research} with {RISC}-{V} ({CARRV 2020}),
        author = {Montón, Màrius},
        year = {2020}
}
```

## Publications
I've published a paper describing the RISC-V simulator in [CARRV 2020](https://carrv.github.io/2020/) conference ([pdf](http://mariusmonton.com/wp-uploads/2020/05/CARRV2020_paper_7_Monton.pdf)).

##  License

Copyright (C) 2018, 2019, 2020, 2021, 2022 Màrius Montón ([\@mariusmonton](https://twitter.com/mariusmonton/))

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
