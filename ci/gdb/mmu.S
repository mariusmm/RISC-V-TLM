/*
 * GDB server test (linux profile): S-mode with paging on. The code is identity mapped and
 * the virtual address 0x40000000 maps a page that holds 0x12345678 (physical 0x80400000).
 * Sv32 on RV32 (two megapages), Sv39 on RV64 (a gigapage and a megapage).
 */
#if __riscv_xlen == 64
#define STORE_PTE sd
#define PTE_SIZE 8
#else
#define STORE_PTE sw
#define PTE_SIZE 4
#endif

#define PTE_V (1 << 0)
#define PTE_R (1 << 1)
#define PTE_W (1 << 2)
#define PTE_X (1 << 3)
#define PTE_A (1 << 6)
#define PTE_D (1 << 7)

.section .text.init
.globl _start
_start:
    /* The value the debugger reads through the MMU */
    li t0, 0x80400000
    li t1, 0x12345678
    sw t1, 0(t0)

    la t2, root_table
#if __riscv_xlen == 64
    /* root[2]: gigapage 0x80000000 (code and data, identity) */
    li t0, ((0x80000000 >> 12) << 10) | PTE_V | PTE_R | PTE_W | PTE_X | PTE_A | PTE_D
    STORE_PTE t0, (2 * PTE_SIZE)(t2)
    /* root[1] -> mid_table; mid_table[0]: megapage 0x40000000 -> 0x80400000 */
    la t3, mid_table
    srli t0, t3, 12
    slli t0, t0, 10
    ori t0, t0, PTE_V
    STORE_PTE t0, (1 * PTE_SIZE)(t2)
    li t0, ((0x80400000 >> 12) << 10) | PTE_V | PTE_R | PTE_W | PTE_A | PTE_D
    STORE_PTE t0, 0(t3)
    /* satp: Sv39 */
    srli t0, t2, 12
    li t1, 8
    slli t1, t1, 60
    or t0, t0, t1
#else
    /* root[0x200]: megapage 0x80000000 (identity); root[0x100]: 0x40000000 -> 0x80400000 */
    li t0, ((0x80000000 >> 12) << 10) | PTE_V | PTE_R | PTE_W | PTE_X | PTE_A | PTE_D
    li t1, 0x200 * PTE_SIZE
    add t1, t1, t2
    STORE_PTE t0, 0(t1)
    li t0, ((0x80400000 >> 12) << 10) | PTE_V | PTE_R | PTE_W | PTE_A | PTE_D
    li t1, 0x100 * PTE_SIZE
    add t1, t1, t2
    STORE_PTE t0, 0(t1)
    /* satp: Sv32 */
    srli t0, t2, 12
    li t1, 1
    slli t1, t1, 31
    or t0, t0, t1
#endif
    csrw satp, t0
    sfence.vma

    /* mret to S-mode at s_entry */
    li t0, 3 << 11
    csrc mstatus, t0
    li t0, 1 << 11
    csrs mstatus, t0
    la t0, s_entry
    csrw mepc, t0
    mret

s_entry:
    li t0, 0x40000000
    lw t1, 0(t0)
.globl s_loop
s_loop:
    j s_loop

.section .data
.balign 4096
root_table:
    .space 4096
mid_table:
    .space 4096
