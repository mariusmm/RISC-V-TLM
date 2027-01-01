/*
 * Reference results for the bit-manipulation test (#106). Built WITHOUT the B and Zicond
 * extensions (-march=rv32imac / rv64imac), so the compiler cannot use the instructions under
 * test here: plain loops and shifts, written from the specification.
 */
#include "bitmanip.h"

#define XLEN (8 * (int)sizeof(ulong))

static __attribute__((unused)) ulong zext32(ulong a) { return a & 0xFFFFFFFFUL; }

static __attribute__((unused)) ulong sext32(ulong a) {
    a &= 0xFFFFFFFFUL;
    return (a & 0x80000000UL) ? (a | ~0xFFFFFFFFUL) : a;
}

static ulong clz_n(ulong a, int n) {
    ulong count = 0;
    for (int i = n - 1; i >= 0 && !((a >> i) & 1); i--) {
        count++;
    }
    return count;
}

static ulong ctz_n(ulong a, int n) {
    ulong count = 0;
    for (int i = 0; i < n && !((a >> i) & 1); i++) {
        count++;
    }
    return count;
}

static ulong cpop_n(ulong a, int n) {
    ulong count = 0;
    for (int i = 0; i < n; i++) {
        count += (a >> i) & 1;
    }
    return count;
}

static ulong rotl_n(ulong a, int amount, int n) {
    ulong mask = n == XLEN ? ~0UL : ((1UL << n) - 1);
    ulong result = 0;
    a &= mask;
    for (int i = 0; i < n; i++) {
        if ((a >> i) & 1) {
            result |= 1UL << ((i + amount) % n);
        }
    }
    return result;
}

static long sign(ulong a) { return (long)a; }

ulong reference(enum op op, ulong a, ulong b, int imm) {
    int index = (int)(b & (XLEN - 1));
    switch (op) {
        case SH1ADD: return (a << 1) + b;
        case SH2ADD: return (a << 2) + b;
        case SH3ADD: return (a << 3) + b;
        case ANDN: return a & ~b;
        case ORN: return a | ~b;
        case XNOR: return ~(a ^ b);
        case CLZ: return clz_n(a, XLEN);
        case CTZ: return ctz_n(a, XLEN);
        case CPOP: return cpop_n(a, XLEN);
        case MAX: return sign(a) > sign(b) ? a : b;
        case MAXU: return a > b ? a : b;
        case MIN: return sign(a) < sign(b) ? a : b;
        case MINU: return a < b ? a : b;
        case SEXT_B: return (a & 0x80) ? (a | ~0xFFUL) : (a & 0xFF);
        case SEXT_H: return (a & 0x8000) ? (a | ~0xFFFFUL) : (a & 0xFFFF);
        case ZEXT_H: return a & 0xFFFF;
        case ROL: return rotl_n(a, index, XLEN);
        case ROR: return rotl_n(a, (XLEN - index) % XLEN, XLEN);
        case RORI: return rotl_n(a, (XLEN - imm) % XLEN, XLEN);
        case ORC_B: {
            ulong result = 0;
            for (int byte = 0; byte < (int)sizeof(ulong); byte++) {
                if ((a >> (8 * byte)) & 0xFF) {
                    result |= 0xFFUL << (8 * byte);
                }
            }
            return result;
        }
        case REV8: {
            ulong result = 0;
            for (int byte = 0; byte < (int)sizeof(ulong); byte++) {
                ulong value = (a >> (8 * byte)) & 0xFF;
                result |= value << (8 * ((int)sizeof(ulong) - 1 - byte));
            }
            return result;
        }
        case BCLR: return a & ~(1UL << index);
        case BCLRI: return a & ~(1UL << imm);
        case BEXT: return (a >> index) & 1;
        case BEXTI: return (a >> imm) & 1;
        case BINV: return a ^ (1UL << index);
        case BINVI: return a ^ (1UL << imm);
        case BSET: return a | (1UL << index);
        case BSETI: return a | (1UL << imm);
        case CZERO_EQZ: return b == 0 ? 0 : a;
        case CZERO_NEZ: return b != 0 ? 0 : a;
#if __riscv_xlen == 64
        case ADD_UW: return zext32(a) + b;
        case SH1ADD_UW: return (zext32(a) << 1) + b;
        case SH2ADD_UW: return (zext32(a) << 2) + b;
        case SH3ADD_UW: return (zext32(a) << 3) + b;
        case SLLI_UW: return zext32(a) << imm;
        case CLZW: return clz_n(zext32(a), 32);
        case CTZW: return ctz_n(zext32(a), 32);
        case CPOPW: return cpop_n(zext32(a), 32);
        case ROLW: return sext32(rotl_n(a, (int)(b & 31), 32));
        case RORW: return sext32(rotl_n(a, (32 - (int)(b & 31)) % 32, 32));
        case RORIW: return sext32(rotl_n(a, (32 - imm) % 32, 32));
#endif
        default: break;
    }
    return 0xDEAD;
}
