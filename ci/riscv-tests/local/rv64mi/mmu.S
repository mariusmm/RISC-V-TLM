# See LICENSE for license details.

#*****************************************************************************
# mmu.S
#-----------------------------------------------------------------------------
#
# RISCV_TLM local test for virtual memory (#36): Sv39 on RV64, Sv32 on RV32.
# Runs only with S-mode (-P linux); passes at once without it.
#
# The gigapage (RV64) or megapage (RV32) that holds the test code and data
# is identity-mapped, so the code runs at the same address in S-mode. TVA is a test window of
# 4 KiB pages, mapped by a level-0 table:
#   page 0: page_a  R W A D            page 4: page_a  X A (execute only)
#   page 1: page_a  R A (read only)    page 5: page_c  R W (A = D = 0)
#   page 2: invalid                    page 6: xcode   X A
#   page 3: page_a  R W U A D          page 7: xcode   X U A
#   page 8: xcode   X (A = 0)
# A superpage with a misaligned PPN is mapped at MISALIGNED_VA.
#

#include "riscv_test.h"
#include "test_macros.h"

#if __riscv_xlen == 64
# define STORE_PTE sd
# define LOAD_PTE ld
# define PTE_SHIFT 3
# define TVA 0x40000000
# define MISALIGNED_VA 0xC0000000
# define SATP_PAGING (SATP_MODE_SV39 << 60)
# define SUPERPAGE_SHIFT 30
# define ROOT_INDEX_MASK 0x1ff
RVTEST_RV64M
#else
# define STORE_PTE sw
# define LOAD_PTE lw
# define PTE_SHIFT 2
# define TVA 0x00400000
# define MISALIGNED_VA 0x00800000
# define SATP_PAGING (1 << 31)
# define SUPERPAGE_SHIFT 22
# define ROOT_INDEX_MASK 0x3ff
RVTEST_RV32M
#endif

#define PG 4096

# reg <- PTE for physical address pa_reg with flags
#define MAKE_PTE(reg, pa_reg, flags) \
  srli reg, pa_reg, 12;               \
  slli reg, reg, 10;                  \
  ori reg, reg, flags

# Store PTE t1 at index idx of table (label)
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

RVTEST_CODE_BEGIN

  # Own trap handler: the environment's one ends the test on any ECALL.
  # s3: expected return point (0: none); the handler puts mcause in s1, mtval in s2.
  li s3, 0
  la t0, priv_handler
  csrw mtvec, t0

  li TESTNUM, 2
  csrr t0, misa
  li t1, (1 << 18)                # S
  and t0, t0, t1
  beqz t0, pass

  # ---- page tables ----
  # Identity map of the gigapage/megapage that holds the code: R W X A D
  la t0, _start
  srli t3, t0, SUPERPAGE_SHIFT
  slli t0, t3, SUPERPAGE_SHIFT
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_X | PTE_A | PTE_D)
  andi t3, t3, ROOT_INDEX_MASK
  slli t3, t3, PTE_SHIFT
  la t2, root_table
  add t2, t2, t3
  STORE_PTE t1, 0(t2)
  # Misaligned superpage (PPN low bit set)
  li t0, PG
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(root_table, (MISALIGNED_VA >> SUPERPAGE_SHIFT))
#if __riscv_xlen == 64
  # TVA: root[1] -> mid_table[0] -> leaf_table
  la t0, mid_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(root_table, 1)
  la t0, leaf_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(mid_table, 0)
#else
  # TVA: root[1] -> leaf_table
  la t0, leaf_table
  MAKE_PTE(t1, t0, PTE_V)
  SET_PTE(root_table, 1)
