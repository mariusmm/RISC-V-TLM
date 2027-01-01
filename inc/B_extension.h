/*!
 \file B_extension.h
 \brief Bit-manipulation extensions Zba, Zbb and Zbs (together, B) and Zicond
 \author Màrius Montón
 \date December 2026
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef B_EXTENSION__H
#define B_EXTENSION__H

#include <cstdint>
#include <type_traits>

#include "systemc"

#include "extension_base.h"
#include "Registers.h"

namespace riscv_tlm {

    typedef enum {
        /* Zba */
        OP_B_SH1ADD,
        OP_B_SH2ADD,
        OP_B_SH3ADD,
        OP_B_ADD_UW,        /* RV64 */
        OP_B_SH1ADD_UW,     /* RV64 */
        OP_B_SH2ADD_UW,     /* RV64 */
        OP_B_SH3ADD_UW,     /* RV64 */
        OP_B_SLLI_UW,       /* RV64 */
        /* Zbb */
        OP_B_ANDN,
        OP_B_ORN,
        OP_B_XNOR,
        OP_B_CLZ,
        OP_B_CTZ,
        OP_B_CPOP,
        OP_B_MAX,
        OP_B_MAXU,
        OP_B_MIN,
        OP_B_MINU,
        OP_B_SEXT_B,
        OP_B_SEXT_H,
        OP_B_ZEXT_H,
        OP_B_ROL,
        OP_B_ROR,
        OP_B_RORI,
        OP_B_ORC_B,
        OP_B_REV8,
        OP_B_CLZW,          /* RV64 */
        OP_B_CTZW,          /* RV64 */
        OP_B_CPOPW,         /* RV64 */
        OP_B_ROLW,          /* RV64 */
        OP_B_RORW,          /* RV64 */
        OP_B_RORIW,         /* RV64 */
        /* Zbs */
        OP_B_BCLR,
        OP_B_BCLRI,
        OP_B_BEXT,
        OP_B_BEXTI,
        OP_B_BINV,
        OP_B_BINVI,
        OP_B_BSET,
        OP_B_BSETI,
        /* Zicond */
        OP_B_CZERO_EQZ,
        OP_B_CZERO_NEZ,
        OP_B_ERROR
    } op_B_Codes;

    /**
     * @brief Zba, Zbb, Zbs and Zicond, each enabled with -X (see IsaOptions)
     *
     * The encodings are in the OP, OP-IMM, OP-32 and OP-IMM-32 opcode spaces, with funct7 (or
     * immediate) values that the base ISA does not use. An encoding of an extension that is
     * not enabled decodes to OP_B_ERROR, so it stays an illegal instruction.
     */
    template<typename T>
    class B_extension : public extension_base<T> {
    public:

        using extension_base<T>::extension_base;

        using signed_T = typename std::make_signed<T>::type;
        using unsigned_T = typename std::make_unsigned<T>::type;

        static constexpr bool rv64 = sizeof(T) == 8;
        static constexpr unsigned XLEN = sizeof(T) * 8;

        /**
         * @brief Decode, for the extensions that are enabled
         */
        [[nodiscard]] op_B_Codes decode() const {
            op_B_Codes code = decodeAny();
            return enabled(code) ? code : OP_B_ERROR;
        }

        /**
         * @brief Decode whether or not the extension is enabled (to tell the user which option
         *        a program needs)
         */
        [[nodiscard]] op_B_Codes decodeAny() const {
            std::uint32_t instr = this->m_instr.to_uint();
            std::uint32_t opcode = instr & 0x7F;
            std::uint32_t funct3 = (instr >> 12) & 0x7;
            std::uint32_t funct7 = instr >> 25;
            std::uint32_t imm12 = instr >> 20;
            std::uint32_t rs2 = (instr >> 20) & 0x1F;
            /* Shifts by an immediate: funct6 (and shamt[5] = 0 on RV32) */
            bool shamt_ok = rv64 || ((instr >> 25) & 1) == 0;
            std::uint32_t funct6 = instr >> 26;

            switch (opcode) {
                case 0b0110011:   /* OP */
                    switch (funct7) {
                        case 0b0010000:
                            switch (funct3) {
                                case 0b010: return OP_B_SH1ADD;
                                case 0b100: return OP_B_SH2ADD;
                                case 0b110: return OP_B_SH3ADD;
                                default: return OP_B_ERROR;
                            }
                        case 0b0100000:
                            switch (funct3) {
                                case 0b111: return OP_B_ANDN;
                                case 0b110: return OP_B_ORN;
                                case 0b100: return OP_B_XNOR;
                                default: return OP_B_ERROR;
                            }
                        case 0b0000101:
                            switch (funct3) {
                                case 0b110: return OP_B_MAX;
                                case 0b111: return OP_B_MAXU;
                                case 0b100: return OP_B_MIN;
                                case 0b101: return OP_B_MINU;
                                default: return OP_B_ERROR;   /* clmul*: Zbc, not implemented */
                            }
                        case 0b0000100:
                            /* zext.h is OP-32 on RV64 */
                            return (!rv64 && funct3 == 0b100 && rs2 == 0) ? OP_B_ZEXT_H : OP_B_ERROR;
                        case 0b0110000:
                            switch (funct3) {
                                case 0b001: return OP_B_ROL;
                                case 0b101: return OP_B_ROR;
                                default: return OP_B_ERROR;
                            }
                        case 0b0100100:
                            switch (funct3) {
                                case 0b001: return OP_B_BCLR;
                                case 0b101: return OP_B_BEXT;
                                default: return OP_B_ERROR;
                            }
                        case 0b0110100:
                            return funct3 == 0b001 ? OP_B_BINV : OP_B_ERROR;
                        case 0b0010100:
                            return funct3 == 0b001 ? OP_B_BSET : OP_B_ERROR;
                        case 0b0000111:
                            switch (funct3) {
                                case 0b101: return OP_B_CZERO_EQZ;
                                case 0b111: return OP_B_CZERO_NEZ;
                                default: return OP_B_ERROR;
                            }
                        default:
                            return OP_B_ERROR;
                    }

                case 0b0010011:   /* OP-IMM */
                    if (funct3 == 0b001) {
                        switch (imm12) {
                            case 0x600: return OP_B_CLZ;
                            case 0x601: return OP_B_CTZ;
                            case 0x602: return OP_B_CPOP;
                            case 0x604: return OP_B_SEXT_B;
                            case 0x605: return OP_B_SEXT_H;
                            default: break;
                        }
                        if (!shamt_ok) {
                            return OP_B_ERROR;
                        }
                        switch (funct6) {
                            case 0b010010: return OP_B_BCLRI;
                            case 0b011010: return OP_B_BINVI;
                            case 0b001010: return OP_B_BSETI;
                            default: return OP_B_ERROR;
                        }
                    }
                    if (funct3 == 0b101) {
                        if (imm12 == 0x287) {
                            return OP_B_ORC_B;
                        }
                        if (imm12 == (rv64 ? 0x6B8u : 0x698u)) {
                            return OP_B_REV8;
                        }
                        if (!shamt_ok) {
                            return OP_B_ERROR;
                        }
                        switch (funct6) {
                            case 0b011000: return OP_B_RORI;
                            case 0b010010: return OP_B_BEXTI;
                            default: return OP_B_ERROR;
                        }
                    }
                    return OP_B_ERROR;

                case 0b0111011:   /* OP-32 (RV64) */
                    if (!rv64) {
                        return OP_B_ERROR;
                    }
                    switch (funct7) {
                        case 0b0000100:
                            if (funct3 == 0b000) {
                                return OP_B_ADD_UW;
                            }
                            return (funct3 == 0b100 && rs2 == 0) ? OP_B_ZEXT_H : OP_B_ERROR;
                        case 0b0010000:
                            switch (funct3) {
                                case 0b010: return OP_B_SH1ADD_UW;
                                case 0b100: return OP_B_SH2ADD_UW;
                                case 0b110: return OP_B_SH3ADD_UW;
                                default: return OP_B_ERROR;
                            }
                        case 0b0110000:
                            switch (funct3) {
                                case 0b001: return OP_B_ROLW;
                                case 0b101: return OP_B_RORW;
                                default: return OP_B_ERROR;
                            }
                        default:
                            return OP_B_ERROR;
                    }

                case 0b0011011:   /* OP-IMM-32 (RV64) */
                    if (!rv64) {
                        return OP_B_ERROR;
                    }
                    if (funct3 == 0b001) {
                        switch (imm12) {
                            case 0x600: return OP_B_CLZW;
                            case 0x601: return OP_B_CTZW;
                            case 0x602: return OP_B_CPOPW;
                            default: break;
                        }
                        return funct6 == 0b000010 ? OP_B_SLLI_UW : OP_B_ERROR;
                    }
                    if (funct3 == 0b101 && funct7 == 0b0110000) {
                        return OP_B_RORIW;
                    }
                    return OP_B_ERROR;

                default:
                    return OP_B_ERROR;
            }
        }

        /**
         * @brief Execute a decoded instruction (none of them changes the PC or traps)
         * @return true: the PC moves to the next instruction
         */
        bool exec_instruction(Instruction & /* inst */, op_B_Codes code) {
            unsigned int rd = this->get_rd();
            unsigned int rs1 = this->get_rs1();
            unsigned int rs2 = this->get_rs2();
            auto a = static_cast<unsigned_T>(this->regs->getValue(rs1));
            /* rs2 is a register for the R-type encodings only; the others ignore b */
            auto b = static_cast<unsigned_T>(this->regs->getValue(rs2));
            unsigned shamt = this->m_instr.range(25, 20) & (XLEN - 1);

            unsigned_T result = compute(code, a, b, shamt);
            this->regs->setValue(rd, static_cast<T>(result));

            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. B op {:d}: x{:d}(0x{:x}), x{:d}(0x{:x}) -> x{:d}(0x{:x})",
                                          sc_core::sc_time_stamp().value(), this->regs->getPC(),
                                          static_cast<int>(code), rs1, a, rs2, b, rd, result);
            return true;
        }

        /**
         * @brief The result of one instruction
         * @param a value of rs1
         * @param b value of rs2
         * @param shamt shift amount of the immediate forms (instr[25:20], masked to XLEN)
         */
        static unsigned_T compute(op_B_Codes code, unsigned_T a, unsigned_T b, unsigned shamt) {
            const unsigned_T index = b & (XLEN - 1);   /* bit index or rotate amount from rs2 */
            const unsigned_T one = 1;
            switch (code) {
                case OP_B_SH1ADD: return (a << 1) + b;
                case OP_B_SH2ADD: return (a << 2) + b;
                case OP_B_SH3ADD: return (a << 3) + b;
                case OP_B_ADD_UW: return zext32(a) + b;
                case OP_B_SH1ADD_UW: return (zext32(a) << 1) + b;
                case OP_B_SH2ADD_UW: return (zext32(a) << 2) + b;
                case OP_B_SH3ADD_UW: return (zext32(a) << 3) + b;
                case OP_B_SLLI_UW: return zext32(a) << shamt;

                case OP_B_ANDN: return a & ~b;
                case OP_B_ORN: return a | ~b;
                case OP_B_XNOR: return ~(a ^ b);
                case OP_B_CLZ: return countLeadingZeros(a, XLEN);
                case OP_B_CTZ: return countTrailingZeros(a, XLEN);
                case OP_B_CPOP: return popCount(a);
                case OP_B_MAX: return static_cast<signed_T>(a) < static_cast<signed_T>(b) ? b : a;
                case OP_B_MAXU: return a < b ? b : a;
                case OP_B_MIN: return static_cast<signed_T>(a) < static_cast<signed_T>(b) ? a : b;
                case OP_B_MINU: return a < b ? a : b;
                case OP_B_SEXT_B: return static_cast<unsigned_T>(static_cast<signed_T>(static_cast<std::int8_t>(a)));
                case OP_B_SEXT_H: return static_cast<unsigned_T>(static_cast<signed_T>(static_cast<std::int16_t>(a)));
                case OP_B_ZEXT_H: return a & 0xFFFF;
                case OP_B_ROL: return rotateLeft(a, static_cast<unsigned>(index));
                case OP_B_ROR: return rotateLeft(a, static_cast<unsigned>((XLEN - index) & (XLEN - 1)));
                case OP_B_RORI: return rotateLeft(a, (XLEN - shamt) & (XLEN - 1));
                case OP_B_ORC_B: {
                    unsigned_T result = 0;
                    for (unsigned byte = 0; byte < sizeof(T); byte++) {
                        if ((a >> (8 * byte)) & 0xFF) {
                            result |= static_cast<unsigned_T>(0xFF) << (8 * byte);
                        }
                    }
                    return result;
                }
                case OP_B_REV8: {
                    unsigned_T result = 0;
                    for (unsigned byte = 0; byte < sizeof(T); byte++) {
                        result = (result << 8) | ((a >> (8 * byte)) & 0xFF);
                    }
                    return result;
                }
                case OP_B_CLZW: return countLeadingZeros(zext32(a), 32);
                case OP_B_CTZW: return countTrailingZeros(zext32(a), 32);
                case OP_B_CPOPW: return popCount(zext32(a));
                case OP_B_ROLW: return sext32(rotateLeft32(static_cast<std::uint32_t>(a), b & 31));
                case OP_B_RORW: return sext32(rotateLeft32(static_cast<std::uint32_t>(a), (32 - (b & 31)) & 31));
                case OP_B_RORIW: return sext32(rotateLeft32(static_cast<std::uint32_t>(a), (32 - (shamt & 31)) & 31));

                case OP_B_BCLR: return a & ~(one << index);
                case OP_B_BCLRI: return a & ~(one << shamt);
                case OP_B_BEXT: return (a >> index) & 1;
                case OP_B_BEXTI: return (a >> shamt) & 1;
                case OP_B_BINV: return a ^ (one << index);
                case OP_B_BINVI: return a ^ (one << shamt);
                case OP_B_BSET: return a | (one << index);
                case OP_B_BSETI: return a | (one << shamt);

                case OP_B_CZERO_EQZ: return b == 0 ? 0 : a;
                case OP_B_CZERO_NEZ: return b != 0 ? 0 : a;
                default: return 0;
            }
        }

        inline void dump() const override {
            std::cout << std::hex << "0x" << this->m_instr << std::dec << std::endl;
        }

    private:
        [[nodiscard]] bool enabled(op_B_Codes code) const {
            if (code <= OP_B_SLLI_UW) {
                return this->regs->hasZba();
            }
            if (code <= OP_B_RORIW) {
                return this->regs->hasZbb();
            }
            if (code <= OP_B_BSETI) {
                return this->regs->hasZbs();
            }
            if (code <= OP_B_CZERO_NEZ) {
                return this->regs->hasZicond();
            }
            return false;
        }

        static unsigned_T zext32(unsigned_T value) { return value & 0xFFFFFFFFULL; }

        static unsigned_T sext32(std::uint32_t value) {
            return static_cast<unsigned_T>(static_cast<signed_T>(static_cast<std::int32_t>(value)));
        }

        static unsigned_T rotateLeft(unsigned_T value, unsigned amount) {
            return amount == 0 ? value : static_cast<unsigned_T>((value << amount) | (value >> (XLEN - amount)));
        }

        static std::uint32_t rotateLeft32(std::uint32_t value, unsigned amount) {
            return amount == 0 ? value : (value << amount) | (value >> (32 - amount));
        }

        /* The builtins are undefined for 0: the instructions give the width */
        static unsigned_T countLeadingZeros(std::uint64_t value, unsigned width) {
            if (value == 0) {
                return width;
            }
            return static_cast<unsigned_T>(__builtin_clzll(value) - (64 - width));
        }

        static unsigned_T countTrailingZeros(std::uint64_t value, unsigned width) {
            if (value == 0) {
                return width;
            }
            return static_cast<unsigned_T>(__builtin_ctzll(value));
        }

        static unsigned_T popCount(std::uint64_t value) {
            return static_cast<unsigned_T>(__builtin_popcountll(value));
        }

        /**
         * @brief Not used: decode() reads the fields it needs
         */
        [[nodiscard]] inline unsigned_T opcode() const override {
            return static_cast<unsigned_T>(this->m_instr.range(6, 0));
        }
    };
}

#endif
