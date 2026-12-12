# Plan: Full RISC-V Spec Compliance Fixes

> **Status: done, kept for history.** This plan was carried out in commit `930dda8` (February 2026). Later work changed some
> of its decisions:
> - `URET` is now an illegal instruction: the N extension was removed from the specification.
> - S-mode and U-mode are now executed (the `linux` profile), with `SRET`, delegation and Sv32/Sv39.
> - `RaiseException` now traps into M-mode or S-mode, following the delegation registers.
>
> For the current state, see `doc/SPEC_COMPLIANCE.md`.

This document describes the changes required to make RISC-V-TLM fully compliant with the declared profile (RV32IMAC/RV64IMAC + Zicsr, M-mode). It is based on the gaps identified in **doc/SPEC_COMPLIANCE.md** (Section 3).

---

## Scope

Address each item in **doc/SPEC_COMPLIANCE.md** (Section 3) within the **declared profile** (RV32IMAC/RV64IMAC + Zicsr, M-mode). S-mode execution and full U-mode are out of scope; only the minimal CSR/instruction behaviour needed for compliance is added.

---

## 1. Fix RaiseException mstatus corruption

**File:** `inc/extension_base.h`

**Problem:** `RaiseException()` sets `m_cause = regs->getCSR(CSR_MSTATUS) | cause` and then `setCSR(CSR_MSTATUS, m_cause)`, which corrupts mstatus (exception cause is not part of mstatus).

**Change:** Replace the mstatus update with the privileged-spec trap behaviour:

- Read `mstatus = regs->getCSR(CSR_MSTATUS)`.
- Set **MPIE = MIE** (save interrupt-enable).
- Clear **MIE** (disable interrupts).
- Set **MPP** to current privilege (3 for M-mode): clear bits 12:11, then set to `0x3 << 11`.
- Write back with `regs->setCSR(CSR_MSTATUS, mstatus)`.

Keep existing logic for MEPC, MCAUSE, MTVAL, MTVEC, and PC. Remove any assignment of the exception cause into mstatus.

---

## 2. Implement Zifencei (FENCE.I)

**File:** `inc/BASE_ISA.h`

- **Opcode:** Same as FENCE (`0b0001111`). FENCE.I is distinguished by **funct3 = 001** (FENCE is 000).
- **Decode:** In the `case FENCE:` branch (around line 1931), switch on `get_funct3()`: if `0b000` return `OP_FENCE`, if `0b001` return `OP_FENCE_I`. Add enum `OP_FENCE_I` and constant `FENCE_I_F3 = 0b001` in the opCodes/Codes enums.
- **Execute:** Add `Exec_FENCE_I()` that performs a no-op (e.g. log and return true). In a TLM model without instruction-cache semantics, FENCE.I can be a no-op.
- **Switch:** In `exec_instruction`, add `case OP_FENCE_I: Exec_FENCE_I(); break;`.

---

## 3. Implement URET

**Files:** `inc/Registers.h`, `inc/BASE_ISA.h`, `src/Registers.cpp`

- **CSRs:** Add `CSR_UEPC (0x041)` and ensure `CSR_USTATUS (0x000)` is used (already defined in Registers.h). In `Registers.cpp` `initCSR()`, ensure UEPC and USTATUS exist in the CSR map (initialized to 0) so reads/writes don't fail.
- **URET semantics (Privileged Spec):** PC = UEPC; USTATUS.UIE = USTATUS.UPIE; USTATUS.UPIE = 1. USTATUS bits: UIE = bit 0, UPIE = bit 4. Add masks (e.g. `USTATUS_UIE`, `USTATUS_UPIE`) if not present.
- **Execute:** In `BASE_ISA.h`, add `Exec_URET()`: read UEPC and set PC; read USTATUS, set UIE from UPIE, set UPIE = 1, write USTATUS.
- **Switch:** Add `case OP_URET: Exec_URET(); PC_not_affected = false; break;` in `exec_instruction` (URET is already decoded to `OP_URET`).

---

## 4. Implement proper SRET semantics

**File:** `inc/BASE_ISA.h`, `inc/Registers.h`

