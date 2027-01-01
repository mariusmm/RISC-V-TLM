/*
 * Output and the end of the run for the bit-manipulation test (#106). Built WITHOUT the B and
 * Zicond extensions, like reference.c: the trap handler must run when they are off.
 */
#include "bitmanip.h"

#define UART ((volatile unsigned char *)0x40008000UL)

volatile unsigned long long tohost __attribute__((section(".tohost")));

void put_char(char c) { *UART = (unsigned char)c; }

void put_string(const char *s) {
    while (*s) {
        put_char(*s++);
    }
}

void put_hex(ulong value) {
    put_string("0x");
    for (int shift = 8 * (int)sizeof(ulong) - 4; shift >= 0; shift -= 4) {
        put_char("0123456789abcdef"[(value >> shift) & 0xF]);
    }
}

void put_dec(ulong value) {
    char digits[24];
    int n = 0;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (n) {
        put_char(digits[--n]);
    }
}

void finish(int passed) {
    tohost = passed ? 1 : (1 << 1) | 1;
    for (;;) {
    }
}

void trap(ulong cause, ulong epc, ulong tval) {
    put_string(cause == 2 ? "bitmanip: illegal instruction " : "bitmanip: trap ");
    put_hex(tval);
    put_string(" at ");
    put_hex(epc);
    put_string(", mcause ");
    put_dec(cause);
    put_char('\n');
    tohost = (2 << 1) | 1;
    for (;;) {
    }
}

