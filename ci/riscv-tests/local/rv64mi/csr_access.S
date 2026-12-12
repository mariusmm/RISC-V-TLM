# See LICENSE for license details.

#*****************************************************************************
# csr_access.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for CSR access checks (#35): unimplemented CSRs,
# writes to read-only CSRs, CSR privilege, counter enables (mcounteren,
# scounteren) and mtval on an illegal CSR access.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

# Run "insn" in mode "mode" (PRV_U or PRV_S) and expect mcause "cause"
# (CAUSE_USER_ECALL/CAUSE_SUPERVISOR_ECALL when it does not trap)
#define IN_MODE(testnum, mode, cause, insn...) \
  li TESTNUM, testnum;                         \
  li t0, MSTATUS_MPP;                          \
  csrc mstatus, t0;                            \
  li t0, (MSTATUS_MPP & -MSTATUS_MPP) * mode;  \
  csrs mstatus, t0;                            \
  la t0, 1f;                                   \
  csrw mepc, t0;                               \
  li s1, 0;                                    \
  la s3, 2f;                                   \
  mret;                                        \
1:                                             \
  insn;                                        \
  ecall;                                       \
2:                                             \
  li t0, cause;                                \
  bne s1, t0, fail

# Run "insn" in M-mode and expect an illegal-instruction exception
#define ILLEGAL_IN_M(testnum, insn...)         \
  li TESTNUM, testnum;                         \
  li s1, 0;                                    \
  la s3, 1f;                                   \
  insn;                                        \
  j fail;                                      \
1:                                             \
  li t0, CAUSE_ILLEGAL_INSTRUCTION;            \
  bne s1, t0, fail

RVTEST_CODE_BEGIN

  # Own trap handler: the environment's one ends the test on any ECALL.
  # s3: expected return point (0: none); the handler puts mcause in s1, mtval in s2.
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  # ---- in every profile ----
  # Unimplemented CSR (custom number)
  ILLEGAL_IN_M(2, csrr a0, 0x7c0)
  # mtval holds the instruction bits
  li TESTNUM, 3
  la t4, 1f
  li s1, 0
  la s3, 2f
1:
  csrr a0, 0x7c0
  j fail
2:
  lwu t1, 0(t4)
  bne s2, t1, fail
  # Write to a read-only CSR
  ILLEGAL_IN_M(4, csrw mhartid, zero)
  ILLEGAL_IN_M(5, csrrsi a0, mvendorid, 1)
  ILLEGAL_IN_M(6, csrw cycle, zero)
  # Read-only CSRs can be read, also with CSRRS/CSRRSI x0/0
  li TESTNUM, 7
  csrr a0, mhartid
  csrrsi a0, mvendorid, 0
  csrrc a0, cycle, zero
  # PMP registers exist
  csrw pmpaddr0, zero
  csrr a0, pmpcfg0

  csrr t0, misa
  li t1, (1 << 20)                # U
  and t0, t0, t1
  bnez t0, has_user

  # ---- M-mode only: no S-mode CSRs, no mcounteren ----
  ILLEGAL_IN_M(8, csrr a0, sstatus)
  ILLEGAL_IN_M(9, csrr a0, satp)
  ILLEGAL_IN_M(10, csrr a0, mcounteren)
  j pass

has_user:
  # ---- CSR privilege ----
  IN_MODE(11, PRV_U, CAUSE_ILLEGAL_INSTRUCTION, csrr a0, mstatus)
  IN_MODE(12, PRV_U, CAUSE_ILLEGAL_INSTRUCTION, csrr a0, sstatus)
  IN_MODE(13, PRV_S, CAUSE_ILLEGAL_INSTRUCTION, csrr a0, mscratch)
  IN_MODE(14, PRV_S, CAUSE_SUPERVISOR_ECALL, csrr a0, sscratch)

  # ---- counter enables ----
  csrw mcounteren, zero
  csrw scounteren, zero
  IN_MODE(15, PRV_S, CAUSE_ILLEGAL_INSTRUCTION, rdcycle a0)
  IN_MODE(16, PRV_S, CAUSE_ILLEGAL_INSTRUCTION, rdtime a0)
  li t0, 7
  csrw mcounteren, t0
  IN_MODE(17, PRV_S, CAUSE_SUPERVISOR_ECALL, rdtime a0)
  # U-mode also needs scounteren
  IN_MODE(18, PRV_U, CAUSE_ILLEGAL_INSTRUCTION, rdtime a0)
  li t0, 7
  csrw scounteren, t0
  IN_MODE(19, PRV_U, CAUSE_USER_ECALL, rdinstret a0)
  csrwi mcounteren, 2             # only time
  IN_MODE(20, PRV_U, CAUSE_ILLEGAL_INSTRUCTION, rdcycle a0)

  # ---- satp in S-mode with mstatus.TVM ----
  IN_MODE(21, PRV_S, CAUSE_SUPERVISOR_ECALL, csrr a0, satp)
  li t0, MSTATUS_TVM
  csrs mstatus, t0
  IN_MODE(22, PRV_S, CAUSE_ILLEGAL_INSTRUCTION, csrr a0, satp)
  li t0, MSTATUS_TVM
  csrc mstatus, t0

  TEST_PASSFAIL

  # Expected trap: record mcause in s1 and mtval in s2, continue in M-mode at s3.
  # Otherwise (pass/fail ECALL) use the environment's handler.
  .align 2
priv_handler:
  beqz s3, trap_vector
  csrr s1, mcause
  csrr s2, mtval
  li t0, MSTATUS_MPP
  csrs mstatus, t0
  csrw mepc, s3
  li s3, 0
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
