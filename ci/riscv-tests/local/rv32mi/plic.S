# See LICENSE for license details.

#*****************************************************************************
# plic.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for the PLIC (#42), linux profile (skipped when misa has
# no S, the embedded profile). The source is the UART (source 10) in loopback
# mode with the received-data interrupt enabled: a byte written to THR raises
# the line, reading RBR lowers it.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

#define PLIC       0x0C000000
#define PRIORITY10 (PLIC + 4 * 10)
#define PENDING    (PLIC + 0x1000)
#define ENABLE0    (PLIC + 0x2000)
#define ENABLE1    (PLIC + 0x2080)
#define THRESHOLD0 (PLIC + 0x200000)
#define CLAIM0     (PLIC + 0x200004)
#define CLAIM1     (PLIC + 0x201004)
#define UART       0x10000000
#define UART_IRQ   10

# Raise the UART line: send a byte in loopback
#define UART_SEND(c) li t0, c; sb t0, 0(s0)
# Lower it: read the byte
#define UART_RECEIVE lbu t0, 0(s0)

# mip bit set (1) or clear (0)
#define EXPECT_MIP(bit, set) csrr t5, mip; li t6, bit; and t5, t5, t6; .if set; beqz t5, fail; .else; bnez t5, fail; .endif

RVTEST_CODE_BEGIN

  # embedded profile (no S-mode): no PLIC
  csrr t0, misa
  li t1, 1 << ('S' - 'A')
  and t0, t0, t1
  beqz t0, pass

  li s1, 0
  la t0, priv_handler
  csrw mtvec, t0
  li s0, UART
  li t0, 0x10                # loopback
  sb t0, 4(s0)
  li t0, 0x01                # received-data interrupt
  sb t0, 1(s0)
  li s3, PLIC

  # 2: priorities are 0 to 7
  li TESTNUM, 2
  li t1, PRIORITY10
  li t0, 0xff
  sw t0, 0(t1)
  lw t2, 0(t1)
  li t0, 7
  bne t2, t0, fail
  li t0, 1
  sw t0, 0(t1)
  li t1, ENABLE0
  li t0, 1 << UART_IRQ
  sw t0, 0(t1)
  li t1, THRESHOLD0
  sw zero, 0(t1)

  # 3: nothing pending: claim returns 0, no MEIP
  li TESTNUM, 3
  li t1, CLAIM0
  lw t2, 0(t1)
  bnez t2, fail
  EXPECT_MIP(MIP_MEIP, 0)

  # 4: a high line becomes pending and raises MEIP
  li TESTNUM, 4
  UART_SEND('A')
  li t1, PENDING
  lw t2, 0(t1)
  li t0, 1 << UART_IRQ
  bne t2, t0, fail
  EXPECT_MIP(MIP_MEIP, 1)

  # 5: the threshold masks priorities up to its value
  li TESTNUM, 5
  li t1, THRESHOLD0
  li t0, 1
  sw t0, 0(t1)
  EXPECT_MIP(MIP_MEIP, 0)
  sw zero, 0(t1)
  EXPECT_MIP(MIP_MEIP, 1)

  # 6: claim returns the source and clears pending; complete with the line low: nothing more
  li TESTNUM, 6
  li t1, CLAIM0
  lw t2, 0(t1)
  li t0, UART_IRQ
  bne t2, t0, fail
  EXPECT_MIP(MIP_MEIP, 0)
  li t1, PENDING
  lw t2, 0(t1)
  bnez t2, fail
  UART_RECEIVE
  li t1, CLAIM0
  li t0, UART_IRQ
  sw t0, 0(t1)
  EXPECT_MIP(MIP_MEIP, 0)

  # 7: completing while the line is still high makes the source pending again
  li TESTNUM, 7
  UART_SEND('B')
  li t1, CLAIM0
  lw t2, 0(t1)
  EXPECT_MIP(MIP_MEIP, 0)
  sw t2, 0(t1)               # complete, line still high
  EXPECT_MIP(MIP_MEIP, 1)
  lw t2, 0(t1)
  li t0, UART_IRQ
  bne t2, t0, fail
  UART_RECEIVE
  sw t2, 0(t1)
  EXPECT_MIP(MIP_MEIP, 0)

  # 8: the S-mode context drives SEIP
  li TESTNUM, 8
  li t1, ENABLE0
  sw zero, 0(t1)
  li t1, ENABLE1
  li t0, 1 << UART_IRQ
  sw t0, 0(t1)
  UART_SEND('C')
  EXPECT_MIP(MIP_SEIP, 1)
  EXPECT_MIP(MIP_MEIP, 0)
  li t1, CLAIM1
  lw t2, 0(t1)
  li t0, UART_IRQ
  bne t2, t0, fail
  UART_RECEIVE
  sw t2, 0(t1)
  EXPECT_MIP(MIP_SEIP, 0)
  li t1, ENABLE1
  sw zero, 0(t1)

  # 9: machine external interrupt, served by the handler (claim, read, complete)
  li TESTNUM, 9
  li t1, ENABLE0
  li t0, 1 << UART_IRQ
  sw t0, 0(t1)
  li t0, MIP_MEIP
  csrw mie, t0
  csrsi mstatus, MSTATUS_MIE
  UART_SEND('D')
  nop
  nop
  csrci mstatus, MSTATUS_MIE
  csrw mie, zero
  li t0, (1 << (__riscv_xlen - 1)) | IRQ_M_EXT
  bne s1, t0, fail
  li t0, UART_IRQ
  bne s2, t0, fail
  li t0, 'D'
  bne s4, t0, fail
  EXPECT_MIP(MIP_MEIP, 0)

  # 10: CSRRS/CSRRC on mip keep the PLIC's SEIP out of the software-writable bit
  # (OpenSBI sets and clears STIP this way while a device line may be high)
  li TESTNUM, 10
  li t1, ENABLE0
  sw zero, 0(t1)
  li t1, ENABLE1
  li t0, 1 << UART_IRQ
  sw t0, 0(t1)
  UART_SEND('E')
  EXPECT_MIP(MIP_SEIP, 1)
  li t0, MIP_STIP
  csrs mip, t0
  csrc mip, t0
  csrsi mip, 0
  li t1, CLAIM1
  lw t2, 0(t1)
  UART_RECEIVE
  sw t2, 0(t1)
  EXPECT_MIP(MIP_SEIP, 0)
  li t1, ENABLE1
  sw zero, 0(t1)

  sb zero, 1(s0)
  sb zero, 4(s0)

  TEST_PASSFAIL

  .align 2
priv_handler:
  csrr s5, mcause
  bgez s5, trap_vector       # exceptions (the environment's pass/fail ECALL)
  mv s1, s5
  li s5, CLAIM0
  lw s2, 0(s5)
  lbu s4, 0(s0)
  sw s2, 0(s5)
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
