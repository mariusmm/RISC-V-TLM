/*
 * RISCV_TLM UART test (#40): prints a prompt, then reads a line from the UART (stdin)
 * and prints it back in upper case. Ends the run through tohost (1 = pass) when it
 * reads '\n'. The UART is at 0x10000000 (linux profile) or 0x40008000 (-DEMBEDDED).
 */
#ifdef EMBEDDED
#define UART 0x40008000
#else
#define UART 0x10000000
#endif
#define LSR_DR 0x01

    .section .text.init
    .globl _start
_start:
    li s0, UART
    la a0, prompt
    call puts

1:  lbu t0, 5(s0)               /* wait for received data (LSR.DR) */
    andi t0, t0, LSR_DR
    beqz t0, 1b
    lbu a0, 0(s0)
    li t0, '\n'
    beq a0, t0, 3f
    li t0, 'a'                  /* to upper case */
    bltu a0, t0, 2f
    li t0, 'z'
    bgtu a0, t0, 2f
    addi a0, a0, 'A' - 'a'
2:  sb a0, 0(s0)
    j 1b

3:  sb a0, 0(s0)
    li t0, 1
    la t1, tohost
    sw t0, 0(t1)
4:  j 4b

puts:                           /* a0: NUL-terminated string */
    lbu t0, 0(a0)
    beqz t0, 1f
    sb t0, 0(s0)
    addi a0, a0, 1
    j puts
1:  ret

    .section .rodata
prompt: .string "UART echo ready\n"

    .section .tohost, "aw", @progbits
    .align 6
    .globl tohost
tohost: .dword 0
