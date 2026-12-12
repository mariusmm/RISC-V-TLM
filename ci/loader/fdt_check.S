/*
 * RISCV_TLM loader test (#41): with the linux profile and no -d, the simulator
 * generates a device tree. Check a0 = 0 and that a1 points to it (FDT magic,
 * total size within the RAM), then write the result to tohost
 * (1 = pass, (n << 1) | 1 = check n failed).
 */
#define RAM_END 0x88000000   /* 128 MiB at 0x80000000 */

    .section .text.init
    .globl _start
_start:
    li t6, 2
    bnez a0, fail               /* hart ID 0 */
    li t6, 3
    beqz a1, fail
    andi t0, a1, 7              /* 8-byte aligned */
    bnez t0, fail
    li t6, 4
    lw t0, 0(a1)                /* magic 0xd00dfeed, big endian */
    li t1, 0xedfe0dd0
#if __riscv_xlen == 64
    sext.w t1, t1               /* lw sign-extends */
#endif
    bne t0, t1, fail
    li t6, 5
    lbu t0, 4(a1)               /* totalsize, big endian */
    lbu t1, 5(a1)
    slli t0, t0, 8
    or t0, t0, t1
    lbu t1, 6(a1)
    slli t0, t0, 8
    or t0, t0, t1
    lbu t1, 7(a1)
    slli t0, t0, 8
    or t0, t0, t1
    li t1, 40                   /* larger than the header */
    bltu t0, t1, fail
    add t0, t0, a1              /* ends inside the RAM */
    li t1, RAM_END
    bgtu t0, t1, fail

    li t0, 1
    j done
fail:
    slli t0, t6, 1
    ori t0, t0, 1
done:
    la t1, tohost
    sw t0, 0(t1)
1:  j 1b

    .section .tohost, "aw", @progbits
    .align 6
    .globl tohost
tohost: .dword 0
