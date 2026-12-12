# See LICENSE for license details.

#*****************************************************************************
# access_fault.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for access faults (#37): loads, stores, AMOs and
# instruction fetches at a physical address with nothing on the bus raise
# access faults (5, 7, 1) with mtval = the address.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

# Unmapped in both profiles: outside the RAM and the devices
#define HOLE 0x20000000

# Run "insn" and expect mcause "cause" with mtval = HOLE
#define EXPECT_FAULT(testnum, cause, insn...)  \
  li TESTNUM, testnum;                         \
  li s1, 0;                                    \
  li s2, 0;                                    \
  la s3, 1f;                                   \
  li t5, HOLE;                                 \
  insn;                                        \
  j fail;                                      \
1:                                             \
  li t0, cause;                                \
  bne s1, t0, fail;                            \
  li t0, HOLE;                                 \
  bne s2, t0, fail

RVTEST_CODE_BEGIN

  # Own trap handler: s3 = expected return point (0: none); mcause -> s1, mtval -> s2
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  EXPECT_FAULT(2, CAUSE_LOAD_ACCESS, lw a0, 0(t5))
  EXPECT_FAULT(3, CAUSE_STORE_ACCESS, sw a0, 0(t5))
  EXPECT_FAULT(4, CAUSE_STORE_ACCESS, amoadd.w a0, a1, (t5))
  EXPECT_FAULT(5, CAUSE_FETCH_ACCESS, jalr t5)

  # The destination register of a faulting load is not written
  li TESTNUM, 6
  li a0, 1234
  li s1, 0
  la s3, 1f
  li t5, HOLE
  lw a0, 0(t5)
  j fail
1:
  li t0, 1234
  bne a0, t0, fail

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
