# See LICENSE for license details.

#*****************************************************************************
# delegation.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for trap delegation and the S-mode CSR views (#34).
# With S-mode (-P linux): medeleg/mideleg WARL masks, sstatus/sie/sip as
# views of mstatus/mie/mip, delegated exceptions and interrupts taken in
# S-mode, M-level interrupts taken from S-mode, and URET illegal.
# Without S-mode (-P embedded): medeleg and mideleg do not exist.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif
RVTEST_CODE_BEGIN

  # Own M-mode trap handler (the environment's one ends the test on any ECALL).
  # s3: expected return point of an M-mode trap (0: none); the handler puts mcause in s1.
  # The S-mode handler puts scause in s5, sepc in s6, stval in s7 and sstatus in s8,
  # then does ECALL (cause 9) to come back to M-mode at s3.
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  li TESTNUM, 2
  csrr t0, misa
  li t1, (1 << 18)                # S
  and t0, t0, t1
  bnez t0, has_s

  # Without S-mode medeleg and mideleg do not exist
  li TESTNUM, 3
  li s1, 0
  la s3, 1f
  csrw medeleg, zero
1:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail
  # URET is illegal
  li TESTNUM, 4
  li s1, 0
  la s3, 1f
  .word 0x00200073                # uret
1:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail
  j pass

has_s:
  la t0, s_handler
  csrw stvec, t0

  # ---- medeleg / mideleg WARL ----
  li t0, -1
  csrw medeleg, t0
  csrw mideleg, t0
  csrr a0, medeleg
  csrr a1, mideleg
  li TESTNUM, 5
  li t0, 0xB3FF                   # all standard causes but ECALL from M (11)
  bne a0, t0, fail
  li TESTNUM, 6
  li t0, MIP_SSIP | MIP_STIP | MIP_SEIP
  bne a1, t0, fail
  csrw medeleg, zero
  csrw mideleg, zero

  # ---- sstatus is a view of mstatus ----
  li TESTNUM, 7
  li t0, MSTATUS_MIE | MSTATUS_MPIE
  csrs mstatus, t0
  csrr t1, sstatus
  li t2, MSTATUS_MIE | MSTATUS_MPIE | MSTATUS_MPP
  and t1, t1, t2
  bnez t1, fail                   # M-only fields are not visible
  csrc mstatus, t0
  li TESTNUM, 8
  csrsi sstatus, SSTATUS_SIE
  csrr t1, mstatus
  andi t1, t1, MSTATUS_SIE
  beqz t1, fail                   # written through to mstatus
  csrci sstatus, SSTATUS_SIE

  # ---- sie / sip show only the delegated bits ----
  li TESTNUM, 9
  csrwi mie, MIP_SSIP
  csrr t1, sie
  bnez t1, fail
  csrwi mideleg, MIP_SSIP
  csrr t1, sie
  li t2, MIP_SSIP
  bne t1, t2, fail
  csrw mie, zero
  csrw mideleg, zero

  # ---- delegated illegal instruction from U-mode is taken in S-mode ----
  li TESTNUM, 10
  li t0, (1 << CAUSE_ILLEGAL_INSTRUCTION)
  csrw medeleg, t0
  li t0, MSTATUS_MPP
  csrc mstatus, t0                # MPP = U
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  li s5, 0
  la s3, 2f
  mret
1:
  .word 0                         # illegal instruction, in U-mode
  j fail
2:
  li t0, CAUSE_SUPERVISOR_ECALL   # the S handler ran in S-mode
  bne s1, t0, fail
  li TESTNUM, 11
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s5, t0, fail
  la t0, 1b
  bne s6, t0, fail                # sepc
  li TESTNUM, 12
  andi t0, s8, SSTATUS_SPP
  bnez t0, fail                   # came from U-mode
  csrw medeleg, zero

  # ---- delegated S software interrupt taken in S-mode ----
  li TESTNUM, 13
  csrwi mideleg, MIP_SSIP
  csrwi mie, MIP_SSIP
  csrsi mstatus, MSTATUS_SIE
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  li t0, (MSTATUS_MPP & -MSTATUS_MPP) * PRV_S
  csrs mstatus, t0
  la t0, 1f
  csrw mepc, t0
  li s1, 0
  li s5, 0
  la s3, 2f
  mret
1:
  csrsi sip, MIP_SSIP             # raise it from S-mode
  j 1b
2:
  li t0, CAUSE_SUPERVISOR_ECALL
  bne s1, t0, fail
  li TESTNUM, 14
  li t0, (1 << (__riscv_xlen - 1)) | IRQ_S_SOFT
  bne s5, t0, fail
  li TESTNUM, 15
  andi t0, s8, SSTATUS_SPP
  beqz t0, fail                   # came from S-mode
  csrw mie, zero
  csrw mideleg, zero
  csrci mstatus, MSTATUS_SIE

  # ---- M-level interrupt is taken from S-mode even with mstatus.MIE = 0 ----
  li TESTNUM, 16
  csrci mstatus, MSTATUS_MIE
  csrwi mie, MIP_SSIP
  csrwi mip, MIP_SSIP             # pending, not delegated, not taken in M (MIE = 0)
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
  j 1b
2:
  li t0, (1 << (__riscv_xlen - 1)) | IRQ_S_SOFT
  bne s1, t0, fail
  csrw mie, zero
  csrw mip, zero

  # ---- URET is illegal ----
  li TESTNUM, 17
  li s1, 0
  la s3, 1f
  .word 0x00200073                # uret
1:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail

  TEST_PASSFAIL

  # Expected M-mode trap: record mcause in s1 and continue in M-mode at s3,
  # with interrupts disabled (MIE = 0, mie = 0).
  # Otherwise (pass/fail ECALL) use the environment's handler.
  .align 2
priv_handler:
  beqz s3, trap_vector
  csrr s1, mcause
  csrw mie, zero
  li t0, MSTATUS_MPIE
  csrc mstatus, t0
  li t0, MSTATUS_MPP
  csrs mstatus, t0
  csrw mepc, s3
  li s3, 0
  mret

  # S-mode trap: record it, clear SSIP, and go back to M-mode with ECALL
  .align 2
s_handler:
  csrr s5, scause
  csrr s6, sepc
  csrr s7, stval
  csrr s8, sstatus
  csrci sip, MIP_SSIP
  ecall

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