#endif

  la t0, page_a
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 0)
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_A)
  SET_PTE(leaf_table, 1)
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_U | PTE_A | PTE_D)
  SET_PTE(leaf_table, 3)
  MAKE_PTE(t1, t0, PTE_V | PTE_X | PTE_A)
  SET_PTE(leaf_table, 4)
  la t0, page_c
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W)
  SET_PTE(leaf_table, 5)
  la t0, xcode
  MAKE_PTE(t1, t0, PTE_V | PTE_X | PTE_A)
  SET_PTE(leaf_table, 6)
  MAKE_PTE(t1, t0, PTE_V | PTE_X | PTE_U | PTE_A)
  SET_PTE(leaf_table, 7)
  MAKE_PTE(t1, t0, PTE_V | PTE_X)
  SET_PTE(leaf_table, 8)

  li t0, 0x1234
  la t1, page_a
  sw t0, 0(t1)

  # ---- paging on ----
  la t0, root_table
  srli t0, t0, 12
  li t1, SATP_PAGING
  or t0, t0, t1
  csrw satp, t0
  li TESTNUM, 3
  csrr t1, satp
  bne t0, t1, fail                # the mode is supported
  sfence.vma

  li t5, TVA

  # Load and store through a mapped page
  IN_S(4, CAUSE_SUPERVISOR_ECALL, lw a0, 0(t5))
  li t0, 0x1234
  bne a0, t0, fail
  IN_S(5, CAUSE_SUPERVISOR_ECALL, li a1, 0x5678; sw a1, 4(t5))
  la t0, page_a
  lw t1, 4(t0)
  li t0, 0x5678
  bne t1, t0, fail

  # Store to a read-only page: store page fault, mtval = virtual address
  IN_S(6, CAUSE_STORE_PAGE_FAULT, li t6, TVA + PG; sw a1, 8(t6))
  li t0, TVA + PG + 8
  bne s2, t0, fail
  # Load from an invalid page: load page fault
  IN_S(7, CAUSE_LOAD_PAGE_FAULT, li t6, TVA + 2 * PG; lw a0, 0(t6))
  li t0, TVA + 2 * PG
  bne s2, t0, fail

  # User page from S-mode: faults without SUM, works with it
  IN_S(8, CAUSE_LOAD_PAGE_FAULT, li t6, TVA + 3 * PG; lw a0, 0(t6))
  li t0, MSTATUS_SUM
  csrs mstatus, t0
  IN_S(9, CAUSE_SUPERVISOR_ECALL, li t6, TVA + 3 * PG; lw a0, 0(t6))
  li t0, MSTATUS_SUM
  csrc mstatus, t0

  # Execute-only page: load faults without MXR, works with it
  IN_S(10, CAUSE_LOAD_PAGE_FAULT, li t6, TVA + 4 * PG; lw a0, 0(t6))
  li t0, MSTATUS_MXR
  csrs mstatus, t0
  IN_S(11, CAUSE_SUPERVISOR_ECALL, li t6, TVA + 4 * PG; lw a0, 0(t6))
  li t0, 0x1234
  bne a0, t0, fail
  li t0, MSTATUS_MXR
  csrc mstatus, t0

  # Svade: the MMU does not set A or D, it raises a page fault and leaves the PTE alone.
  # Page 5 has A = D = 0: a store and a load fault, mtval = the virtual address
  IN_S(12, CAUSE_STORE_PAGE_FAULT, li t6, TVA + 5 * PG; sw a1, 0(t6))
  li t0, TVA + 5 * PG
  bne s2, t0, fail
  IN_S(20, CAUSE_LOAD_PAGE_FAULT, li t6, TVA + 5 * PG; lw a0, 0(t6))
  li t0, TVA + 5 * PG
  bne s2, t0, fail
  li TESTNUM, 21
  la t0, leaf_table
  LOAD_PTE t1, (5 << PTE_SHIFT)(t0)
  andi t1, t1, PTE_A | PTE_D
  bnez t1, fail                   # the PTE is unchanged
  # With A = 1 and D = 0: a load works, a store still faults (also after the load filled the TLB)
  la t0, page_c
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A)
  SET_PTE(leaf_table, 5)
  sfence.vma
  IN_S(22, CAUSE_SUPERVISOR_ECALL, li t6, TVA + 5 * PG; lw a0, 0(t6))
  IN_S(23, CAUSE_STORE_PAGE_FAULT, li t6, TVA + 5 * PG; sw a1, 0(t6))
  # With A = D = 1 (as software sets them) the store works
  la t0, page_c
  MAKE_PTE(t1, t0, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 5)
  sfence.vma
  IN_S(24, CAUSE_SUPERVISOR_ECALL, li t6, TVA + 5 * PG; sw a1, 0(t6))
  la t0, page_c
  lw t1, 0(t0)
  bne t1, a1, fail
  # A fetch through a PTE with A = 0: instruction page fault
  IN_S(25, CAUSE_FETCH_PAGE_FAULT, li t6, TVA + 8 * PG; jalr t6)
  li t0, TVA + 8 * PG
  bne s2, t0, fail

  # Execute from a mapped page
  li a0, 0
  IN_S(13, CAUSE_SUPERVISOR_ECALL, li t6, TVA + 6 * PG; jalr t6)
  li t0, 42
  bne a0, t0, fail
  # S-mode cannot execute a user page: instruction page fault
  IN_S(14, CAUSE_FETCH_PAGE_FAULT, li t6, TVA + 7 * PG; jalr t6)
  li t0, TVA + 7 * PG
  bne s2, t0, fail

  # Superpage with a misaligned PPN: page fault
  IN_S(15, CAUSE_LOAD_PAGE_FAULT, li t6, MISALIGNED_VA; lw a0, 0(t6))

