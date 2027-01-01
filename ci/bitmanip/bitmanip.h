/*
 * RISCV_TLM bit-manipulation test (#106): the operations under test, shared by the program
 * (bitmanip.c, built with Zba, Zbb, Zbs and Zicond) and the reference (reference.c, without).
 */
#ifndef BITMANIP_H
#define BITMANIP_H

typedef unsigned long ulong;   /* XLEN bits on ilp32 and lp64 */

enum op {
    /* Zba */
    SH1ADD, SH2ADD, SH3ADD,
    /* Zbb */
    ANDN, ORN, XNOR, CLZ, CTZ, CPOP, MAX, MAXU, MIN, MINU, SEXT_B, SEXT_H, ZEXT_H,
    ROL, ROR, RORI, ORC_B, REV8,
    /* Zbs */
    BCLR, BCLRI, BEXT, BEXTI, BINV, BINVI, BSET, BSETI,
    /* Zicond */
    CZERO_EQZ, CZERO_NEZ,
#if __riscv_xlen == 64
    /* RV64 only */
    ADD_UW, SH1ADD_UW, SH2ADD_UW, SH3ADD_UW, SLLI_UW, CLZW, CTZW, CPOPW, ROLW, RORW, RORIW,
#endif
    OP_COUNT
};

/* Immediate forms (shift amounts and bit indexes) are tested with these values */
#if __riscv_xlen == 64
#define IMM_VALUES 0, 1, 7, 31, 32, 63
#else
#define IMM_VALUES 0, 1, 7, 16, 31
#endif

ulong reference(enum op op, ulong a, ulong b, int imm);

/* report.c: UART output (0x40008000) and the end of the run (tohost) */
void put_char(char c);
void put_string(const char *s);
void put_hex(ulong value);
void put_dec(ulong value);
void finish(int passed) __attribute__((noreturn));
void trap(ulong cause, ulong epc, ulong tval) __attribute__((noreturn));

#endif
