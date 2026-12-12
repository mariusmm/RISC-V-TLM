# See LICENSE for license details.

#*****************************************************************************
# csr64.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test: 64-bit values round-trip through writable M-mode CSRs
# and misa reports MXL = 2 (#31).
#

#include "riscv_test.h"
#include "test_macros.h"

RVTEST_RV64M
RVTEST_CODE_BEGIN

  # misa.MXL (bits 63:62) is 2 on RV64
  TEST_CASE(2, a0, 0x2, csrr a0, misa; srli a0, a0, 62)

  # Upper 32 bits survive a write/read
  TEST_CASE(3, a0, 0x123456789abcdef0, li a1, 0x123456789abcdef0; csrw mscratch, a1; csrr a0, mscratch)
  TEST_CASE(4, a0, 0xfedcba9876543210, li a1, 0xfedcba9876543210; csrw mscratch, a1; csrr a0, mscratch)
  TEST_CASE(5, a0, 0x8000000000000004, li a1, 0x8000000000000004; csrw mepc, a1; csrr a0, mepc)
  TEST_CASE(6, a0, 0xffffffff00000000, li a1, 0xffffffff00000000; csrw mtval, a1; csrr a0, mtval)

  # CSRRS/CSRRC on the upper half
  TEST_CASE(7, a0, 0x0000000100000001, li a1, 1; csrw mscratch, a1; li a1, 0x100000000; csrs mscratch, a1; csrr a0, mscratch)
  TEST_CASE(8, a0, 0x0000000000000001, li a1, 0x100000000; csrc mscratch, a1; csrr a0, mscratch)

  TEST_PASSFAIL

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
