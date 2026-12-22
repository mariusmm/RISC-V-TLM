/*
 * RISCV_TLM bit-manipulation test (#106), embedded profile. Built with Zba, Zbb, Zbs and
 * Zicond: runs every instruction of the four extensions on edge values and pseudo-random
 * operands, and compares the result with reference.c (built without them).
 *
 * Prints "bitmanip ok <checks>" and writes tohost = 1, or prints each mismatch and writes
 * tohost = 3 (report.c). Without -X the first B or Zicond instruction is an illegal
 * instruction: the trap handler prints it and writes tohost = 5.
 */
#include "bitmanip.h"

static const char *const names[OP_COUNT] = {
    "sh1add", "sh2add", "sh3add",
    "andn", "orn", "xnor", "clz", "ctz", "cpop", "max", "maxu", "min", "minu", "sext.b", "sext.h", "zext.h",
    "rol", "ror", "rori", "orc.b", "rev8",
    "bclr", "bclri", "bext", "bexti", "binv", "binvi", "bset", "bseti",
    "czero.eqz", "czero.nez",
#if __riscv_xlen == 64
    "add.uw", "sh1add.uw", "sh2add.uw", "sh3add.uw", "slli.uw", "clzw", "ctzw", "cpopw", "rolw", "rorw", "roriw",
#endif
};

static const int immediates[] = {IMM_VALUES};
#define IMM_COUNT ((int)(sizeof(immediates) / sizeof(immediates[0])))

/* One instruction: rd = op(rs1, rs2) or op(rs1) or op(rs1, immediate) */
#define RR(insn) __asm__ volatile(insn " %0, %1, %2" : "=r"(r) : "r"(a), "r"(b))
#define R1(insn) __asm__ volatile(insn " %0, %1" : "=r"(r) : "r"(a))
#define RI(insn, imm) __asm__ volatile(insn " %0, %1, %2" : "=r"(r) : "r"(a), "i"(imm))

/* An immediate form for each value of IMM_VALUES (an immediate must be a constant) */
#if __riscv_xlen == 64
#define BY_IMM(insn, max)                                                                   \
    switch (imm) {                                                                          \
        case 0: RI(insn, 0); break;                                                         \
        case 1: RI(insn, 1); break;                                                         \
        case 7: RI(insn, 7); break;                                                         \
        case 31: RI(insn, 31); break;                                                       \
        case 32: RI(insn, 32 & (max)); break;                                               \
        default: RI(insn, 63 & (max)); break;                                               \
    }
#else
#define BY_IMM(insn, max)                                                                   \
    switch (imm) {                                                                          \
        case 0: RI(insn, 0); break;                                                         \
        case 1: RI(insn, 1); break;                                                         \
        case 7: RI(insn, 7); break;                                                         \
        case 16: RI(insn, 16); break;                                                       \
        default: RI(insn, 31); break;                                                       \
    }
#endif

static int uses_imm(enum op op) {
    switch (op) {
        case RORI: case BCLRI: case BEXTI: case BINVI: case BSETI:
#if __riscv_xlen == 64
        case SLLI_UW: case RORIW:
#endif
            return 1;
        default:
            return 0;
    }
}

/* The largest immediate of each form: XLEN - 1, or 31 for the W forms */
static int imm_max(enum op op) {
#if __riscv_xlen == 64
    if (op == RORIW) {
        return 31;
    }
#endif
    (void)op;
    return 8 * (int)sizeof(ulong) - 1;
}