- **Current:** SRET only does `PC = SEPC`; no sstatus update.
- **Change:** In `Exec_SRET()`: read SSTATUS; set **SIE = SPIE**, **SPIE = 1**, **SPP = 0** (bits per Privileged Spec: SIE=1, SPIE=5, SPP=8); write SSTATUS; set PC from SEPC. Add `CSR_SSTATUS` and SSTATUS bit masks in `Registers.h` if not already present (SSTATUS is 0x100).
- **Note:** No S-mode execution; this only keeps CSR state and PC consistent for code that executes SRET (e.g. in M-mode or for compatibility).

---

## 5. Optional: Misaligned load/store traps

**Files:** `inc/extension_base.h`, `inc/BASE_ISA.h`, and optionally C_extension/A_extension load-store paths

- **Exception cause:** Add `STORE_AMO_ADDR_MISALIGN = 6` to `Exception_cause` in `extension_base.h`. In `RaiseException`, handle it like other traps (e.g. set MTVAL to faulting address for store).
- **BASE_ISA.h:** Before each load (Exec_LB, Exec_LH, Exec_LW, Exec_LBU, Exec_LHU, Exec_LWU, Exec_LD) compute the effective address and, if `(addr % size) != 0`, call `RaiseException(LOAD_ADDR_MISALIGN, ...)` with appropriate MTVAL (faulting address) and return. Same for stores (Exec_SB, Exec_SH, Exec_SW, Exec_SD): if misaligned, `RaiseException(STORE_AMO_ADDR_MISALIGN, ...)`.
- **C_extension / A_extension:** Apply the same alignment checks before any load/store that uses the memory interface (or document that C/A use the same policy as base).
- **Design choice:** Spec allows either trap or transparent handling. This change adds the *trap* behaviour; if the project prefers to remain transparent, this step can be skipped and only documented.

---

## 6. CSRRS(rd=0) return value (optional clarity)

**File:** `inc/BASE_ISA.h`

- In `Exec_CSRRS()`, when `rd == 0`: do not read/write the CSR; **return true** (so the caller treats PC as "not affected by branch" and increments PC). Behaviour is already correct; only the return value is misleading.

---

## 7. Update documentation

- **README.md:** In the "BASE_ISA" bullet, after implementing FENCE.I, state that Zifencei is supported. If misaligned traps are not added, add a short note (e.g. under TODO or Description) that misaligned accesses are handled transparently per spec option.
- **doc/SPEC_COMPLIANCE.md:** After applying the fixes, update Section 3 and the summary table to mark Zifencei, URET, RaiseException, and SRET as fixed; add a note on misaligned (implemented vs transparent) and last-updated date.

---

## Implementation order

1. **RaiseException** (extension_base.h) — fixes trap handling for all exceptions.
2. **Zifencei** (BASE_ISA.h) — decode FENCE.I, add Exec_FENCE_I and switch case.
3. **URET** (Registers.h/cpp for UEPC/USTATUS, BASE_ISA.h Exec_URET + switch).
4. **SRET** (BASE_ISA.h Exec_SRET sstatus update; Registers.h SSTATUS masks if needed).
5. **Misaligned** (optional: extension_base.h cause, BASE_ISA.h checks, then C/A if desired).
6. **CSRRS** (optional: BASE_ISA.h return true when rd==0).
7. **Docs** (README, SPEC_COMPLIANCE.md).

---

## Files to touch (summary)

| File | Changes |
|------|--------|
| `inc/extension_base.h` | RaiseException mstatus logic; optionally add STORE_AMO_ADDR_MISALIGN and MTVAL for store. |
| `inc/BASE_ISA.h` | FENCE.I decode/exec/switch; Exec_URET + switch; Exec_SRET sstatus; optional misaligned checks in load/store; optional CSRRS return. |
| `inc/Registers.h` | Optional SSTATUS/USTATUS bit masks; ensure UEPC (0x041) defined. |
| `src/Registers.cpp` | initCSR: ensure UEPC (and USTATUS) entries exist for RV32 and RV64. |
| `README.md` | Zifencei and optional misaligned note. |
| `doc/SPEC_COMPLIANCE.md` | Update compliance status and date. |

No new source files are required; all changes are localized to existing headers and Registers.cpp.
