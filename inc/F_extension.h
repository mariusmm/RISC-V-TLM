/*!
 \file F_extension.h
 \brief F and D extensions: single- and double-precision floating point
 \date December 2026
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef F_EXTENSION__H
#define F_EXTENSION__H

#include <cstdint>

#include "systemc"

#include "extension_base.h"
#include "Registers.h"

extern "C" {
#include "softfloat.h"
}

namespace riscv_tlm {

    typedef enum {
        OP_FP_FLW,
        OP_FP_FLD,
        OP_FP_FSW,
        OP_FP_FSD,
        OP_FP_FMADD,
        OP_FP_FMSUB,
        OP_FP_FNMSUB,
        OP_FP_FNMADD,
        OP_FP_FADD,
        OP_FP_FSUB,
        OP_FP_FMUL,
        OP_FP_FDIV,
        OP_FP_FSQRT,
        OP_FP_FSGNJ,
        OP_FP_FSGNJN,
        OP_FP_FSGNJX,
        OP_FP_FMIN,
        OP_FP_FMAX,
        OP_FP_FCVT_S_D,
        OP_FP_FCVT_D_S,
        OP_FP_FEQ,
        OP_FP_FLT,
        OP_FP_FLE,
        OP_FP_FCVT_W,       /* float to integer: W, WU, L, LU */
        OP_FP_FCVT_WU,
        OP_FP_FCVT_L,
        OP_FP_FCVT_LU,
        OP_FP_FCVT_F_W,     /* integer to float */
        OP_FP_FCVT_F_WU,
        OP_FP_FCVT_F_L,
        OP_FP_FCVT_F_LU,
        OP_FP_FMV_X_F,      /* FMV.X.W, FMV.X.D */
        OP_FP_FCLASS,
        OP_FP_FMV_F_X,      /* FMV.W.X, FMV.D.X */
        OP_FP_ERROR
    } op_FP_Codes;

    /**
     * @brief The instruction is in an F/D major opcode (LOAD-FP, STORE-FP, the fused multiply-adds
     * or OP-FP): used to explain an illegal instruction when the FPU is not enabled
     */
    inline bool isFpOpcode(std::uint32_t instr) {
        switch (instr & 0x7F) {
            case 0b0000111:
            case 0b0100111:
            case 0b1000011:
            case 0b1000111:
            case 0b1001011:
            case 0b1001111:
            case 0b1010011:
                return true;
            default:
                return false;
        }
    }

    /**
     * @brief Single precision for the generic code below: SoftFloat functions and bit layout
     */
    struct FpSingle {
        using F = float32_t;
        using U = std::uint32_t;
        static constexpr int FRAC_BITS = 23;
        static constexpr U EXP_MAX = 0xFF;
        static constexpr U SIGN = 0x80000000U;
        static constexpr U CANONICAL_NAN = 0x7FC00000U;

        static F make(U bits) { F f; f.v = bits; return f; }
        static F add(F a, F b) { return f32_add(a, b); }
        static F sub(F a, F b) { return f32_sub(a, b); }
        static F mul(F a, F b) { return f32_mul(a, b); }
        static F div(F a, F b) { return f32_div(a, b); }
        static F sqrt(F a) { return f32_sqrt(a); }
        static F mulAdd(F a, F b, F c) { return f32_mulAdd(a, b, c); }
        static bool eq(F a, F b) { return f32_eq(a, b); }
        static bool lt(F a, F b) { return f32_lt(a, b); }
        static bool le(F a, F b) { return f32_le(a, b); }
        static bool ltQuiet(F a, F b) { return f32_lt_quiet(a, b); }
        static bool isSignalingNaN(F a) { return f32_isSignalingNaN(a); }
        static std::int32_t toI32(F a, std::uint8_t rm) { return f32_to_i32(a, rm, true); }
        static std::uint32_t toUI32(F a, std::uint8_t rm) { return f32_to_ui32(a, rm, true); }
        static std::int64_t toI64(F a, std::uint8_t rm) { return f32_to_i64(a, rm, true); }
        static std::uint64_t toUI64(F a, std::uint8_t rm) { return f32_to_ui64(a, rm, true); }
        static F fromI32(std::int32_t v) { return i32_to_f32(v); }
        static F fromUI32(std::uint32_t v) { return ui32_to_f32(v); }
        static F fromI64(std::int64_t v) { return i64_to_f32(v); }
        static F fromUI64(std::uint64_t v) { return ui64_to_f32(v); }
    };

    /**
     * @brief Double precision for the generic code below
     */
    struct FpDouble {
        using F = float64_t;
        using U = std::uint64_t;
        static constexpr int FRAC_BITS = 52;
        static constexpr U EXP_MAX = 0x7FF;
        static constexpr U SIGN = 0x8000000000000000ULL;
        static constexpr U CANONICAL_NAN = 0x7FF8000000000000ULL;

        static F make(U bits) { F f; f.v = bits; return f; }
        static F add(F a, F b) { return f64_add(a, b); }
        static F sub(F a, F b) { return f64_sub(a, b); }
        static F mul(F a, F b) { return f64_mul(a, b); }
        static F div(F a, F b) { return f64_div(a, b); }
        static F sqrt(F a) { return f64_sqrt(a); }
        static F mulAdd(F a, F b, F c) { return f64_mulAdd(a, b, c); }
        static bool eq(F a, F b) { return f64_eq(a, b); }
        static bool lt(F a, F b) { return f64_lt(a, b); }
        static bool le(F a, F b) { return f64_le(a, b); }
        static bool ltQuiet(F a, F b) { return f64_lt_quiet(a, b); }
        static bool isSignalingNaN(F a) { return f64_isSignalingNaN(a); }
        static std::int32_t toI32(F a, std::uint8_t rm) { return f64_to_i32(a, rm, true); }
        static std::uint32_t toUI32(F a, std::uint8_t rm) { return f64_to_ui32(a, rm, true); }
        static std::int64_t toI64(F a, std::uint8_t rm) { return f64_to_i64(a, rm, true); }
        static std::uint64_t toUI64(F a, std::uint8_t rm) { return f64_to_ui64(a, rm, true); }
        static F fromI32(std::int32_t v) { return i32_to_f64(v); }
        static F fromUI32(std::uint32_t v) { return ui32_to_f64(v); }
        static F fromI64(std::int64_t v) { return i64_to_f64(v); }
        static F fromUI64(std::uint64_t v) { return ui64_to_f64(v); }
    };

    /**
     * @brief F and D instructions (32-bit encodings). The compressed FP loads and stores are in
     * C_extension.
     *
     * The arithmetic is Berkeley SoftFloat with its RISC-V specialisation: IEEE 754 rounding
     * and exception flags, the canonical NaN, and the RISC-V results of out-of-range conversions.
     */
    template<typename T>
    class FP_extension : public extension_base<T> {
    public:

        using extension_base<T>::extension_base;

        using signed_T = typename std::make_signed<T>::type;
        using unsigned_T = typename std::make_unsigned<T>::type;

        [[nodiscard]] unsigned_T opcode() const override {
            return static_cast<unsigned_T>(this->m_instr.range(6, 0));
        }

        /**
         * @brief Decode an FP instruction of the configured extensions
         * @return OP_FP_ERROR when it is not one (or its format is not implemented)
         */
        [[nodiscard]] op_FP_Codes decode() const {
            if (!this->regs->hasF()) {
                return OP_FP_ERROR;
            }
            const bool has_d = this->regs->hasD();
            const unsigned funct3 = this->get_funct3();

            switch (opcode()) {
                case 0b0000111:     /* LOAD-FP */
                    if (funct3 == 0b010) {
                        return OP_FP_FLW;
                    }
                    return (funct3 == 0b011 && has_d) ? OP_FP_FLD : OP_FP_ERROR;
                case 0b0100111:     /* STORE-FP */
                    if (funct3 == 0b010) {
                        return OP_FP_FSW;
                    }
                    return (funct3 == 0b011 && has_d) ? OP_FP_FSD : OP_FP_ERROR;
                case 0b1000011:
                    return formatImplemented() ? OP_FP_FMADD : OP_FP_ERROR;
                case 0b1000111:
                    return formatImplemented() ? OP_FP_FMSUB : OP_FP_ERROR;
                case 0b1001011:
                    return formatImplemented() ? OP_FP_FNMSUB : OP_FP_ERROR;
                case 0b1001111:
                    return formatImplemented() ? OP_FP_FNMADD : OP_FP_ERROR;
                case 0b1010011:     /* OP-FP */
                    return formatImplemented() ? decodeOpFp() : OP_FP_ERROR;
                default:
                    return OP_FP_ERROR;
            }
        }

        /**
         * @brief Execute a decoded FP instruction
         * @return true if the PC must be advanced (it did not trap)
         */
        bool exec_instruction(Instruction & /* inst */, op_FP_Codes code) {
            if (!this->regs->fpEnabled()) {
                /* mstatus.FS = Off: every FP instruction is illegal */
                return this->NOP();
            }
            if (isDouble(code)) {
                return execFormat<FpDouble>(code);
            }
            return execFormat<FpSingle>(code);
        }

    private:
        static constexpr std::uint8_t RM_DYNAMIC = 0b111;

        [[nodiscard]] unsigned get_rs3() const { return this->m_instr.range(31, 27); }

        /** Bits 26:25: 00 single, 01 double; 10 (half) and 11 (quad) are not implemented */
        [[nodiscard]] unsigned fmt() const { return this->m_instr.range(26, 25); }

        [[nodiscard]] bool formatImplemented() const {
            return fmt() == 0b00 || (fmt() == 0b01 && this->regs->hasD());
        }

        /** The format of the operands of the instruction (FCVT.S.D reads a double) */
        [[nodiscard]] bool isDouble(op_FP_Codes code) const {
            switch (code) {
                case OP_FP_FLW:
                case OP_FP_FSW:
                    return false;
                case OP_FP_FLD:
                case OP_FP_FSD:
                    return true;
                case OP_FP_FCVT_S_D:
                    return true;
                case OP_FP_FCVT_D_S:
                    return false;
                default:
                    return fmt() == 0b01;
            }
        }

        [[nodiscard]] op_FP_Codes decodeOpFp() const {
            constexpr bool rv64 = sizeof(T) == 8;
            const unsigned funct5 = this->m_instr.range(31, 27);
            const unsigned rs2 = this->get_rs2();
            const unsigned rm = this->get_funct3();
            const bool dbl = fmt() == 0b01;

            switch (funct5) {
                case 0b00000:
                    return OP_FP_FADD;
                case 0b00001:
                    return OP_FP_FSUB;
                case 0b00010:
                    return OP_FP_FMUL;
                case 0b00011:
                    return OP_FP_FDIV;
                case 0b01011:
                    return rs2 == 0 ? OP_FP_FSQRT : OP_FP_ERROR;
                case 0b00100:
                    switch (rm) {
                        case 0b000: return OP_FP_FSGNJ;
                        case 0b001: return OP_FP_FSGNJN;
                        case 0b010: return OP_FP_FSGNJX;
                        default: return OP_FP_ERROR;
                    }
                case 0b00101:
                    switch (rm) {
                        case 0b000: return OP_FP_FMIN;
                        case 0b001: return OP_FP_FMAX;
                        default: return OP_FP_ERROR;
                    }
                case 0b01000:
                    /* FCVT.S.D (fmt S, rs2 = D) and FCVT.D.S (fmt D, rs2 = S); needs D */
                    if (!dbl && rs2 == 0b00001 && this->regs->hasD()) {
                        return OP_FP_FCVT_S_D;
                    }
                    if (dbl && rs2 == 0b00000) {
                        return OP_FP_FCVT_D_S;
                    }
                    return OP_FP_ERROR;
                case 0b10100:
                    switch (rm) {
                        case 0b010: return OP_FP_FEQ;
                        case 0b001: return OP_FP_FLT;
                        case 0b000: return OP_FP_FLE;
                        default: return OP_FP_ERROR;
                    }
                case 0b11000:
                    switch (rs2) {
                        case 0b00000: return OP_FP_FCVT_W;
                        case 0b00001: return OP_FP_FCVT_WU;
                        case 0b00010: return rv64 ? OP_FP_FCVT_L : OP_FP_ERROR;
                        case 0b00011: return rv64 ? OP_FP_FCVT_LU : OP_FP_ERROR;
                        default: return OP_FP_ERROR;
                    }
                case 0b11010:
                    switch (rs2) {
                        case 0b00000: return OP_FP_FCVT_F_W;
                        case 0b00001: return OP_FP_FCVT_F_WU;
                        case 0b00010: return rv64 ? OP_FP_FCVT_F_L : OP_FP_ERROR;
                        case 0b00011: return rv64 ? OP_FP_FCVT_F_LU : OP_FP_ERROR;
                        default: return OP_FP_ERROR;
                    }
                case 0b11100:
                    if (rs2 != 0) {
                        return OP_FP_ERROR;
                    }
                    if (rm == 0b000) {
                        /* FMV.X.D only on RV64 */
                        return (!dbl || rv64) ? OP_FP_FMV_X_F : OP_FP_ERROR;
                    }
                    return rm == 0b001 ? OP_FP_FCLASS : OP_FP_ERROR;
                case 0b11110:
                    if (rs2 != 0 || rm != 0b000) {
                        return OP_FP_ERROR;
                    }
                    return (!dbl || rv64) ? OP_FP_FMV_F_X : OP_FP_ERROR;
                default:
                    return OP_FP_ERROR;
            }
        }

        /** Read an operand of the format: single precision is NaN-unboxed */
        template<typename Fmt>
        typename Fmt::F readF(unsigned reg) const {
            if constexpr (sizeof(typename Fmt::U) == 4) {
                return Fmt::make(this->regs->getF32(reg));
            } else {
                return Fmt::make(this->regs->getFRaw(reg));
            }
        }

        /** Write a result of the format: single precision is NaN-boxed */
        template<typename Fmt>
        void writeF(unsigned reg, typename Fmt::F value) {
            if constexpr (sizeof(typename Fmt::U) == 4) {
                this->regs->setF32(reg, value.v);
            } else {
                this->regs->setFRaw(reg, value.v);
            }
        }

        /** Integer result to rd: 32-bit results are sign-extended to XLEN */
        void writeX32(unsigned reg, std::uint32_t value) {
            this->regs->setValue(reg, static_cast<T>(static_cast<signed_T>(static_cast<std::int32_t>(value))));
        }

        /**
         * @brief Rounding mode of the instruction (rm field, or frm when it is dynamic)
         * @return false, after raising an illegal-instruction exception, for a reserved mode
         */
        bool setRoundingMode() {
            unsigned rm = this->get_funct3();
            if (rm == RM_DYNAMIC) {
                rm = this->regs->getFrm();
            }
            if (rm > 4) {
                this->RaiseException(Exception_cause::ILLEGAL_INSTRUCTION, this->m_instr.to_uint());
                return false;
            }
            /* SoftFloat uses the RISC-V encoding: RNE, RTZ, RDN, RUP, RMM */
            softfloat_roundingMode = static_cast<std::uint_fast8_t>(rm);
            return true;
        }

        template<typename Fmt>
        static bool isNaN(typename Fmt::F a) {
            return ((a.v >> Fmt::FRAC_BITS) & Fmt::EXP_MAX) == Fmt::EXP_MAX
                   && (a.v & ((static_cast<typename Fmt::U>(1) << Fmt::FRAC_BITS) - 1)) != 0;
        }

        /** FCLASS: one bit set, for -inf, -normal, -subnormal, -0, +0, +subnormal, +normal, +inf, sNaN, qNaN */
        template<typename Fmt>
        static unsigned classify(typename Fmt::F a) {
            using U = typename Fmt::U;
            const bool negative = (a.v & Fmt::SIGN) != 0;
            const U exponent = (a.v >> Fmt::FRAC_BITS) & Fmt::EXP_MAX;
            const U fraction = a.v & ((static_cast<U>(1) << Fmt::FRAC_BITS) - 1);
            unsigned bit;
            if (exponent == Fmt::EXP_MAX) {
                if (fraction == 0) {
                    bit = negative ? 0 : 7;
                } else {
                    bit = ((fraction >> (Fmt::FRAC_BITS - 1)) & 1) ? 9 : 8;
                }
            } else if (exponent == 0) {
                if (fraction == 0) {
                    bit = negative ? 3 : 4;
                } else {
                    bit = negative ? 2 : 5;
                }
            } else {
                bit = negative ? 1 : 6;
            }
            return 1U << bit;
        }

        /**
         * @brief FMIN/FMAX (IEEE 754-2019 minimumNumber/maximumNumber): a NaN operand gives the
         * other one, two NaNs the canonical NaN; -0 is less than +0; a signaling NaN sets NV
         */
        template<typename Fmt>
        static typename Fmt::F minMax(typename Fmt::F a, typename Fmt::F b, bool max) {
            if (Fmt::isSignalingNaN(a) || Fmt::isSignalingNaN(b)) {
                softfloat_exceptionFlags |= softfloat_flag_invalid;
            }
            const bool a_nan = isNaN<Fmt>(a);
            const bool b_nan = isNaN<Fmt>(b);
            if (a_nan && b_nan) {
                return Fmt::make(Fmt::CANONICAL_NAN);
            }
            if (a_nan) {
                return b;
            }
            if (b_nan) {
                return a;
            }
            const bool a_less = Fmt::ltQuiet(a, b) || ((a.v & Fmt::SIGN) != 0 && (b.v & Fmt::SIGN) == 0);
            return (a_less != max) ? a : b;
        }

        template<typename Fmt>
        bool execFormat(op_FP_Codes code) {
            using F = typename Fmt::F;
            using U = typename Fmt::U;
            const unsigned rd = this->get_rd();
            const unsigned rs1 = this->get_rs1();
            const unsigned rs2 = this->get_rs2();

            softfloat_exceptionFlags = 0;

            switch (code) {
                case OP_FP_FLW:
                case OP_FP_FLD:
                    return execLoad(code == OP_FP_FLD);
                case OP_FP_FSW:
                case OP_FP_FSD:
                    return execStore(code == OP_FP_FSD);

                case OP_FP_FMADD:
                case OP_FP_FMSUB:
                case OP_FP_FNMSUB:
                case OP_FP_FNMADD: {
                    if (!setRoundingMode()) {
                        return false;
                    }
                    F a = readF<Fmt>(rs1);
                    F b = readF<Fmt>(rs2);
                    F c = readF<Fmt>(get_rs3());
                    /* FMSUB: a*b - c; FNMSUB: -(a*b) + c; FNMADD: -(a*b) - c */
                    if (code == OP_FP_FMSUB || code == OP_FP_FNMADD) {
                        c.v ^= Fmt::SIGN;
                    }
                    if (code == OP_FP_FNMSUB || code == OP_FP_FNMADD) {
                        a.v ^= Fmt::SIGN;
                    }
                    writeF<Fmt>(rd, Fmt::mulAdd(a, b, c));
                    break;
                }

                case OP_FP_FADD:
                case OP_FP_FSUB:
                case OP_FP_FMUL:
                case OP_FP_FDIV: {
                    if (!setRoundingMode()) {
                        return false;
                    }
                    F a = readF<Fmt>(rs1);
                    F b = readF<Fmt>(rs2);
                    F r;
                    if (code == OP_FP_FADD) {
                        r = Fmt::add(a, b);
                    } else if (code == OP_FP_FSUB) {
                        r = Fmt::sub(a, b);
                    } else if (code == OP_FP_FMUL) {
                        r = Fmt::mul(a, b);
                    } else {
                        r = Fmt::div(a, b);
                    }
                    writeF<Fmt>(rd, r);
                    break;
                }
                case OP_FP_FSQRT:
                    if (!setRoundingMode()) {
                        return false;
                    }
                    writeF<Fmt>(rd, Fmt::sqrt(readF<Fmt>(rs1)));
                    break;

                case OP_FP_FSGNJ:
                case OP_FP_FSGNJN:
                case OP_FP_FSGNJX: {
                    U a = readF<Fmt>(rs1).v;
                    U b = readF<Fmt>(rs2).v;
                    U sign;
                    if (code == OP_FP_FSGNJ) {
                        sign = b & Fmt::SIGN;
                    } else if (code == OP_FP_FSGNJN) {
                        sign = ~b & Fmt::SIGN;
                    } else {
                        sign = (a ^ b) & Fmt::SIGN;
                    }
                    writeF<Fmt>(rd, Fmt::make((a & ~Fmt::SIGN) | sign));
                    break;
                }
                case OP_FP_FMIN:
                case OP_FP_FMAX:
                    writeF<Fmt>(rd, minMax<Fmt>(readF<Fmt>(rs1), readF<Fmt>(rs2), code == OP_FP_FMAX));
                    break;

                case OP_FP_FCVT_S_D:
                    if (!setRoundingMode()) {
                        return false;
                    }
                    this->regs->setF32(rd, f64_to_f32(readF<FpDouble>(rs1)).v);
                    break;
                case OP_FP_FCVT_D_S:
                    if (!setRoundingMode()) {
                        return false;
                    }
                    this->regs->setFRaw(rd, f32_to_f64(readF<FpSingle>(rs1)).v);
                    break;

                case OP_FP_FEQ:
                case OP_FP_FLT:
                case OP_FP_FLE: {
                    F a = readF<Fmt>(rs1);
                    F b = readF<Fmt>(rs2);
                    bool r;
                    if (code == OP_FP_FEQ) {
                        r = Fmt::eq(a, b);      /* quiet: NV only for a signaling NaN */
                    } else if (code == OP_FP_FLT) {
                        r = Fmt::lt(a, b);      /* signaling: NV for any NaN */
                    } else {
                        r = Fmt::le(a, b);
                    }
                    this->regs->setValue(rd, r ? 1 : 0);
                    break;
                }

                case OP_FP_FCVT_W:
                case OP_FP_FCVT_WU:
                case OP_FP_FCVT_L:
                case OP_FP_FCVT_LU: {
                    if (!setRoundingMode()) {
                        return false;
                    }
                    F a = readF<Fmt>(rs1);
                    auto rm = static_cast<std::uint8_t>(softfloat_roundingMode);
                    if (code == OP_FP_FCVT_W) {
                        writeX32(rd, static_cast<std::uint32_t>(Fmt::toI32(a, rm)));
                    } else if (code == OP_FP_FCVT_WU) {
                        writeX32(rd, Fmt::toUI32(a, rm));
                    } else if (code == OP_FP_FCVT_L) {
                        this->regs->setValue(rd, static_cast<T>(Fmt::toI64(a, rm)));
                    } else {
                        this->regs->setValue(rd, static_cast<T>(Fmt::toUI64(a, rm)));
                    }
                    break;
                }
                case OP_FP_FCVT_F_W:
                case OP_FP_FCVT_F_WU:
                case OP_FP_FCVT_F_L:
                case OP_FP_FCVT_F_LU: {
                    if (!setRoundingMode()) {
                        return false;
                    }
                    T x = this->regs->getValue(rs1);
                    F r;
                    if (code == OP_FP_FCVT_F_W) {
                        r = Fmt::fromI32(static_cast<std::int32_t>(x));
                    } else if (code == OP_FP_FCVT_F_WU) {
                        r = Fmt::fromUI32(static_cast<std::uint32_t>(x));
                    } else if (code == OP_FP_FCVT_F_L) {
                        r = Fmt::fromI64(static_cast<std::int64_t>(x));
                    } else {
                        r = Fmt::fromUI64(static_cast<std::uint64_t>(x));
                    }
                    writeF<Fmt>(rd, r);
                    break;
                }

                case OP_FP_FMV_X_F:
                    /* The raw bits, not NaN-unboxed: FMV.X.W sign-extends the low 32 bits */
                    if constexpr (sizeof(U) == 4) {
                        writeX32(rd, static_cast<std::uint32_t>(this->regs->getFRaw(rs1)));
                    } else {
                        this->regs->setValue(rd, static_cast<T>(this->regs->getFRaw(rs1)));
                    }
                    break;
                case OP_FP_FCLASS:
                    this->regs->setValue(rd, static_cast<T>(classify<Fmt>(readF<Fmt>(rs1))));
                    break;
                case OP_FP_FMV_F_X:
                    if constexpr (sizeof(U) == 4) {
                        this->regs->setF32(rd, static_cast<std::uint32_t>(this->regs->getValue(rs1)));
                    } else {
                        this->regs->setFRaw(rd, static_cast<std::uint64_t>(this->regs->getValue(rs1)));
                    }
                    break;

                [[unlikely]] default:
                    return this->NOP();
            }

            this->regs->accrueFpFlags(softfloat_exceptionFlags);
            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. FP op {} rd {} rs1 {} rs2 {} flags 0x{:x}",
                            sc_core::sc_time_stamp().value(), this->regs->getPC(), static_cast<int>(code), rd,
                            rs1, rs2, static_cast<unsigned>(softfloat_exceptionFlags));
            return true;
        }

        /** FLW/FLD: rd = mem[rs1 + imm]; FLW NaN-boxes the value */
        bool execLoad(bool dbl) {
            const unsigned rd = this->get_rd();
            const unsigned rs1 = this->get_rs1();
            auto imm = static_cast<signed_T>(static_cast<std::int32_t>(this->m_instr.to_uint()) >> 20);
            unsigned_T mem_addr = static_cast<unsigned_T>(this->regs->getValue(rs1)) + static_cast<unsigned_T>(imm);
            const unsigned size = dbl ? 8 : 4;

            if ((mem_addr % size) != 0) {
                this->RaiseException(Exception_cause::LOAD_ADDR_MISALIGN, static_cast<std::uint64_t>(mem_addr));
                return false;
            }
            std::uint64_t data = static_cast<std::uint32_t>(this->mem_intf->readDataMem(mem_addr, 4));
            if (dbl) {
                data |= static_cast<std::uint64_t>(static_cast<std::uint32_t>(this->mem_intf->readDataMem(mem_addr + 4, 4))) << 32;
                this->regs->setFRaw(rd, data);
            } else {
                this->regs->setF32(rd, static_cast<std::uint32_t>(data));
            }
            this->perf->dataMemoryRead();
            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. {}: 0x{:x} -> f{:d}(0x{:x})", sc_core::sc_time_stamp().value(),
                            this->regs->getPC(), dbl ? "FLD" : "FLW", mem_addr, rd, data);
            return true;
        }

        /** FSW/FSD: mem[rs1 + imm] = rs2 (the raw low 32 bits for FSW) */
        bool execStore(bool dbl) {
            const unsigned rs1 = this->get_rs1();
            const unsigned rs2 = this->get_rs2();
            std::uint32_t imm_bits = (static_cast<std::uint32_t>(this->m_instr.range(31, 25)) << 5)
                                     | static_cast<std::uint32_t>(this->m_instr.range(11, 7));
            /* Sign-extend the 12-bit immediate */
            auto imm = static_cast<signed_T>(static_cast<std::int32_t>(imm_bits << 20) >> 20);
            unsigned_T mem_addr = static_cast<unsigned_T>(this->regs->getValue(rs1)) + static_cast<unsigned_T>(imm);
            const unsigned size = dbl ? 8 : 4;

            if ((mem_addr % size) != 0) {
                this->RaiseException(Exception_cause::STORE_AMO_ADDR_MISALIGN, static_cast<std::uint64_t>(mem_addr));
                return false;
            }
            std::uint64_t data = this->regs->getFRaw(rs2);
            this->mem_intf->writeDataMem(mem_addr, static_cast<std::uint32_t>(data), 4);
            if (dbl) {
                this->mem_intf->writeDataMem(mem_addr + 4, static_cast<std::uint32_t>(data >> 32), 4);
            }
            this->perf->dataMemoryWrite();
            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. {}: f{:d}(0x{:x}) -> 0x{:x}", sc_core::sc_time_stamp().value(),
                            this->regs->getPC(), dbl ? "FSD" : "FSW", rs2, data, mem_addr);
            return true;
        }
    };
}

#endif
