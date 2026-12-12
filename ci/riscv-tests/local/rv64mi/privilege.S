# See LICENSE for license details.

#*****************************************************************************
# privilege.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for privilege modes (#33).
# With S and U modes (-P linux): MRET to S and U, ECALL causes 8/9/11,
# MPP after MRET, and MRET/SRET/WFI illegal where the spec says so.
# Without them (-P embedded): MPP stays M and SRET is illegal.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif
RVTEST_CODE_BEGIN

  # Own trap handler: the environment's one ends the test on any ECALL.
  # s3 holds the expected return point of a trap (0: no trap expected).
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0
  li TESTNUM, 2
  csrr t0, misa
  li t1, (1 << 20)                # U
  and t0, t0, t1
  bnez t0, has_user

  # ---- M-mode only ----
  # MPP is WARL: writing U reads back M
  li TESTNUM, 3
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  csrr t1, mstatus
  and t1, t1, t0
  bne t1, t0, fail
  # SRET is illegal without S-mode
  li TESTNUM, 4
  li s1, 0
  la s3, 1f
  sret
1:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail
  j pass

has_user:
  # ---- ECALL from M ----
  li TESTNUM, 5
  li s1, 0
  la s3, 1f
  ecall
1:
  li t0, CAUSE_MACHINE_ECALL
  bne s1, t0, fail
  # MPP holds the mode the trap came from (M)
  li TESTNUM, 6
  li t0, MSTATUS_MPP
  and t1, s4, t0
  bne t1, t0, fail

  # ---- MRET to S, ECALL from S ----
  li TESTNUM, 7
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  li t0, (MSTATUS_MPP & -MSTATUS_MPP) * PRV_S
  csrs mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  ecall
  j fail
2:
  li t0, CAUSE_SUPERVISOR_ECALL
  bne s1, t0, fail
  # MPP = S in the trap
  li TESTNUM, 8
  li t0, MSTATUS_MPP
  and t1, s4, t0
  li t2, (MSTATUS_MPP & -MSTATUS_MPP) * PRV_S
  bne t1, t2, fail

  # ---- MRET to U, ECALL from U; MRET leaves MPP = U ----
  li TESTNUM, 9
  li t0, MSTATUS_MPP
  csrc mstatus, t0                # MPP = U
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  ecall
  j fail
2:
  li t0, CAUSE_USER_ECALL
  bne s1, t0, fail
  li TESTNUM, 10
  li t0, MSTATUS_MPP
  and t1, s4, t0
  bnez t1, fail                   # MPP was U in the trap

  # ---- MRET, SRET and WFI are illegal in U-mode ----
  li TESTNUM, 11
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  mret
  j fail
2:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail

  li TESTNUM, 12
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  sret
  j fail
2:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail

  li TESTNUM, 13
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  wfi
  j fail
2:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail

  # ---- MRET is illegal in S-mode ----
  li TESTNUM, 14
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  li t0, (MSTATUS_MPP & -MSTATUS_MPP) * PRV_S
  csrs mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  la s3, 2f
  mret
1:
  mret
  j fail
2:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail

  TEST_PASSFAIL

  # Expected trap: record mcause in s1 and mstatus in s4, then continue
  # in M-mode at s3. Otherwise (pass/fail ECALL) use the environment's handler.
  .align 2
priv_handler:
  beqz s3, trap_vector
  csrr s1, mcause
  csrr s4, mstatus
  li t0, MSTATUS_MPP
  csrs mstatus, t0                # return to M-mode
  csrw mepc, s3
  li s3, 0
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
