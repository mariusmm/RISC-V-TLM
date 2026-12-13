# rvmodel_macros.h
# RISCV_TLM, embedded profile (M-mode only): RAM at 0, the Trace device at 0x40000000 (a byte
# written there goes to the console) and the legacy timer at 0x40004000, which is not a CLINT:
# the configuration declares no interrupts, so no test needs the timer macros.
# SPDX-License-Identifier: BSD-3-Clause

#ifndef _RVMODEL_MACROS_H
#define _RVMODEL_MACROS_H

/* RISCV_TLM stops at a write to the tohost symbol of the ELF: 1 = pass, any other value = fail */
#define RVMODEL_DATA_SECTION \
        .pushsection .tohost,"aw",@progbits;                           \
        .p2align 3; .global tohost; tohost: .dword 0;                   \
        .p2align 3; .global fromhost; fromhost: .dword 0;               \
        .popsection

#define STANDARD_SM_SUPPORTED

##### TERMINATION #####

#define RVMODEL_HALT_PASS      \
    li a0, 1                    ;\
    la a1, tohost               ;\
    sw a0, 0(a1)                ;\
1:  j 1b

#define RVMODEL_HALT_FAIL      \
    li a0, 3                    ;\
    la a1, tohost               ;\
    sw a0, 0(a1)                ;\
1:  j 1b

##### IO #####

.EQU TRACE_ADDR, 0x40000000

# Prints a null-terminated string. _R1 and _R2 are free; _STR_PTR advances.
#define RVMODEL_IO_WRITE_STR(_R1, _R2, _R3, _STR_PTR) \
1:                            ;\
  lbu _R1, 0(_STR_PTR)        ;\
  beqz _R1, 3f                ;\
  li _R2, TRACE_ADDR          ;\
  sb _R1, 0(_R2)              ;\
  addi _STR_PTR, _STR_PTR, 1  ;\
  j 1b                        ;\
3:

##### Access Fault #####

/* Nothing answers there: the bus returns an address error */
#define RVMODEL_ACCESS_FAULT_ADDRESS 0x20000000

##### Interrupts #####

/* Required by the test environment even without interrupt tests */
#define RVMODEL_INTERRUPT_LATENCY 10
#define RVMODEL_TIMER_INT_SOON_DELAY 1000

#endif // _RVMODEL_MACROS_H
