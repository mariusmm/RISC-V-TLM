# Requirements for a Complete, Correct RISC-V Core

This document describes what is **necessary** to claim a RISC-V implementation is **complete** and **correct** relative to the official specifications. “Complete” is always **profile-dependent**: there is no single “full RISC-V”; you must fix a **mandated ISA string** (e.g. `RV64GC`) and **privileged levels / extensions** (e.g. M/S/U + Sv39 + Hypervisor), then demonstrate conformance.

Use this as a checklist for design, implementation, and sign-off.

---

## 1. Fix the compliance target (mandatory first step)

Before writing or verifying anything, define in writing:


| Item                      | Example                          | Notes                                      |
| ------------------------- | -------------------------------- | ------------------------------------------ |
| Base XLEN                 | RV32 / RV64 / RV128              | Determines encodings and W-type ops        |
| ISA string                | e.g. `RV64IMAC`, `RV32GC`        | Every letter implies obligations           |
| Privilege modes           | M-only / M+U / M+S+U             | Controls CSRs, traps, paging, `satp`, etc. |
| Address translation       | Bare / Sv32 / Sv39 / Sv48 …      | Only if S-mode is supported                |
| Optional extensions       | Zicsr, Zifencei, Zba, F, D, V, … | Each has its own chapter in specs          |
| Hart count / memory model | 1 hart vs many                   | Multi-hart implies RVWMO and fence rules   |


All subsequent “done” criteria refer to **this** profile, not “all of RISC-V”.

---

## 2. Normative specification sources

Implement against **frozen or ratified** PDFs from [riscv.org/specifications](https://riscv.org/specifications/) (pin the **version** you certify against):

1. **The RISC-V Instruction Set Manual, Volume I: Unprivileged Architecture** — encodings, instruction semantics, CSR opcode behaviour for Zicsr, extension chapters (I, M, A, F, D, C, Q, …).
2. **Volume II: Privileged Architecture** — privilege modes, trap delegation, interrupt delivery, virtual memory, hypervisor (if claimed), CSR addresses and side effects.
3. **Extension-specific** ratified docs where Volume I delegates detail (e.g. some **Zimplied** / bit-manipulation profiles, **Vector**, **Crypto**).

Keep a **spec version table** in your project (Git SHA or PDF release date per extension).

---

## 3. Unprivileged ISA — correctness checklist

### 3.1 Base integer (RV32I / RV64I)

- Decode **every** opcode/funct3/funct7 **required** by your profile; illegal instructions must raise **illegal instruction** (or trigger extension-specific behaviour only if that extension is enabled in `misa` / discovery mechanism).
- Implement **exact** arithmetic and bitwise semantics, including **signed/unsigned** divides and REM rules, **shift amount** masking per XLEN.
- **Branches / jumps:** PC alignment rules (e.g. 2-byte for C, 4-byte for I-only where applicable).
- **Loads/stores:** alignment policy — either hardware misaligned support **or** precise misaligned traps with `**mtval`/`stval`** pointing at the faulting address (per your privilege doc version).

### 3.2 Standard extensions (only those in your ISA string)

For each claimed letter:


| Extension                | Core obligations                                                                                                      |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------- |
| **M**                    | MUL*, DIV*, REM* including RV64 `*W` forms                                                                            |
| **A**                    | LR/SC forward progress rules (platform-dependent); AMOs atomicity and ordering vs RVWMO                               |
| **F**                    | FP regs, rounding modes, CSR **frm/fflags**, NaN boxing RV32, FCVT*, all claimed instructions                         |
| **D**                    | DP semantics; pairs with F for typical RV32D/RV64D                                                                    |
| **C**                    | All compressed mappings; **illegal** if extension disabled in `misa` — **and** consistency with F/D if **GC** profile |
| **Zicsr**                | All six CSR ops; **rd=x0** write-suppression rules; **CSR accessibility** by privilege                                |
| **Zifencei**             | **FENCE.I** semantics (instruction-cache coherence model per platform; ISS often models as pipeline/sync barrier)     |
| **Others** (Zba, Zbb, …) | Per ratified chapter                                                                                                  |


### 3.3 Discovery and dynamic state

- `**misa`** bits reflect implemented extensions; **writable** bits only change if your spec version allows WARL behaviour you implement.
- `**marchid`/`mimpid`** etc. are identifiers, not logic — but must be consistent if software reads them.

---

## 4. Privileged architecture — completeness checklist

### 4.1 Traps and interrupts

- **Synchronous exceptions:** illegal opcode, breakpoint, load/store/inst alignment, access faults, ECALL from each mode, page faults if MMU enabled — with correct `**mcause`/`scause`** codes and `**mtval`/`stval**` when required.
- **Interrupts:** correct **priority**, **delegation** (`medeleg`/`mideleg`), **enable** bits in `mstatus`/`sstatus`/ `mie`/`sie`/`mip`/`sip`, **vectoring** (direct vs vectored `tvec`).
- **Trap entry:** save PC, update privilege, apply **spec-defined `mstatus`/`sstatus`** side effects (not ad hoc).
- **Trap return:** **MRET**, **SRET**, **URET** (if U-mode): restore PC **and** privilege-related state exactly as specified.

### 4.2 Privilege modes

If you claim **U** and/or **S**:

- **U-mode:** restricted CSR access; ECALL/EBREAK behaviour; **time** CSR readability per spec.
- **S-mode:** **SSCRATCH**, **SEPC**, **SCAUSE**, **STVAL**, **SATP**, **STVEC**, interrupt/exceptions delegation; **SFENCE.VMA** if translation enabled.

### 4.3 Virtual memory (if Sv* claimed)

- Implemented **satp** modes (bare vs page tables).
- Page-table walk, **accessed/dirty** semantics (where required), **PMP** interaction if PMP is implemented.
- **SFENCE.VMA** / **HFENCE** / **INVAL** variants per claimed Hypervisor level.

### 4.4 Timers and software interrupts

- **mtime/mtimecmp** (or platform-defined CLINT/ACLINT): interrupt generation consistent with **MTIE** and delegation.
- **MSIP** / inter-processor interrupts if claimed.

### 4.5 Physical memory protection (optional but common on cores)

If **PMP** is implemented: regions, locking, **LR/SC** interaction with PMP, fault reporting.

---

## 5. Memory consistency (multi-hart or ordering-visible implementations)

- For implementations where multiple harts or DMA observe memory: conform to **RVWMO** rules in the spec you pinned; **FENCE**, **FENCE.I**, **atomics**, **SC success/failure** ordering.
- A single-threaded ISS may document **sequential execution** as its memory model; that is still “correct” **for that product class** if documented — but not for a multi-core RTL core without RVWMO.

---

## 6. External and debug interfaces (product-dependent)

Not always required for “CPU core” in the narrow sense, but required for **platform-complete** chips:


| Component                       | Purpose                                                                           |
| ------------------------------- | --------------------------------------------------------------------------------- |
| **PLIC / interrupt controller** | Multiplex external IRQs to `mip` bits                                             |
| **CLINT / ACLINT**              | Timer and software interrupts                                                     |
| **Debug** (0.13/1.0)            | Abstract commands, halt/resume, triggers — only if you claim RISC-V Debug support |


---

## 7. Verification: proving “correct”

Correctness is **evidence-based**. Minimum recommended layers:

1. **Directed tests** — edge cases (divide by zero, CSR `rd=x0`, misaligned C branch, etc.).
2. **riscv-arch-test** (or successor compliance framework) — architecture tests for your ISA string.
3. **Random/differential** — compare against a reference model (Spike, Sail, another ISS) on generated code.
4. **Operating system smoke** — if Linux-capable: boot with intended MMU + interrupt setup.

Track **pass/fail per extension** and **privileged level** in a single compliance matrix (like `doc/SPEC_COMPLIANCE.md` but extended with tests).

---

## 8. Documentation you must ship with the core

1. **Compliance statement:** ISA string, spec versions, known deviations (WARL choices, optional REDUCED-PRECISION FP, etc.).
2. **Trap / CSR behaviour summary** for OS developers.
3. **Memory map** of integrated peripherals affecting timing interrupts.
4. **Verification report:** tests run, revisions, waivers with justification.

---

## 9. Relation to RISC-V-TLM (this repository)

This project implements **RV32IMAC / RV64IMAC** + **Zicsr / Zifencei** with **no F/D**, in two profiles (`doc/SPEC_COMPLIANCE.md`):

- **embedded:** M-mode only, for bare-metal programs and RTOSes;
- **linux:** M/S/U modes, delegation, **Sv32/Sv39**, CLINT, **PLIC** and an NS16550A UART. OpenSBI and Linux boot on it.

Each profile is a **coherent profile**, not “all of RISC-V”. To move toward a broader “complete” core by the criteria above, you would extend along axes such as:

- **Unprivileged:** F/D (needed for standard `rv64gc` Linux user space), Q, **Zcb**/bitmanip, Vector — each as a separate ratified block with tests.
- **Privileged:** **PMP** checks (the registers exist, the checks are not modelled), a trigger module, misaligned access support or emulation.
- **Consistency:** RVWMO if multiple agents observe memory (multi-hart).
- **Verification:** expand arch-test coverage and OS-level tests (a Buildroot/busybox user space).

---

## 10. One-page executive summary

A **complete correct RISC-V core** (for a chosen profile) requires:

1. **Pinned spec versions** (Volume I + II + extensions).
2. **Every instruction and CSR** in that profile implemented per spec, including **trap entry/return** and **illegal instruction** behaviour.
3. **Privilege modes** and **address translation** as claimed.
4. **Interrupt and timer** paths consistent with **mip/mie** and delegation.
5. **Memory model** appropriate to hart count and visibility.
6. **Objective verification** (compliance tests + differential/random as appropriate).
7. **Written compliance** and **known limitations**.

Without (1) and (7), “complete” is undefined; without (6), “correct” is unproven.

---

*This document is a requirements outline; it does not replace the ratified RISC-V specifications.*