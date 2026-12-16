/*
 * RISCV_TLM legacy Timer test (#104), embedded profile: mtime at 0x40004000 and mtimecmp at
 * 0x40004008, 64 bits each, in nanoseconds. Accesses of 4 bytes (one half) and, on RV64, of
 * 8 bytes. Each check prints a letter on the UART (0x40008000); the end is "timer ok" or
 * "timer FAIL <n>".
 *   1: mtime counts; on RV64, an 8-byte read matches the 4-byte reads
 *   2: mtimecmp reads back what was written (both halves, and 8 bytes on RV64)
 *   3: the low half written last moves the interrupt (FreeRTOS order)
 *   4: the high half written last moves the interrupt (Zephyr RV32 order)
 *   5: RV64: an 8-byte write moves the interrupt (Zephyr RV64)
 * In 3 to 5, the interrupt comes once, and not before mtime reaches mtimecmp.
 */
#define TIMER 0x40004000
#define UART 0x40008000
#define DELAY 20000             /* ns from now to the interrupt */

#if __riscv_xlen == 32
#define lwu lw
#endif

    .section .text.init
    .globl _start
_start:
    li s0, UART
    li s1, TIMER
    la t0, handler
    csrw mtvec, t0

    /* 1: mtime counts */
    li a1, 1
    lw t0, 0(s1)
    li t2, 100
1:  addi t2, t2, -1
    bnez t2, 1b
    lw t1, 0(s1)
    bleu t1, t0, fail
#if __riscv_xlen == 64
    ld t0, 0(s1)
    ld t1, 0(s1)
    bltu t1, t0, fail
    srli t2, t1, 32             /* the high half of the 8-byte read is the 4-byte high half */
    lwu t1, 4(s1)
    bne t1, t2, fail
#endif
    li a0, 'a'
    call putc

    /* 2: mtimecmp reads back */
    li a1, 2
    li t0, 0x12345678
    sw t0, 8(s1)
    li t0, 0x7abcdef0
    sw t0, 12(s1)
    lw t1, 8(s1)
    li t0, 0x12345678
    bne t1, t0, fail
    lw t1, 12(s1)
    li t0, 0x7abcdef0
    bne t1, t0, fail
#if __riscv_xlen == 64
    li t0, 0x0123456789abcdef
    sd t0, 8(s1)
    ld t1, 8(s1)
    bne t1, t0, fail
    lw t1, 12(s1)
    li t2, 0x01234567
    bne t1, t2, fail
#endif
    li a0, 'b'
    call putc

    li t0, 1 << 7               /* mie.MTIE */
    csrw mie, t0
    csrsi mstatus, 0x8          /* mstatus.MIE */

    /* 3: high half first (with the low half far away), then the low half */
    li a1, 3
    call deadline
    li t0, -1
    sw t0, 8(s1)
    sw s3, 12(s1)               /* {s3, 0xffffffff}: seconds away */
    sw s4, 8(s1)                /* now + DELAY */
    call wait_irq
    li a0, 'c'
    call putc

    /* 4: low half first (with the high half far away), then the high half */
    li a1, 4
    call deadline
    li t0, -1
    sw t0, 12(s1)
    sw s4, 8(s1)                /* {0xffffffff, s4}: far away */
    sw s3, 12(s1)               /* now + DELAY */
    call wait_irq
    li a0, 'd'
    call putc

#if __riscv_xlen == 64
    /* 5: one 8-byte write */
    li a1, 5
    call deadline
    slli t0, s3, 32
    or t0, t0, s4
    sd t0, 8(s1)
    call wait_irq
    li a0, 'e'
    call putc
#endif

    la a0, ok
    call puts
    j end

fail:
    csrw mie, zero
    la a0, failed
    call puts
    addi a0, a1, '0'
    call putc
    li a0, '\n'
    call putc
end:
    li t0, 1
    la t1, tohost
    sw t0, 0(t1)
2:  j 2b

/* s3, s4: high and low halves of now + DELAY (mtime stays far from a carry into the high half) */
deadline:
    lwu s4, 0(s1)
    lwu s3, 4(s1)
    li t0, DELAY
    add s4, s4, t0
    li t0, 0xffffffff
    and s4, s4, t0
    li s2, 0                    /* interrupts taken */
    ret

/* Wait for the interrupt: exactly one, with mtime (low half, s5) >= s4 when it is taken */
wait_irq:
    li t2, 20 * DELAY           /* at most about 40 * DELAY instructions */
3:  bnez s2, 4f
    addi t2, t2, -1
    bnez t2, 3b
    j fail
4:  li t2, 1000                 /* no second interrupt */
5:  addi t2, t2, -1
    bnez t2, 5b
    li t0, 1
    bne s2, t0, fail
    bltu s5, s4, fail
    ret

    .align 2
handler:
    addi s2, s2, 1
    lwu s5, 0(s1)
    li t0, -1                   /* mtimecmp far away */
    sw t0, 12(s1)
    mret

putc:                           /* a0: the byte */
    sb a0, 0(s0)
    ret

puts:                           /* a0: NUL-terminated string */
    mv t3, ra
    mv t4, a0
6:  lbu a0, 0(t4)
    beqz a0, 7f
    call putc
    addi t4, t4, 1
    j 6b
7:  mv ra, t3
    ret

    .section .rodata
ok:     .string " timer ok\n"
failed: .string " timer FAIL "

    .section .tohost, "aw", @progbits
    .align 6
    .globl tohost
tohost: .dword 0
