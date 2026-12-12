/*!
 \file CPU.cpp
 \brief Main CPU class
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstring>

#include "CPU.h"

namespace riscv_tlm {

    SC_HAS_PROCESS(CPU);

    CPU::CPU(sc_core::sc_module_name const &name, bool debug) : sc_module(name), instr_bus("instr_bus"), inst(0), default_time(10, sc_core::SC_NS) {
        perf = Performance::getInstance();
        logger = spdlog::get("my_logger");

        m_qk = new tlm_utils::tlm_quantumkeeper();
        m_qk->reset();
        mem_intf = nullptr;
        dmi_ptr_valid = false;


        irq_line_socket.register_b_transport(this, &CPU::irq_b_transport);

        trans.set_command(tlm::TLM_READ_COMMAND);

        trans.set_data_length(4);
        trans.set_streaming_width(4); // = data_length to indicate no streaming
        trans.set_byte_enable_ptr(nullptr); // 0 indicates unused
        trans.set_dmi_allowed(false); // Mandatory initial value
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

        if (!debug) {
            SC_THREAD(CPU_thread);
        }
    };

    std::uint32_t CPU::fetchPhysical(std::uint64_t address, std::uint64_t vaddr) {
        std::uint32_t data = 0;

        if (dmi_ptr_valid && address >= dmi_start && address + 4 <= dmi_end + 1) [[likely]] {
            std::memcpy(&data, dmi_ptr + (address - dmi_start), 4);
            return data;
        }

        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        trans.set_command(tlm::TLM_READ_COMMAND);
        trans.set_data_ptr(reinterpret_cast<unsigned char *>(&data));
        trans.set_data_length(4);
        trans.set_streaming_width(4);
        trans.set_byte_enable_ptr(nullptr);
        trans.set_dmi_allowed(false);
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        trans.set_address(address);
        instr_bus->b_transport(trans, delay);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: instruction access fault */
            throw MemoryTrap{MemoryInterface::INSTRUCTION_ACCESS_FAULT, vaddr};
        }

        if (!dmi_ptr_valid && trans.is_dmi_allowed()) {
            tlm::tlm_dmi dmi_data;
            dmi_ptr_valid = instr_bus->get_direct_mem_ptr(trans, dmi_data);
            if (dmi_ptr_valid) {
                dmi_ptr = dmi_data.get_dmi_ptr();
                dmi_start = dmi_data.get_start_address();
                dmi_end = dmi_data.get_end_address();
            }
        }
        return data;
    }

    void CPU::invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end) {
        (void) start;
        (void) end;
        dmi_ptr_valid = false;
    }

    CPU::~CPU() {
        if (m_qk) {
            delete m_qk;
            m_qk = nullptr;
        }
    }

    [[noreturn]] void CPU::CPU_thread() {

        while (true) {

            /* Process one instruction */
            CPU_step();

            /* Process IRQ (if any) */
            cpu_process_IRQ();

            /* Fixed instruction time to 10 ns (i.e. 100 MHz) */
//#define USE_QK
#ifdef USE_QK
            // Model time used for additional processing
            m_qk->inc(default_time);
            if (m_qk->need_sync()) {
                m_qk->sync();
            }
#else
            sc_core::wait(default_time);
#endif
        } // while(1)
    } // CPU_thread
}