# See LICENSE for license details.

#*****************************************************************************
# legacy_timer.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for the legacy Timer of the embedded profile (skipped
# when misa has S, the linux profile, which has the CLINT instead):
#   - an mtimecmp already in the past raises the interrupt at once;
#   - the interrupt comes when mtime reaches mtimecmp, whatever time passed
#     since the program last read mtime;
#   - a new mtimecmp replaces a pending one.
# mtime and mtimecmp count nanoseconds; the 32-bit halves are written low
# first, and the write of the high half arms the timer.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
RVTEST_RV64M
#else
RVTEST_RV32M
#endif

#define MTIME_LO     0x40004000
#define MTIMECMP_LO  0x40004008
#define MTIMECMP_HI  0x4000400C

#define READ_MTIME(reg, tmp)    li tmp, MTIME_LO; lw reg, 0(tmp)
#define SET_MTIMECMP(reg, tmp)  li tmp, MTIMECMP_LO; sw reg, 0(tmp); sw zero, 4(tmp)

# Wait for the interrupt (s1 != 0) for at most n loop iterations, else fail
#define WAIT_IRQ(n)                 \
  li a5, n;                         \
1:bnez s1, 2f;                      \
  addi a5, a5, -1;                  \
  bnez a5, 1b;                      \
  j fail;                           \
2:

RVTEST_CODE_BEGIN

  # linux profile (S-mode present): no legacy Timer
  csrr t0, misa
  li t1, 1 << ('S' - 'A')
  and t0, t0, t1
  bnez t0, pass

  # Own trap handler: an interrupt sets s1 = mcause and s2 = mtime at entry
  la t0, irq_handler
  csrw mtvec, t0
  li t0, 0x80                # mie.MTIE
  csrs mie, t0
  csrsi mstatus, 0x8         # mstatus.MIE

  # 2: mtimecmp in the past: interrupt at once
  li TESTNUM, 2
  li s1, 0
  READ_MTIME(a0, t0)
  addi a0, a0, -1
  SET_MTIMECMP(a0, t0)
  WAIT_IRQ(100)
  li t1, 1                   # mcause: interrupt bit | 7 (machine timer)
  slli t1, t1, __riscv_xlen - 1
  addi t1, t1, 7
  bne s1, t1, fail

  # 3: the interrupt comes at mtimecmp, not mtimecmp minus the last mtime read after the write
  #    (mtime read, 40 us without reading it, mtimecmp = that read + 60 us)
  li TESTNUM, 3
  li s1, 0
  READ_MTIME(a0, t0)
  li a1, 2000
3:addi a1, a1, -1
  bnez a1, 3b
  li t1, 60000
  add a2, a0, t1             # a2 = mtimecmp
  SET_MTIMECMP(a2, t0)
  WAIT_IRQ(100000)
  bltu s2, a2, fail          # not before mtimecmp
  sub t1, s2, a2
  li t2, 2000
  bgeu t1, t2, fail          # and less than 2 us after it

  # 4: a new mtimecmp replaces the pending one
  li TESTNUM, 4
  li s1, 0
  READ_MTIME(a0, t0)
  li t1, 5000
  add a1, a0, t1
  SET_MTIMECMP(a1, t0)       # 5 us ahead
  li t1, 50000
  add a2, a0, t1
  SET_MTIMECMP(a2, t0)       # replaced: 50 us ahead
  WAIT_IRQ(100000)
  bltu s2, a2, fail          # not at the first mtimecmp

  TEST_PASSFAIL

  .align 2
irq_handler:
  csrr t5, mcause
  bgez t5, trap_vector       # exceptions (the environment's pass/fail ECALL)
  READ_MTIME(s2, t6)
  mv s1, t5
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

RVTEST_DATA_END
