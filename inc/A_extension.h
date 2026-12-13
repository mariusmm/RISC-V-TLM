/*!
 \file A_extension.h
 \brief Implement A extensions part of the RISC-V
 \author Màrius Montón
 \date December 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef A_EXTENSION__H
#define A_EXTENSION__H

#include "systemc"


#include "Registers.h"
#include "MemoryInterface.h"
#include "extension_base.h"

namespace riscv_tlm {

    typedef enum {
        OP_A_LR,
        OP_A_SC,
        OP_A_AMOSWAP,
        OP_A_AMOADD,
        OP_A_AMOXOR,
        OP_A_AMOAND,
        OP_A_AMOOR,
        OP_A_AMOMIN,
        OP_A_AMOMAX,
        OP_A_AMOMINU,
        OP_A_AMOMAXU,

        OP_A_ERROR
    } op_A_Codes;

    typedef enum {
        A_LR = 0b00010,
        A_SC = 0b00011,
        A_AMOSWAP = 0b00001,
        A_AMOADD = 0b00000,
        A_AMOXOR = 0b00100,
        A_AMOAND = 0b01100,
        A_AMOOR = 0b01000,
        A_AMOMIN = 0b10000,
        A_AMOMAX = 0b10100,
        A_AMOMINU = 0b11000,
        A_AMOMAXU = 0b11100,
    } A_Codes;

/**
 * @brief Instruction decoding and fields access
 */
    template<typename T>
    class A_extension : public extension_base<T> {
    public:

        /**
         * @brief Constructor, same as base class
         */
        using extension_base<T>::extension_base;

        using signed_T = typename std::make_signed<T>::type;
        using unsigned_T = typename std::make_unsigned<T>::type;

        /**
         * @brief Access to opcode field
         * @return return opcode field
         */
        inline unsigned_T opcode() const override {
            return static_cast<unsigned_T>(this->m_instr.range(31, 27));
        }

        /**
         * @brief Decodes opcode of instruction
         * @return opcode of instruction
         */
        op_A_Codes decode() const {
            /* AMO opcode only (the width is checked when the instruction executes) */
            if (this->m_instr.range(6, 0) != 0b0101111) {
                return OP_A_ERROR;
            }

            switch (opcode()) {
                case A_LR:
                    return OP_A_LR;
                    break;
                case A_SC:
                    return OP_A_SC;
                    break;
                case A_AMOSWAP:
                    return OP_A_AMOSWAP;
                    break;
                case A_AMOADD:
                    return OP_A_AMOADD;
                    break;
                case A_AMOXOR:
                    return OP_A_AMOXOR;
                    break;
                case A_AMOAND:
                    return OP_A_AMOAND;
                    break;
                case A_AMOOR:
                    return OP_A_AMOOR;
                    break;
                case A_AMOMIN:
                    return OP_A_AMOMIN;
                    break;
                case A_AMOMAX:
                    return OP_A_AMOMAX;
                    break;
                case A_AMOMINU:
                    return OP_A_AMOMINU;
                    break;
                case A_AMOMAXU:
                    return OP_A_AMOMAXU;
                    break;
                    [[unlikely]] default:
                    return OP_A_ERROR;
                    break;

            }

            return OP_A_ERROR;
        }

        inline void dump() const override {
            std::cout << std::hex << "0x" << this->m_instr << std::dec << std::endl;
        }

        bool Exec_A_LR() {
            unsigned int size;
            if (!get_width(size)) {
                return false;
            }

            unsigned int rd = this->get_rd();
            unsigned int rs1 = this->get_rs1();

            if (this->get_rs2() != 0) {
                this->RaiseException(Exception_cause::ILLEGAL_INSTRUCTION, this->m_instr.to_uint());
                return false;
            }

            std::uint64_t mem_addr = this->regs->getValue(rs1);
            if ((mem_addr % size) != 0) {
                this->RaiseException(Exception_cause::LOAD_ADDR_MISALIGN, mem_addr);
                return false;
            }

            std::uint64_t data = load(mem_addr, size);
            this->regs->setValue(rd, sign_extend(data, size));

            reservation_valid = true;
            reservation_address = mem_addr;

            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. A.LR.{}: x{:d}(0x{:x}) -> x{:d}(0x{:x})",
                                          sc_core::sc_time_stamp().value(), this->regs->getPC(),
                                          size == 8 ? 'D' : 'W', rs1, mem_addr, rd, data);

            return true;
        }

        bool Exec_A_SC() {
            unsigned int size;
            if (!get_width(size)) {
                return false;
            }

            unsigned int rd = this->get_rd();
            unsigned int rs1 = this->get_rs1();
            unsigned int rs2 = this->get_rs2();

            std::uint64_t mem_addr = this->regs->getValue(rs1);
            if ((mem_addr % size) != 0) {
                this->RaiseException(Exception_cause::STORE_AMO_ADDR_MISALIGN, mem_addr);
                return false;
            }

            std::uint64_t data = this->regs->getValue(rs2);
            bool success = reservation_valid && (reservation_address == mem_addr);
            /* Every SC clears the reservation, whether it succeeds or not */
            reservation_valid = false;

            if (success) {
                store(mem_addr, data, size);
            } else {
                /* A failed SC still checks the address as a store (page fault, access fault):
                   a trap leaves rd unchanged, as in the reference model */
                this->mem_intf->readDataMem(mem_addr, 4, AccessType::Store);
            }
            this->regs->setValue(rd, success ? 0 : 1);  /* 0 on success */

            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. A.SC.{}: (0x{:x}) <- x{:d}(0x{:x}) {}",
                                          sc_core::sc_time_stamp().value(), this->regs->getPC(),
                                          size == 8 ? 'D' : 'W', mem_addr, rs2, data,
                                          success ? "ok" : "failed");

            return true;
        }

        bool Exec_A_AMOSWAP() {
            return exec_amo("AMOSWAP", [](std::uint64_t, std::uint64_t b, unsigned int) { return b; });
        }

        bool Exec_A_AMOADD() {
            return exec_amo("AMOADD", [](std::uint64_t a, std::uint64_t b, unsigned int) { return a + b; });
        }

        bool Exec_A_AMOXOR() {
            return exec_amo("AMOXOR", [](std::uint64_t a, std::uint64_t b, unsigned int) { return a ^ b; });
        }

        bool Exec_A_AMOAND() {
            return exec_amo("AMOAND", [](std::uint64_t a, std::uint64_t b, unsigned int) { return a & b; });
        }

        bool Exec_A_AMOOR() {
            return exec_amo("AMOOR", [](std::uint64_t a, std::uint64_t b, unsigned int) { return a | b; });
        }

        bool Exec_A_AMOMIN() {
            return exec_amo("AMOMIN", [](std::uint64_t a, std::uint64_t b, unsigned int size) {
                return as_signed(a, size) < as_signed(b, size) ? a : b;
            });
        }

        bool Exec_A_AMOMAX() {
            return exec_amo("AMOMAX", [](std::uint64_t a, std::uint64_t b, unsigned int size) {
                return as_signed(a, size) > as_signed(b, size) ? a : b;
            });
        }

        bool Exec_A_AMOMINU() {
            return exec_amo("AMOMINU", [](std::uint64_t a, std::uint64_t b, unsigned int size) {
                return as_unsigned(a, size) < as_unsigned(b, size) ? a : b;
            });
        }

        bool Exec_A_AMOMAXU() {
            return exec_amo("AMOMAXU", [](std::uint64_t a, std::uint64_t b, unsigned int size) {
                return as_unsigned(a, size) > as_unsigned(b, size) ? a : b;
            });
        }

        bool exec_instruction(Instruction &inst, op_A_Codes code) {
            bool PC_not_affected = true;

            this->setInstr(inst.getInstr());

            /* Each Exec_ returns false when it raised an exception (PC already set) */
            switch (code) {
                case OP_A_LR:
                    PC_not_affected = Exec_A_LR();
                    break;
                case OP_A_SC:
                    PC_not_affected = Exec_A_SC();
                    break;
                case OP_A_AMOSWAP:
                    PC_not_affected = Exec_A_AMOSWAP();
                    break;
                case OP_A_AMOADD:
                    PC_not_affected = Exec_A_AMOADD();
                    break;
                case OP_A_AMOXOR:
                    PC_not_affected = Exec_A_AMOXOR();
                    break;
                case OP_A_AMOAND:
                    PC_not_affected = Exec_A_AMOAND();
                    break;
                case OP_A_AMOOR:
                    PC_not_affected = Exec_A_AMOOR();
                    break;
                case OP_A_AMOMIN:
                    PC_not_affected = Exec_A_AMOMIN();
                    break;
                case OP_A_AMOMAX:
                    PC_not_affected = Exec_A_AMOMAX();
                    break;
                case OP_A_AMOMINU:
                    PC_not_affected = Exec_A_AMOMINU();
                    break;
                case OP_A_AMOMAXU:
                    PC_not_affected = Exec_A_AMOMAXU();
                    break;
                    [[unlikely]] default:
                    std::cout << "A instruction not implemented yet" << std::endl;
                    inst.dump();
                    this->NOP();
                    break;
            }

            return PC_not_affected;
        }

    private:
        /* Single reservation set for LR/SC (one hart) */
        bool reservation_valid = false;
        std::uint64_t reservation_address = 0;

        /**
         * @brief Access width from funct3: 4 bytes (.W) or 8 bytes (.D, RV64 only)
         * @return false (after raising an illegal-instruction exception) for any other funct3
         */
        bool get_width(unsigned int &size) {
            auto funct3 = this->m_instr.range(14, 12).to_uint();
            if (funct3 == 0b010) {
                size = 4;
                return true;
            }
            if (funct3 == 0b011 && sizeof(T) == 8) {
                size = 8;
                return true;
            }
            this->RaiseException(Exception_cause::ILLEGAL_INSTRUCTION, this->m_instr.to_uint());
            return false;
        }

        std::uint64_t load(std::uint64_t address, unsigned int size, AccessType type = AccessType::Load) {
            std::uint64_t data = static_cast<std::uint32_t>(this->mem_intf->readDataMem(address, 4, type));
            if (size == 8) {
                std::uint64_t high = static_cast<std::uint32_t>(this->mem_intf->readDataMem(address + 4, 4, type));
                data |= high << 32;
            }
            this->perf->dataMemoryRead();
            return data;
        }

        void store(std::uint64_t address, std::uint64_t data, unsigned int size) {
            this->mem_intf->writeDataMem(address, static_cast<std::uint32_t>(data), 4);
            if (size == 8) {
                this->mem_intf->writeDataMem(address + 4, static_cast<std::uint32_t>(data >> 32), 4);
            }
            this->perf->dataMemoryWrite();
        }

        /* .W values are sign-extended to XLEN */
        static T sign_extend(std::uint64_t value, unsigned int size) {
            if (size == 4) {
                return static_cast<T>(static_cast<std::int64_t>(static_cast<std::int32_t>(value)));
            }
            return static_cast<T>(value);
        }

        static std::int64_t as_signed(std::uint64_t value, unsigned int size) {
            return size == 4 ? static_cast<std::int32_t>(value) : static_cast<std::int64_t>(value);
        }

        static std::uint64_t as_unsigned(std::uint64_t value, unsigned int size) {
            return size == 4 ? static_cast<std::uint32_t>(value) : value;
        }

        /**
         * @brief Read-modify-write of one AMO: rd <- mem[rs1]; mem[rs1] <- op(mem[rs1], rs2)
         */
        template<typename Op>
        bool exec_amo(const char *name, Op op) {
            unsigned int size;
            if (!get_width(size)) {
                return false;
            }

            unsigned int rd = this->get_rd();
            unsigned int rs1 = this->get_rs1();
            unsigned int rs2 = this->get_rs2();

            std::uint64_t mem_addr = this->regs->getValue(rs1);
            if ((mem_addr % size) != 0) {
                this->RaiseException(Exception_cause::STORE_AMO_ADDR_MISALIGN, mem_addr);
                return false;
            }

            /* Read rs2 before writing rd: they may be the same register */
            std::uint64_t operand = this->regs->getValue(rs2);
            std::uint64_t old_value = load(mem_addr, size, AccessType::Store);   /* AMO: store permission */
            std::uint64_t new_value = op(old_value, operand, size);
            store(mem_addr, new_value, size);
            this->regs->setValue(rd, sign_extend(old_value, size));

            RISCV_TLM_DEBUG(this->logger, "{} ns. PC: 0x{:x}. A.{}.{}: (0x{:x}) 0x{:x} -> 0x{:x}, x{:d} <- 0x{:x}",
                                          sc_core::sc_time_stamp().value(), this->regs->getPC(), name,
                                          size == 8 ? 'D' : 'W', mem_addr, old_value, new_value, rd, old_value);

            return true;
        }
    };
}

#endif
