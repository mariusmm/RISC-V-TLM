/*!
 \file extension_base.h
 \brief Base class for ISA extensions
 \author Màrius Montón
 \date May 2020
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_EXTENSION_BASE_H_
#define INC_EXTENSION_BASE_H_

#include "systemc"

#include "Instruction.h"
#include "Registers.h"
#include "MemoryInterface.h"

#include "spdlog/spdlog.h"
#include "spdlog/sinks/basic_file_sink.h"

/**
 * @brief Debug trace that costs nothing when the logger is not at debug level
 *
 * spdlog checks the level inside debug(), but only after the arguments are evaluated
 * (sc_time_stamp(), register reads) and the call is made: on every instruction.
 */
#define RISCV_TLM_DEBUG(logger, ...)                                   \
    do {                                                               \
        if ((logger)->should_log(spdlog::level::debug)) [[unlikely]] { \
            (logger)->debug(__VA_ARGS__);                              \
        }                                                              \
    } while (0)

namespace riscv_tlm {

    /**
     * @brief The instruction word, with the part of the sc_uint<32> interface the decoders use
     * (range(), operator[], to_uint()), in plain integer operations
     *
     * sc_uint<32>::range() builds a temporary sub-reference object for every field access,
     * several times per instruction.
     */
    class InstrBits {
    public:
        explicit InstrBits(std::uint32_t word = 0) : value(word) {}

        InstrBits &operator=(std::uint32_t word) {
            value = word;
            return *this;
        }

        [[nodiscard]] std::uint32_t to_uint() const { return value; }

        /** Bits hi..lo (hi >= lo), right-aligned; the same type as sc_uint's (64 bits) */
        [[nodiscard]] std::uint64_t range(int hi, int lo) const { return (value >> lo) & mask(hi, lo); }

        [[nodiscard]] bool operator[](int bit) const { return ((value >> bit) & 1U) != 0; }

        /** Writable bits hi..lo */
        class RangeRef {
        public:
            RangeRef(std::uint32_t &word, int hi, int lo) : word(word), hi(hi), lo(lo) {}
            operator std::uint64_t() const { return (word >> lo) & mask(hi, lo); }
            [[nodiscard]] std::uint32_t to_uint() const { return static_cast<std::uint32_t>(*this); }
            RangeRef &operator=(std::uint64_t field) {
                std::uint32_t m = mask(hi, lo);
                word = (word & ~(m << lo)) | ((static_cast<std::uint32_t>(field) & m) << lo);
                return *this;
            }
        private:
            std::uint32_t &word;
            int hi;
            int lo;
        };

        /** Writable bit */
        class BitRef {
        public:
            BitRef(std::uint32_t &word, int bit) : word(word), bit(bit) {}
            operator bool() const { return ((word >> bit) & 1U) != 0; }
            BitRef &operator=(bool set) {
                word = (word & ~(1U << bit)) | (static_cast<std::uint32_t>(set) << bit);
                return *this;
            }
        private:
            std::uint32_t &word;
            int bit;
        };

        RangeRef range(int hi, int lo) { return {value, hi, lo}; }

        BitRef operator[](int bit) { return {value, bit}; }

    private:
        static std::uint32_t mask(int hi, int lo) {
            int width = hi - lo + 1;
            return width >= 32 ? 0xFFFFFFFFU : ((1U << width) - 1U);
        }

        std::uint32_t value;
    };

    inline std::ostream &operator<<(std::ostream &os, const InstrBits &bits) { return os << bits.to_uint(); }

    typedef enum {
        INSTRUCTION_MISALIGN = 0,
        INSTRUCTION_ACCESS = 1,
        ILLEGAL_INSTRUCTION = 2,
        BREAKPOINT = 3,
        BREAK = 3,
        LOAD_ADDR_MISALIGN = 4,
        LOAD_ACCESS_FAULT = 5,
        STORE_AMO_ADDR_MISALIGN = 6,
        STORE_AMO_ACCESS_FAULT = 7,
        CALL_FROM_U_MODE = 8,
        CALL_FROM_S_MODE = 9,
        CALL_FROM_M_MODE = 11,
        INSTRUCTION_PAGE_FAULT = 12,
        LOAD_PAGE_FAULT = 13,
        STORE_AMO_PAGE_FAULT = 15,
    } Exception_cause;

    template<typename T>
    class extension_base {

