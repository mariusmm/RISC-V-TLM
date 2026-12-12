/*
 * RISCV_TLM loader test (#38): checks the boot registers and the raw binaries
 * loaded with -l, then writes the result to tohost (1 = pass, (n << 1) | 1 = check n failed).
 *
 * Expected command line (see ci/run-loader-tests.sh):
 *   -d DTB_ADDR -l blob1.bin@BLOB1_ADDR -l blob2.bin@BLOB2_ADDR
 * blob1.bin starts with the word 0x12345678, blob2.bin with 0x0badcafe.
 */
#define DTB_ADDR   0x82000000
#define BLOB1_ADDR 0x82000000
#define BLOB2_ADDR 0x82200004

    .section .text.init
    .globl _start
_start:
    li t6, 2
    bnez a0, fail               /* a0 = hart ID 0 */
    li t6, 3
    li t0, DTB_ADDR
    bne a1, t0, fail            /* a1 = device tree address */
    li t6, 4
    li t0, BLOB1_ADDR
    lw t1, 0(t0)
    li t2, 0x12345678
    bne t1, t2, fail
    li t6, 5
    li t0, BLOB2_ADDR
    lw t1, 0(t0)
    li t2, 0x0badcafe
    bne t1, t2, fail
    li t6, 6
    la t0, data_word            /* initialised data from the program file */
    lw t1, 0(t0)
    li t2, 0x600df00d
    bne t1, t2, fail
    li t6, 7
    la t0, bss_word             /* .bss is zero */
    lw t1, 0(t0)
    bnez t1, fail

    li t0, 1
    j done
fail:
    slli t0, t6, 1
    ori t0, t0, 1
done:
    la t1, tohost
    sw t0, 0(t1)
1:  j 1b

    .data
data_word: .word 0x600df00d

    .bss
bss_word: .word 0

    .section .tohost, "aw", @progbits
    .align 6
    .globl tohost
tohost: .dword 0
