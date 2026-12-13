/* GDB server test: set up a stack and call main */
.section .text.init
.globl _start
_start:
    la sp, stack_top
    call main
1:  j 1b

.section .bss
.balign 16
    .space 4096
stack_top:
