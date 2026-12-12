# RISC-V-TLM: Compliance with Official RISC-V Specifications

This document summarizes how the RISC-V-TLM simulator aligns with the official RISC-V specifications (Unprivileged ISA, Privileged Architecture, and related extensions). It is based on a review of the codebase and the stated scope **RV32IMAC** and **RV64IMAC**.

---

## 1. Project Scope

- **RISC-V-TLM** is a **TLM-2 / SystemC** instruction-level simulator (not RTL).
- **Claimed ISA:** RV32IMAC and RV64IMAC (see README).
- **Actually implemented:** Base I (RV32/RV64), Zicsr (CSR instructions), Zifencei (FENCE.I), M, A, and C (integer/address parts only). URET, SRET (SSTATUS restore), and misaligned load/store traps are implemented. No F/D.

So the project implements a **usable RV32/RV64 integer + M + A + C (+ Zicsr) CPU model**, but it does **not** implement every optional RISC-V extension or every detail of the privileged specification.

---

## 2. What Is Implemented and Aligned with the Specs

### 2.1 Base Integer (RV32I / RV64I)

All base integer instructions and encodings are present in `BASE_ISA.h` / `BASE_ISA.cpp`:

- **AUIPC, LUI, JAL, JALR** and all **branch** (BEQ, BNE, BLT, BGE, BLTU, BGEU) and **load/store** (LB, LH, LW, LBU, LHU, SB, SH, SW).
- **Immediate ALU:** ADDI, SLTI, SLTIU, XORI, ORI, ANDI, SLLI, SRLI, SRAI.
- **Register ALU:** ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND.
- **FENCE, ECALL, EBREAK.**

RV64 adds LWU, LD, SD and the *W* variants (ADDIW, SLLIW, SRLIW, SRAIW, ADDW, SUBW, SLLW, SRLW, SRAW). Immediates and shift amounts (including RV64 shamt) are handled according to the spec.

### 2.2 Zicsr (CSR Instructions)

CSRRW, CSRRS, CSRRC, CSRRWI, CSRRSI, CSRRCI are implemented. CSR semantics (e.g. not writing the CSR when rd=0 for CSRRS/CSRRC) match the spec. The return value of `Exec_CSRRS` when rd=0 is misleading but does not affect PC advancement.

### 2.3 M Extension

In `M_extension.h` / `M_extension.cpp`: MUL, MULH, MULHSU, MULHU, DIV, DIVU, REM, REMU; for RV64: MULW, DIVW, DIVUW, REMW, REMUW. Behaviour matches the Unprivileged M extension.

### 2.4 A Extension

In `A_extension.h` / `A_extension.cpp`: LR, SC, AMOSWAP, AMOADD, AMOXOR, AMOAND, AMOOR, AMOMIN, AMOMAX, AMOMINU, AMOMAXU. Opcodes and behaviour align with the A extension.

### 2.5 C Extension (Integer Part)

In `C_extension.h` / `C_extension.cpp`: Integer/address compressed instructions (e.g. C.ADDI4SPN, C.LW, C.SW, C.LD, C.SD, C.ADDI, C.LI, C.LUI, C.JALR, C.JR, C.MV, C.ADD, C.EBREAK, etc.) are implemented. C opcodes that require F/D (e.g. C.FLD, C.FSD) are decoded; without F/D they are not executed as float ops and are treated as illegal, which is correct for an IMAC profile.

### 2.6 Privileged (M-Mode)

Machine CSRs used: MSTATUS, MISA, MIE, MIP, MTVEC, MEPC, MCAUSE, MTVAL, MSCRATCH. **MRET** restores PC from MEPC and updates MSTATUS (MPIE→MIE, MPP) per spec. Timer interrupt handling (MTIP, MSIP, MEIP, MIE masking, MEPC/MCAUSE/MTVAL, MTVEC direct/vectored) is implemented. This matches the intended M-mode-only usage.

### 2.7 Registers and MISA

