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

namespace riscv_tlm {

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
            m_instr = sc_dt::sc_uint<32>(p_instr);
        }

        void RaiseException(Exception_cause cause, std::uint64_t mtval_or_inst = 0) {
            T current_pc = regs->getPC();
            T tval = 0;

            switch (cause) {
                case Exception_cause::ILLEGAL_INSTRUCTION:     /* instruction word */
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

            logger->debug("{} ns. PC: 0x{:x}. Exception {}! new PC 0x{:x} ", sc_core::sc_time_stamp().value(),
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
            logger->debug("{} ns. PC: 0x{:x}. NOP! new PC 0x{:x} ", sc_core::sc_time_stamp().value(), regs->getPC(), regs->getPC() + 4);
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
        sc_dt::sc_uint<32> m_instr;
        Registers<T> *regs;
        Performance *perf;
        MemoryInterface *mem_intf;
        std::shared_ptr<spdlog::logger> logger;
    };
}

#endif /* INC_EXTENSION_BASE_H_ */
