# See LICENSE for license details.

#*****************************************************************************
# clint.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for the CLINT (#39), linux profile (skipped when misa
# has no S, the embedded profile):
#   - mtime counts, and the time CSR reads the same counter;
#   - mip.MTIP is a level: set while mtime >= mtimecmp, cleared by a new mtimecmp;
#   - the machine timer interrupt arrives when mtime reaches mtimecmp;
#   - msip drives mip.MSIP and the machine software interrupt;
#   - 32-bit accesses to the 64-bit registers;
#   - WFI (#44) stops fetching until the timer interrupt is pending, even with
#     mstatus.MIE = 0 (then no trap), and is a no-op when mie = 0.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

#define CLINT     0x02000000
#define MSIP      (CLINT + 0x0)
#define MTIMECMP  (CLINT + 0x4000)
#define MTIME     (CLINT + 0xBFF8)

# mtimecmp = reg (RV32: high half first set to all ones so no early match)
#if __riscv_xlen == 64
#define SET_MTIMECMP(reg, tmp) li tmp, MTIMECMP; sd reg, 0(tmp)
#define READ_MTIME(reg, tmp)   li tmp, MTIME; ld reg, 0(tmp)
#define SET_MTIMECMP_MAX(tmp1, tmp2) li tmp1, -1; li tmp2, MTIMECMP; sd tmp1, 0(tmp2)
#else
#define SET_MTIMECMP(reg, tmp) li tmp, MTIMECMP; sw reg, 0(tmp); sw zero, 4(tmp)
#define READ_MTIME(reg, tmp)   li tmp, MTIME; lw reg, 0(tmp)
#define SET_MTIMECMP_MAX(tmp1, tmp2) li tmp1, -1; li tmp2, MTIMECMP; sw tmp1, 4(tmp2); sw tmp1, 0(tmp2)
#endif

RVTEST_CODE_BEGIN

  # embedded profile (no S-mode): no CLINT
  csrr t0, misa
  li t1, 1 << ('S' - 'A')
  and t0, t0, t1
  beqz t0, pass

  # Own trap handler: interrupts -> s1 = mcause, the source is silenced; exceptions -> environment
  li s1, 0
  la t0, priv_handler
  csrw mtvec, t0
  SET_MTIMECMP_MAX(t0, t1)

  # 2: mtime counts
  li TESTNUM, 2
  READ_MTIME(a0, t0)
  li t1, 100
1:addi t1, t1, -1
  bnez t1, 1b
  READ_MTIME(a1, t0)
  bleu a1, a0, fail

  # 3: the time CSR reads the same counter (a few ticks apart at most)
  li TESTNUM, 3
  READ_MTIME(a0, t0)
  rdtime a1
  sub a2, a1, a0
  bltz a2, fail
  li t1, 4
  bgtu a2, t1, fail

  # 4: mtimecmp = max: MTIP clear
  li TESTNUM, 4
  csrr t0, mip
  andi t0, t0, MIP_MTIP
  bnez t0, fail

  # 5: mtimecmp = 0: MTIP set at once (level), no interrupt with MIE = 0
  li TESTNUM, 5
  SET_MTIMECMP(zero, t1)
  csrr t0, mip
  andi t0, t0, MIP_MTIP
  beqz t0, fail

  # 6: a new mtimecmp in the future clears MTIP
  li TESTNUM, 6
  SET_MTIMECMP_MAX(t0, t1)
  csrr t0, mip
  andi t0, t0, MIP_MTIP
  bnez t0, fail

  # 7: the timer interrupt arrives when mtime reaches mtimecmp, not before
  li TESTNUM, 7
  READ_MTIME(a0, t0)
  addi a0, a0, 20
  SET_MTIMECMP(a0, t1)
  li t0, MIP_MTIP
  csrw mie, t0
  csrsi mstatus, MSTATUS_MIE
  li t1, 10000
1:bnez s1, 2f
  addi t1, t1, -1
  bnez t1, 1b
  j fail
2:csrci mstatus, MSTATUS_MIE
  csrw mie, zero
  li t0, (1 << (__riscv_xlen - 1)) | IRQ_M_TIMER
  bne s1, t0, fail
  bltu s6, a0, fail          # mtime seen by the handler >= mtimecmp

  # 8: msip sets and clears MSIP
  li TESTNUM, 8
  li t1, MSIP
  li t0, 1
  sw t0, 0(t1)
  lw t2, 0(t1)
  bne t2, t0, fail
  csrr t0, mip
  andi t0, t0, MIP_MSIP
  beqz t0, fail
  sw zero, 0(t1)
  csrr t0, mip
  andi t0, t0, MIP_MSIP
  bnez t0, fail

  # 9: software interrupt
  li TESTNUM, 9
  li s1, 0
  li t0, MIP_MSIP
  csrw mie, t0
  csrsi mstatus, MSTATUS_MIE
  li t1, MSIP
  li t0, 1
  sw t0, 0(t1)
  nop
  nop
  csrci mstatus, MSTATUS_MIE
  csrw mie, zero
  li t0, (1 << (__riscv_xlen - 1)) | IRQ_M_SOFT
  bne s1, t0, fail

  # 10: 32-bit halves of mtimecmp
  li TESTNUM, 10
  li t1, MTIMECMP
  li t0, 0x12345678
  sw t0, 0(t1)
  li t0, 0x0000abcd
  sw t0, 4(t1)
  lw t2, 0(t1)
  li t0, 0x12345678
  bne t2, t0, fail
  lw t2, 4(t1)
  li t0, 0x0000abcd
  bne t2, t0, fail
  SET_MTIMECMP_MAX(t0, t1)

  # 11: WFI waits until mtime reaches mtimecmp (1 ms ahead: 100000 instructions if it
  # did not wait), with mstatus.MIE = 0: it ends on mip & mie, and no trap is taken
  li TESTNUM, 11
  li s1, 0
  READ_MTIME(a0, t0)
  li t0, 10000
  add a0, a0, t0
  SET_MTIMECMP(a0, t1)
  li t0, MIP_MTIP
  csrw mie, t0
  csrr a2, minstret
  wfi
  csrr a3, minstret
  READ_MTIME(a1, t0)
  csrw mie, zero
  bnez s1, fail
  bltu a1, a0, fail          # mtime >= mtimecmp
  csrr t0, mip
  andi t0, t0, MIP_MTIP
  beqz t0, fail
  sub a3, a3, a2
  li t0, 100
  bgeu a3, t0, fail          # a few instructions, not a busy loop
  SET_MTIMECMP_MAX(t0, t1)

  # 12: with every interrupt disabled in mie, WFI is a no-op (nothing could end it)
  li TESTNUM, 12
  wfi

  TEST_PASSFAIL

  .align 2
priv_handler:
  csrr s4, mcause
  bgez s4, trap_vector       # exceptions (the environment's pass/fail ECALL)
  mv s1, s4
  READ_MTIME(s6, s5)
  li s5, MSIP
  sw zero, 0(s5)
  SET_MTIMECMP_MAX(s4, s5)
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