static ulong execute(enum op op, ulong a, ulong b, int imm) {
    ulong r = 0;
    switch (op) {
        case SH1ADD: RR("sh1add"); break;
        case SH2ADD: RR("sh2add"); break;
        case SH3ADD: RR("sh3add"); break;
        case ANDN: RR("andn"); break;
        case ORN: RR("orn"); break;
        case XNOR: RR("xnor"); break;
        case CLZ: R1("clz"); break;
        case CTZ: R1("ctz"); break;
        case CPOP: R1("cpop"); break;
        case MAX: RR("max"); break;
        case MAXU: RR("maxu"); break;
        case MIN: RR("min"); break;
        case MINU: RR("minu"); break;
        case SEXT_B: R1("sext.b"); break;
        case SEXT_H: R1("sext.h"); break;
        case ZEXT_H: R1("zext.h"); break;
        case ROL: RR("rol"); break;
        case ROR: RR("ror"); break;
        case RORI: BY_IMM("rori", 63); break;
        case ORC_B: R1("orc.b"); break;
        case REV8: R1("rev8"); break;
        case BCLR: RR("bclr"); break;
        case BCLRI: BY_IMM("bclri", 63); break;
        case BEXT: RR("bext"); break;
        case BEXTI: BY_IMM("bexti", 63); break;
        case BINV: RR("binv"); break;
        case BINVI: BY_IMM("binvi", 63); break;
        case BSET: RR("bset"); break;
        case BSETI: BY_IMM("bseti", 63); break;
        case CZERO_EQZ: RR("czero.eqz"); break;
        case CZERO_NEZ: RR("czero.nez"); break;
#if __riscv_xlen == 64
        case ADD_UW: RR("add.uw"); break;
        case SH1ADD_UW: RR("sh1add.uw"); break;
        case SH2ADD_UW: RR("sh2add.uw"); break;
        case SH3ADD_UW: RR("sh3add.uw"); break;
        case SLLI_UW: BY_IMM("slli.uw", 63); break;
        case CLZW: R1("clzw"); break;
        case CTZW: R1("ctzw"); break;
        case CPOPW: R1("cpopw"); break;
        case ROLW: RR("rolw"); break;
        case RORW: RR("rorw"); break;
        case RORIW: BY_IMM("roriw", 31); break;
#endif
        default: break;
    }
    return r;
}

static ulong state = 0x2545F491UL;

static ulong next_random(void) {
    /* xorshift */
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

#define EDGE_COUNT 12
#define RANDOM_COUNT 64

static ulong operand(int i) {
    static const ulong edges[EDGE_COUNT] = {
        0, 1, 2, 0x7F, 0x80, 0xFF, 0x8000, 0x7FFFFFFFUL, 0x80000000UL, 0xFFFFFFFFUL, ~0UL, ~0UL >> 1,
    };
    return i < EDGE_COUNT ? edges[i] : next_random();
}

int main(void) {
    ulong checks = 0, failures = 0;
    for (int i = 0; i < EDGE_COUNT + RANDOM_COUNT; i++) {
        ulong a = operand(i);
        for (int j = 0; j < EDGE_COUNT + RANDOM_COUNT; j += (i < EDGE_COUNT ? 1 : 7)) {
            ulong b = j < EDGE_COUNT ? operand(j) : next_random();
            for (int op = 0; op < OP_COUNT; op++) {
                int imm_count = uses_imm((enum op)op) ? IMM_COUNT : 1;
                for (int k = 0; k < imm_count; k++) {
                    int imm = immediates[k];
                    if (imm > imm_max((enum op)op)) {
                        continue;
                    }
                    ulong got = execute((enum op)op, a, b, imm);
                    ulong expected = reference((enum op)op, a, b, imm);
                    checks++;
                    if (got != expected) {
                        failures++;
                        if (failures <= 20) {
                            put_string("bitmanip FAIL ");
                            put_string(names[op]);
                            put_string(" a=");
                            put_hex(a);
                            put_string(" b=");
                            put_hex(b);
                            put_string(" imm=");
                            put_dec((ulong)imm);
                            put_string(" got ");
                            put_hex(got);
                            put_string(" expected ");
                            put_hex(expected);
                            put_char('\n');
                        }
                    }
                }
            }
        }
    }
    if (failures) {
        put_string("bitmanip: ");
        put_dec(failures);
        put_string(" of ");
        put_dec(checks);
        put_string(" checks failed\n");
        finish(0);
    } else {
        put_string("bitmanip ok ");
        put_dec(checks);
        put_char('\n');
        finish(1);
    }
    return 0;
}
