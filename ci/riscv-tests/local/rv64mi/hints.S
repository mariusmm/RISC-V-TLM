# See LICENSE for license details.

#*****************************************************************************
# hints.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for RVA20/RVA22 hint and property extensions (#116):
#   - Zihintpause: PAUSE is a hint. Followed by ECALL in M-mode it does not end the
#     simulation, as the FENCE; ECALL end-of-test convention does.
#   - Zihpm: mhpmcounter3 and hpmcounter3 read zero, also after a write.
#   - Sstvala: an illegal 16-bit instruction writes its 16 bits, zero-extended, to mtval.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

RVTEST_CODE_BEGIN

  # s3: expected return point (0: none); the handler puts mcause in s1, mtval in s2
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  # PAUSE then ECALL: an environment call from M-mode, not the end of the simulation
  li TESTNUM, 2
  li s1, 0
  la s3, 1f
  .word 0x0100000f               # pause (fence w, 0)
  ecall
  j fail
1:
  li t0, CAUSE_MACHINE_ECALL
  bne s1, t0, fail

  # HPM counters are read-only zero
  li TESTNUM, 3
  li t0, 12345
  csrw mhpmcounter3, t0
  csrr t1, mhpmcounter3
  bnez t1, fail
  csrr t1, hpmcounter3
  bnez t1, fail

  # A reserved C.ADDI4SPN (immediate 0): mtval = the 16-bit instruction
  li TESTNUM, 4
  li s1, 0
  la s3, 1f
  .option push
  .option arch, +c
  .half 0x0004
  c.nop
  .option pop
  j fail
1:
  li t0, CAUSE_ILLEGAL_INSTRUCTION
  bne s1, t0, fail
  li t0, 0x0004
  bne s2, t0, fail

  TEST_PASSFAIL

  .align 2
priv_handler:
  beqz s3, trap_vector
  csrr s1, mcause
  csrr s2, mtval
  csrw mepc, s3
  li s3, 0
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