        using signed_T = typename std::make_signed<T>::type;
        using unsigned_T = typename std::make_unsigned<T>::type;

    public:
        extension_base(const T &instr, Registers<T> *register_bank,
                       MemoryInterface *mem_interface) :
                m_instr(instr), regs(register_bank), mem_intf(mem_interface) {

            perf = Performance::getInstance();
            logger = spdlog::get("my_logger");
        }

        virtual ~extension_base() = default;

        void setInstr(std::uint32_t p_instr) {
            m_instr = p_instr;
        }

        void RaiseException(Exception_cause cause, std::uint64_t mtval_or_inst = 0) const {
            T current_pc = regs->getPC();
            T tval = 0;

            switch (cause) {
                case Exception_cause::ILLEGAL_INSTRUCTION:     /* instruction word */
                    /* A compressed instruction is 16 bits: the upper half fetched with it is the next one */
                    tval = static_cast<T>((mtval_or_inst & 0x3) == 0x3 ? mtval_or_inst : mtval_or_inst & 0xFFFF);
                    break;
                case Exception_cause::LOAD_ADDR_MISALIGN:      /* faulting address */
                case Exception_cause::STORE_AMO_ADDR_MISALIGN:
                case Exception_cause::LOAD_ACCESS_FAULT:
                case Exception_cause::STORE_AMO_ACCESS_FAULT:
                case Exception_cause::INSTRUCTION_ACCESS:
                case Exception_cause::INSTRUCTION_MISALIGN:
                case Exception_cause::INSTRUCTION_PAGE_FAULT:
                case Exception_cause::LOAD_PAGE_FAULT:
                case Exception_cause::STORE_AMO_PAGE_FAULT:
                    tval = static_cast<T>(mtval_or_inst);
                    break;
                case Exception_cause::BREAK:
                    /* embedded profile: EBREAK ends the run; linux: an ordinary breakpoint trap */
                    if (!regs->hasSupervisor()) {
                        sc_core::sc_stop();
                    }
                    break;
                default:
                    break;
            }

            regs->enterTrap(static_cast<T>(cause), false, tval);

            RISCV_TLM_DEBUG(logger, "{} ns. PC: 0x{:x}. Exception {}! new PC 0x{:x} ", sc_core::sc_time_stamp().value(),
                                    current_pc, static_cast<int>(cause), regs->getPC());
        }

        /**
         * @brief Unknown instruction
         * @return true if the PC must still be advanced
         *
         * embedded profile: stops the simulation (as before); linux profile: illegal-instruction
         * exception, as an operating system expects.
         */
        bool NOP() {
            if (regs->hasSupervisor()) {
                RaiseException(Exception_cause::ILLEGAL_INSTRUCTION, m_instr.to_uint());
                return false;
            }
            RISCV_TLM_DEBUG(logger, "{} ns. PC: 0x{:x}. NOP! new PC 0x{:x} ", sc_core::sc_time_stamp().value(), regs->getPC(), regs->getPC() + 4);
            logger->flush();
            sc_core::sc_stop();
            return true;
        }

        /* pure virtual functions */
        virtual unsigned_T opcode() const = 0;

        virtual unsigned int get_rd() const {
            return m_instr.range(11, 7);
        }

        virtual void set_rd(unsigned int value) {
            m_instr.range(11, 7) = value;
        }

        virtual unsigned int get_rs1() const {
            return m_instr.range(19, 15);
        }

        virtual void set_rs1(unsigned int value) {
            m_instr.range(19, 15) = value;
        }

        virtual unsigned int get_rs2() const {
            return m_instr.range(24, 20);
        }

        virtual void set_rs2(unsigned int value) {
            m_instr.range(24, 20) = value;
        }

        virtual unsigned int get_funct3() const {
            return m_instr.range(14, 12);
        }

        virtual void set_funct3(unsigned int value) {
            m_instr.range(14, 12) = value;
        }

        // For RV64 SLLI, SRLI & SRAI
        virtual unsigned int get_shamt_slli() const {
            return m_instr.range(25, 20);
        }
        virtual void dump() const {
            std::cout << std::hex << "0x" << m_instr << std::dec << std::endl;
        }

    protected:
        InstrBits m_instr;
        Registers<T> *regs;
        Performance *perf;
        MemoryInterface *mem_intf;
        std::shared_ptr<spdlog::logger> logger;
    };
}

#endif /* INC_EXTENSION_BASE_H_ */
