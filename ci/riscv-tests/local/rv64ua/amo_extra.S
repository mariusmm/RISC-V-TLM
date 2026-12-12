# See LICENSE for license details.

#*****************************************************************************
# amo_extra.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for the A extension (#32), beyond riscv-tests:
# AMOs leave rs2 alone and work when rd == rs2, misaligned AMO/LR trap,
# .D is illegal on RV32, and the LR/SC reservation rules.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64U
#else
RVTEST_RV32U
#endif
RVTEST_CODE_BEGIN

  la a2, amo_data

  # AMOSWAP.W does not modify rs2
  TEST_CASE(2, a1, 5, li a1, 5; li t0, 7; sw t0, 0(a2); amoswap.w a0, a1, (a2))
  TEST_CASE(3, a0, 5, lw a0, 0(a2))

  # rd == rs2: rd gets the old memory value, memory gets old + rs2
  TEST_CASE(4, a1, 10, li t0, 10; sw t0, 0(a2); li a1, 3; amoadd.w a1, a1, (a2))
  TEST_CASE(5, a0, 13, lw a0, 0(a2))

#if __riscv_xlen == 64
  # 64-bit: AMOSWAP.D with rd == rs2 keeps the upper half
  TEST_CASE(6, a1, 0x1122334455667788, li t0, 0x1122334455667788; sd t0, 0(a2); li a1, 0x0123456789abcdef; amoswap.d a1, a1, (a2))
  TEST_CASE(7, a0, 0x0123456789abcdef, ld a0, 0(a2))
  # AMOADD.W on RV64 sign-extends the old value
  TEST_CASE(8, a0, -1, li t0, -1; sw t0, 0(a2); li a1, 1; amoadd.w a0, a1, (a2))
#endif

  # LR/SC: SC without a reservation fails, LR+SC succeeds, a second SC fails
  TEST_CASE(10, a0, 1, li a1, 9; sc.w a0, a1, (a2))
  TEST_CASE(11, a0, 0, lr.w t0, (a2); li a1, 9; sc.w a0, a1, (a2))
  TEST_CASE(12, a0, 9, lw a0, 0(a2))
  TEST_CASE(13, a0, 1, li a1, 4; sc.w a0, a1, (a2))
  # SC to a different address than the LR fails
  TEST_CASE(14, a0, 1, lr.w t0, (a2); addi a3, a2, 8; sc.w a0, a1, (a3))

  # Misaligned AMO raises a store/AMO address-misaligned exception (cause 6)
  li TESTNUM, 15
  li s1, 0
  addi a3, a2, 2
  amoadd.w a0, a1, (a3)
  li t0, CAUSE_MISALIGNED_STORE
  bne s1, t0, fail
  bne s2, a3, fail

  # Misaligned LR raises a load address-misaligned exception (cause 4)
  li TESTNUM, 16
  li s1, 0
  lr.w a0, (a3)
  li t0, CAUSE_MISALIGNED_LOAD
  bne s1, t0, fail

#if __riscv_xlen == 32
  # AMOADD.D does not exist on RV32: illegal instruction (cause 2)
  li TESTNUM, 17
  li s1, 0
  .word 0x00b6352f    # amoadd.d a0, a1, (a2)
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail
#endif

  TEST_PASSFAIL

  # Record mcause/mtval in s1/s2 and skip the trapping instruction
  .align 2
  .global mtvec_handler
mtvec_handler:
  csrr s1, mcause
  csrr s2, mtval
  csrr t0, mepc
  addi t0, t0, 4
  csrw mepc, t0
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

  .align 3
amo_data:
  .dword 0
  .dword 0

RVTEST_DATA_END
