# See LICENSE for license details.

#*****************************************************************************
# uart.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for the NS16550A UART (#40), linux profile (skipped when
# misa has no S, the embedded profile). Uses loopback mode, so nothing is
# printed and stdin is not read.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

#define UART 0x10000000
#define RBR 0
#define THR 0
#define DLL 0
#define IER 1
#define DLM 1
#define IIR 2
#define FCR 2
#define LCR 3
#define MCR 4
#define LSR 5
#define MSR 6
#define SCR 7

# Check that register "reg" (masked) reads "value"
#define EXPECT_REG(reg, mask, value)  \
  lbu t1, reg(s0);                    \
  andi t1, t1, mask;                  \
  li t2, value;                       \
  bne t1, t2, fail

RVTEST_CODE_BEGIN

  # embedded profile (no S-mode): no UART
  csrr t0, misa
  li t1, 1 << ('S' - 'A')
  and t0, t0, t1
  beqz t0, pass

  li s0, UART

  # 2: scratch register
  li TESTNUM, 2
  li t0, 0x5a
  sb t0, SCR(s0)
  EXPECT_REG(SCR, 0xff, 0x5a)

  # 3: after reset the transmitter is empty and there is no received data
  li TESTNUM, 3
  EXPECT_REG(LSR, 0xff, 0x60)
  EXPECT_REG(IIR, 0x0f, 0x01)

  # 4: divisor latch (LCR.DLAB)
  li TESTNUM, 4
  li t0, 0x83
  sb t0, LCR(s0)
  li t0, 0x12
  sb t0, DLL(s0)
  li t0, 0x34
  sb t0, DLM(s0)
  EXPECT_REG(DLL, 0xff, 0x12)
  EXPECT_REG(DLM, 0xff, 0x34)
  li t0, 0x03
  sb t0, LCR(s0)
  EXPECT_REG(LCR, 0xff, 0x03)
  EXPECT_REG(IER, 0xff, 0x00)

  # 5: loopback: a transmitted byte is received
  li TESTNUM, 5
  li t0, 0x10
  sb t0, MCR(s0)
  li t0, 'A'
  sb t0, THR(s0)
  EXPECT_REG(LSR, 0x01, 0x01)
  EXPECT_REG(RBR, 0xff, 'A')
  EXPECT_REG(LSR, 0x01, 0x00)

  # 6: received-data interrupt, cleared by reading RBR
  li TESTNUM, 6
  li t0, 0x01
  sb t0, IER(s0)
  EXPECT_REG(IIR, 0x0f, 0x01)
  li t0, 'B'
  sb t0, THR(s0)
  EXPECT_REG(IIR, 0x0f, 0x04)
  EXPECT_REG(RBR, 0xff, 'B')
  EXPECT_REG(IIR, 0x0f, 0x01)

  # 7: transmitter-empty interrupt: raised when enabled, cleared by reading IIR, raised by a write
  li TESTNUM, 7
  li t0, 0x02
  sb t0, IER(s0)
  EXPECT_REG(IIR, 0x0f, 0x02)
  EXPECT_REG(IIR, 0x0f, 0x01)
  li t0, 'C'
  sb t0, THR(s0)
  EXPECT_REG(IIR, 0x0f, 0x02)
  EXPECT_REG(RBR, 0xff, 'C')

  # 8: FIFO enabled: IIR bits 7:6 set; FCR can clear the receive FIFO
  li TESTNUM, 8
  sb zero, IER(s0)
  li t0, 0x01
  sb t0, FCR(s0)
  EXPECT_REG(IIR, 0xc0, 0xc0)
  li t0, 'D'
  sb t0, THR(s0)
  li t0, 0x03
  sb t0, FCR(s0)
  EXPECT_REG(LSR, 0x01, 0x00)

  # 9: modem status in loopback: CTS = RTS, DSR = DTR
  li TESTNUM, 9
  li t0, 0x13
  sb t0, MCR(s0)
  EXPECT_REG(MSR, 0xf0, 0x30)

  sb zero, MCR(s0)
  sb zero, IER(s0)
  sb zero, FCR(s0)

  TEST_PASSFAIL

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
