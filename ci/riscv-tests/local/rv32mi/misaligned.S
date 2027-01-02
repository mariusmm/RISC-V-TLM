# See LICENSE for license details.

#*****************************************************************************
# misaligned.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for misaligned loads and stores to main memory (Zicclsm, #111).
#
# M-mode, any profile:
#   - misaligned loads and stores of every width work in RAM;
#   - a misaligned access to a device (the Trace peripheral) still raises the
#     address-misaligned exception, with mtval = the address.
# S-mode, with paging (-P linux only):
#   - an access that crosses into a second page works when the two virtual pages map to
#     physical pages that are not contiguous;
#   - when the second page is not mapped, it raises the page fault of the access, with
#     mtval = the misaligned address, and a store writes nothing, not even in the first page.
#
# TVA is a window of 4 KiB pages mapped by a level-0 table:
#   page 0: page_a R W A D    page 1: page_b R W A D    page 2: page_c R W A D
#   page 3: invalid
# page_b is mapped after page_c in physical memory, so TVA + PG and TVA + 2 * PG are
# not physically contiguous with TVA.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
# define STORE_PTE sd
# define PTE_SHIFT 3
# define TVA 0x40000000
# define SATP_PAGING (SATP_MODE_SV39 << 60)
# define SUPERPAGE_SHIFT 30
# define ROOT_INDEX_MASK 0x1ff
RVTEST_RV64M
#else
# define STORE_PTE sw
# define PTE_SHIFT 2
# define TVA 0x00400000
# define SATP_PAGING (1 << 31)
# define SUPERPAGE_SHIFT 22
# define ROOT_INDEX_MASK 0x3ff
RVTEST_RV32M
#endif

#define PG 4096
#define TRACE 0x40000000

#define MAKE_PTE(reg, pa_reg, flags) \
  srli reg, pa_reg, 12;               \
  slli reg, reg, 10;                  \
  ori reg, reg, flags

#define SET_PTE(table, idx)           \
  la t2, table;                       \
  STORE_PTE t1, ((idx) << PTE_SHIFT)(t2)

# Run "insn" in S-mode and expect mcause "cause" (CAUSE_SUPERVISOR_ECALL: no fault)
#define IN_S(testnum, cause, insn...)              \
  li TESTNUM, testnum;                             \
  li t0, MSTATUS_MPP;                              \
  csrc mstatus, t0;                                \
  li t0, (MSTATUS_MPP & -MSTATUS_MPP) * PRV_S;     \
  csrs mstatus, t0;                                \
  la t0, 1f;                                       \
  csrw mepc, t0;                                   \
  li s1, 0;                                        \
  la s3, 2f;                                       \
  mret;                                            \
1:                                                 \
  insn;                                            \
  ecall;                                           \
2:                                                 \
  li t0, cause;                                    \
  bne s1, t0, fail

# Expect the byte at address reg + off to be val
#define CHECK_BYTE(reg, off, val)    \
  lbu t0, off(reg);                  \
  li t1, val;                        \
  bne t0, t1, fail

RVTEST_CODE_BEGIN

  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  # ---- M-mode: misaligned accesses to RAM ----
  la a0, buffer

  li TESTNUM, 2                   # SH / LH / LHU at an odd address
  li t2, 0x8281
  sh t2, 1(a0)
  CHECK_BYTE(a0, 1, 0x81)
  CHECK_BYTE(a0, 2, 0x82)
  lhu t0, 1(a0)
  bne t0, t2, fail
  lh t0, 1(a0)
  li t1, -0x7d7f                  # 0xffff8281 sign-extended
  bne t0, t1, fail

  li TESTNUM, 3                   # SW / LW at offsets 1, 2 and 3
  li t2, 0x94939291
  sw t2, 5(a0)
  CHECK_BYTE(a0, 5, 0x91)
  CHECK_BYTE(a0, 8, 0x94)
  lw t0, 5(a0)
  lw t1, 6(a0)
  lw t3, 7(a0)
#if __riscv_xlen == 64
  sext.w t4, t2
#else
  mv t4, t2
#endif
  bne t0, t4, fail
  srli t1, t1, 8                  # bytes 6..9: 0x92 0x93 0x94 0x00
  srli t3, t3, 8                  # bytes 7..10: 0x93 0x94 0x00 0x00
  andi t1, t1, 0xff
  andi t3, t3, 0xff
  li t4, 0x93
  bne t1, t4, fail
  li t4, 0x94
  bne t3, t4, fail

#if __riscv_xlen == 64
  li TESTNUM, 4                   # SD / LD / LWU at an offset of 3
  li t2, 0xa8a7a6a5a4a3a2a1
  sd t2, 19(a0)
  CHECK_BYTE(a0, 19, 0xa1)
  CHECK_BYTE(a0, 26, 0xa8)
  ld t0, 19(a0)
  bne t0, t2, fail
  lwu t0, 23(a0)
  li t1, 0xa8a7a6a5
  bne t0, t1, fail
