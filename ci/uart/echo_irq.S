/*
 * RISCV_TLM UART + PLIC test (#42): like echo.S, but each received byte is read by
 * the machine external interrupt handler. The main loop only waits.
 *   linux profile: UART received-data interrupt -> PLIC source 10 -> context 0 -> mip.MEIP
 *   embedded profile (-DEMBEDDED): UART at 0x40008000, its interrupt is mip.MEIP (no PLIC)
 */
#ifdef EMBEDDED
#define UART 0x40008000
#else
#define UART 0x10000000
#endif
#define PLIC 0x0C000000
#define UART_IRQ 10

    .section .text.init
    .globl _start
_start:
    li s0, UART
    la a0, prompt
    call puts

    la t0, handler
    csrw mtvec, t0
#ifndef EMBEDDED
    li t1, PLIC + 4 * UART_IRQ  /* priority 1 */
    li t0, 1
    sw t0, 0(t1)
    li t1, PLIC + 0x2000        /* context 0 (M-mode) enables */
    li t0, 1 << UART_IRQ
    sw t0, 0(t1)
    li t1, PLIC + 0x200000      /* threshold 0 */
    sw zero, 0(t1)
#endif
    li t0, 0x01                 /* UART received-data interrupt */
    sb t0, 1(s0)
    li t0, 1 << 11              /* mie.MEIE */
    csrw mie, t0
    li s1, 0                    /* set by the handler at end of line */
    csrsi mstatus, 0x8          /* mstatus.MIE */

1:  wfi
    beqz s1, 1b

    li t0, 1
    la t1, tohost
    sw t0, 0(t1)
2:  j 2b

    .align 2
handler:
#ifndef EMBEDDED
    li t1, PLIC + 0x200004      /* claim */
    lw t2, 0(t1)
#endif
3:  lbu t0, 5(s0)               /* all received bytes */
    andi t0, t0, 1
    beqz t0, 5f
    lbu a0, 0(s0)
    li t0, '\n'
    bne a0, t0, 4f
    li s1, 1
4:  li t0, 'a'
    bltu a0, t0, 6f
    li t0, 'z'
    bgtu a0, t0, 6f
    addi a0, a0, 'A' - 'a'
6:  sb a0, 0(s0)
    j 3b
5:
#ifndef EMBEDDED
    sw t2, 0(t1)                /* complete */
#endif
    mret

puts:                           /* a0: NUL-terminated string */
    lbu t0, 0(a0)
    beqz t0, 1f
    sb t0, 0(s0)
    addi a0, a0, 1
    j puts
1:  ret

    .section .rodata
prompt: .string "UART interrupt echo ready\n"

    .section .tohost, "aw", @progbits
    .align 6
    .globl tohost
tohost: .dword 0