Register file and PC; MISA is set for I, M, A, C and correct MXL (RV32 vs RV64) in `Registers.cpp`. No F/D in MISA.

### 2.8 Testing

`doc/passed_tests.md` and the riscv-arch-test setup show many I, M, and C tests passing. The README states that “riscv-test almost complete” and “riscv-compliance” have been run.

**Conclusion for this section:** For **RV32IMAC / RV64IMAC + Zicsr** and **M-mode**, the implementation is largely **compliant** with the relevant official Unprivileged and Privileged (M-mode) behaviour that the code targets.

---

## 3. Gaps and Deviations (addressed)

### 3.1 Zifencei (FENCE.I) — FIXED

FENCE.I is implemented: decode (funct3=001 in FENCE opcode), Exec_FENCE_I() (no-op in TLM), and exec_instruction case. Zifencei arch-tests can be run.

### 3.2 URET — FIXED

URET is implemented: CSR_UEPC and CSR_USTATUS (with USTATUS_UIE/UPIE) are initialized; Exec_URET() sets PC from UEPC and restores USTATUS (UIE=UPIE, UPIE=1); case OP_URET in exec_instruction.

### 3.3 SRET — FIXED

SRET now restores SSTATUS: SIE=SPIE, SPIE=1, SPP=0 in addition to PC=SEPC. S-mode is still not executed; CSR state is consistent for compatibility.

### 3.4 RaiseException (mstatus) — FIXED

RaiseException() now updates MSTATUS per Privileged Spec on trap: MPIE=MIE, MIE=0, MPP=current privilege (M-mode). Exception cause is no longer written into mstatus; MCAUSE is set separately.

### 3.5 Misaligned Access — IMPLEMENTED

Misaligned load/store now raise traps: LOAD_ADDR_MISALIGN (cause 4) and STORE_AMO_ADDR_MISALIGN (cause 6). MTVAL is set to the faulting address. Alignment checks are applied in BASE_ISA for LH, LW, LHU, LWU, LD and SH, SW, SD.

### 3.6 F/D and Other Extensions

**F/D** are not implemented (and not claimed). `F_extension.cpp` exists but is not wired into the CPU. C.FLD/C.FSD etc. are decoded in the C extension but not executed as float; without F they would be illegal, which is consistent with IMAC.

Other optional or unratified extensions (B, K, V, Zbb, etc.) are not implemented. The core is strictly **I + M + A + C + Zicsr** (plus partial privileged).

---

## 4. Summary Table

| Area                 | Status vs official specs        |
|----------------------|----------------------------------|
| RV32I / RV64I        | Implemented and aligned          |
| Zicsr                | Implemented and aligned          |
| M extension          | Implemented and aligned          |
| A extension          | Implemented and aligned          |
| C (integer)          | Implemented and aligned          |
| Zifencei             | Implemented (FENCE.I)            |
| Privileged M-mode    | Aligned; RaiseException mstatus fixed |
| URET                 | Implemented                      |
| SRET                 | SSTATUS restore implemented      |
| Misaligned trap      | Implemented (LOAD/STORE_AMO_ADDR_MISALIGN) |
| F/D, B, K, V, etc.   | Not implemented                  |

---

## 5. Conclusions

1. The project **implements a working RV32/RV64 CPU** for the **IMAC + Zicsr + Zifencei** profile with **M-mode**, URET, SRET (SSTATUS), correct trap mstatus handling, and misaligned load/store traps.
2. For the **declared scope (RV32IMAC / RV64IMAC + Zicsr)**, the implementation is **compliant**; the previously identified gaps (Zifencei, URET, SRET, RaiseException, misaligned traps) have been addressed.

3. S-mode execution is not implemented; only CSR semantics for SRET and SSTATUS are maintained. F/D and other extensions remain out of scope.

---

*Document generated from codebase review. Last updated: February 2025. Compliance fixes applied on branch feature/full-spec-compliance.*
