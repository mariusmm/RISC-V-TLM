# See LICENSE for license details.

#*****************************************************************************
# csrrs_csrrc.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test: CSRRS/CSRRC/CSRRSI/CSRRCI follow the spec.
# rd == x0 still writes the CSR; rs1 == x0 (or uimm == 0) only reads it.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif
RVTEST_CODE_BEGIN

  # csrs/csrc with rd == x0 write the CSR
  TEST_CASE(2, a0, 0x5, li a1, 0x1; csrw mscratch, a1; li a1, 0x4; csrs mscratch, a1; csrr a0, mscratch)
  TEST_CASE(3, a0, 0x4, li a1, 0x1; csrc mscratch, a1; csrr a0, mscratch)
  TEST_CASE(4, a0, 0x6, csrsi mscratch, 0x2; csrr a0, mscratch)
  TEST_CASE(5, a0, 0x2, csrci mscratch, 0x4; csrr a0, mscratch)

  # rs1 == x0 / uimm == 0: read into rd, no write
  TEST_CASE(6, a0, 0x2, li a0, 0; csrrs a0, mscratch, x0)
  TEST_CASE(7, a0, 0x2, li a0, 0; csrrc a0, mscratch, x0)
  TEST_CASE(8, a0, 0x2, li a0, 0; csrrsi a0, mscratch, 0)
  TEST_CASE(9, a0, 0x2, li a0, 0; csrrci a0, mscratch, 0)
  TEST_CASE(10, a0, 0x2, csrr a0, mscratch)

  # rd gets the old value, the CSR gets the new one
  TEST_CASE(11, a0, 0x2, li a1, 0x8; csrrs a0, mscratch, a1)
  TEST_CASE(12, a0, 0xa, csrr a0, mscratch)

  TEST_PASSFAIL

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