#endif

  li TESTNUM, 5                   # compressed C.SW / C.LW at an offset of 2
  addi a1, a0, 34
  li a2, 0x7a6b5c4d
  .option push
  .option arch, +c
  c.sw a2, 0(a1)
  c.lw a3, 0(a1)
  .option pop
  bne a3, a2, fail
  CHECK_BYTE(a0, 34, 0x4d)

  # ---- M-mode: a misaligned access to a device still traps ----
  li TESTNUM, 6
  li s1, 0
  la s3, 1f
  li t6, TRACE + 1
  lw a1, 0(t6)
  j fail
1:
  li t0, CAUSE_MISALIGNED_LOAD
  bne s1, t0, fail
  li t0, TRACE + 1
  bne s2, t0, fail

  # ---- S-mode with paging (-P linux only) ----
  li TESTNUM, 7
  csrr t0, misa
  li t1, (1 << 18)                # S
  and t0, t0, t1
  beqz t0, pass

  la t0, _start
  srli t3, t0, SUPERPAGE_SHIFT
  slli t0, t3, SUPERPAGE_SHIFT
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_X | PTE_A | PTE_D)
  andi t3, t3, ROOT_INDEX_MASK
  slli t3, t3, PTE_SHIFT
  la t2, root_table
  add t2, t2, t3
  STORE_PTE t1, 0(t2)
#if __riscv_xlen == 64
  la t0, mid_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(root_table, 1)
  la t0, leaf_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(mid_table, 0)
#else
  la t0, leaf_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(root_table, 1)
#endif
  la t0, page_a
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 0)
  la t0, page_b
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 1)
  la t0, page_c
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 2)

  la t0, root_table
  srli t0, t0, 12
  li t1, SATP_PAGING
  or t0, t0, t1
  csrw satp, t0
  sfence.vma

  # A store across pages 0 and 1 (physically apart) writes both; a load reads it back
  li a1, 0x44332211
  IN_S(8, CAUSE_SUPERVISOR_ECALL, li t6, TVA + PG - 2; sw a1, 0(t6); lw a2, 0(t6))
  bne a2, a1, fail
  la t5, page_c                   # the end of page_a, which page_c follows
  CHECK_BYTE(t5, -2, 0x11)
  CHECK_BYTE(t5, -1, 0x22)
  la t5, page_b
  CHECK_BYTE(t5, 0, 0x33)
  CHECK_BYTE(t5, 1, 0x44)

  # Page 3 is not mapped: a store across pages 2 and 3 faults and writes nothing
  IN_S(9, CAUSE_STORE_PAGE_FAULT, li t6, TVA + 3 * PG - 2; sw a1, 0(t6))
  li t0, TVA + 3 * PG - 2
  bne s2, t0, fail
  la t5, page_b                   # the end of page_c, which page_b follows
  CHECK_BYTE(t5, -2, 0)
  CHECK_BYTE(t5, -1, 0)
  IN_S(10, CAUSE_LOAD_PAGE_FAULT, li t6, TVA + 3 * PG - 1; lh a2, 0(t6))
  li t0, TVA + 3 * PG - 1
  bne s2, t0, fail

#if __riscv_xlen == 64
  # An 8-byte store whose two 4-byte halves are in different pages writes nothing
  li a1, 0x1122334455667788
  IN_S(11, CAUSE_STORE_PAGE_FAULT, li t6, TVA + 3 * PG - 4; sd a1, 0(t6))
  li t0, TVA + 3 * PG - 4
  bne s2, t0, fail
  la t5, page_b
  CHECK_BYTE(t5, -4, 0)
  CHECK_BYTE(t5, -3, 0)
  # ... and across pages 0 and 1 it works
  IN_S(12, CAUSE_SUPERVISOR_ECALL, li t6, TVA + PG - 3; sd a1, 0(t6); ld a2, 0(t6))
  bne a2, a1, fail
#endif

  csrw satp, zero
  TEST_PASSFAIL

  # Expected trap: record mcause in s1 and mtval in s2, continue in M-mode at s3.
  .align 2
priv_handler:
  beqz s3, trap_vector
  csrr s1, mcause
  csrr s2, mtval
  li t0, MSTATUS_MPP
  csrs mstatus, t0
  csrw mepc, s3
  li s3, 0
  mret

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

  .align 3
buffer:     .skip 64

  .align 12
root_table: .skip PG
mid_table:  .skip PG
leaf_table: .skip PG
page_a:     .skip PG
page_c:     .skip PG
page_b:     .skip PG

RVTEST_DATA_END