#if __riscv_xlen == 64
  # Non-canonical address (bit 39 != bit 38): page fault
  IN_S(16, CAUSE_LOAD_PAGE_FAULT, li t6, 0x8000000000; lw a0, 0(t6))
#endif

  # M-mode loads with MPRV = 1 and MPP = S are translated
  li TESTNUM, 17
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  li t0, ((MSTATUS_MPP & -MSTATUS_MPP) * PRV_S) | MSTATUS_MPRV
  csrs mstatus, t0
  lw a0, 0(t5)                    # translated: page_a
  li t0, MSTATUS_MPRV
  csrc mstatus, t0
  li t0, 0x1234
  bne a0, t0, fail
  li t0, MSTATUS_MPP
  csrs mstatus, t0
  # ... and fault like S-mode accesses
  li TESTNUM, 18
  li t0, MSTATUS_MPP
  csrc mstatus, t0
  li t0, ((MSTATUS_MPP & -MSTATUS_MPP) * PRV_S) | MSTATUS_MPRV
  csrs mstatus, t0
  li s1, 0
  la s3, 1f
  li t6, TVA + 2 * PG; lw a0, 0(t6)
  j fail
1:
  li t0, MSTATUS_MPRV
  csrc mstatus, t0
  li t0, CAUSE_LOAD_PAGE_FAULT
  bne s1, t0, fail

  # A changed mapping is seen after SFENCE.VMA
  li t0, 0x9abc
  la t1, page_b
  sw t0, 0(t1)
  MAKE_PTE(t1, t1, PTE_V | PTE_R | PTE_W | PTE_A | PTE_D)
  SET_PTE(leaf_table, 0)
  IN_S(19, CAUSE_SUPERVISOR_ECALL, sfence.vma; lw a0, 0(t5))
  li t0, 0x9abc
  bne a0, t0, fail

  csrw satp, zero
  TEST_PASSFAIL

  # Expected trap: record mcause in s1 and mtval in s2, continue in M-mode at s3.
  # Otherwise (pass/fail ECALL) use the environment's handler.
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

  # Code executed through the test window
  .align 12
xcode:
  li a0, 42
  ecall

RVTEST_CODE_END

  .data
RVTEST_DATA_BEGIN

  TEST_DATA

  .align 12
root_table: .skip PG
mid_table:  .skip PG
leaf_table: .skip PG
page_a:     .skip PG
page_b:     .skip PG
page_c:     .skip PG

RVTEST_DATA_END
