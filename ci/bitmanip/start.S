/*
 * RISCV_TLM bit-manipulation test (#106), embedded profile: stack at the top of the 16 MiB RAM,
 * a trap handler that reports the trap (an illegal instruction when -X is not given) and
 * ends the run through tohost, then main().
 */
    .section .text.init
    .globl _start
_start:
    li sp, 0x1000000
    la t0, trap_entry
    csrw mtvec, t0
    call main
1:  j 1b

    .align 2
trap_entry:
    csrr a0, mcause
    csrr a1, mepc
    csrr a2, mtval
    call trap
2:  j 2b
