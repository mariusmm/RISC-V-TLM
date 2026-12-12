/*!
 \file CPU.cpp
 \brief Main CPU class
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstring>
#include <thread>

#include "CPU.h"

namespace riscv_tlm {

    namespace {
        /**
         * @brief Quantum keeper whose local quantum never goes past the next scheduled activity
         *
         * With a plain quantum an interrupt from a timer is taken up to one quantum late. Ending
         * the quantum at the next event (a timer deadline, a device poll) lets that event run
         * at its time, so the CPU takes the interrupt at the same instruction as without
         * temporal decoupling.
         */
        class EventBoundedQuantumKeeper : public tlm_utils::tlm_quantumkeeper {
        protected:
            sc_core::sc_time compute_local_quantum() override {
                sc_core::sc_time quantum = tlm_utils::tlm_quantumkeeper::compute_local_quantum();
                sc_core::sc_time next_activity = sc_core::sc_time_to_pending_activity();
                return next_activity < quantum ? next_activity : quantum;
            }
        };
    }

    SC_HAS_PROCESS(CPU);

    CPU::CPU(sc_core::sc_module_name const &name, bool debug) : sc_module(name), instr_bus("instr_bus"), inst(0), default_time(10, sc_core::SC_NS) {
        perf = Performance::getInstance();
        logger = spdlog::get("my_logger");

        /* Temporal decoupling when a global quantum is set (-Q): see CPU_thread. Not in a GDB
           session, which runs the instructions outside any SystemC process (no wait() there) */
        decoupled = !debug && tlm::tlm_global_quantum::instance().get() > sc_core::SC_ZERO_TIME;
        m_qk = new EventBoundedQuantumKeeper();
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

    void CPU::syncLocalTime() {
        if (decoupled) {
            m_qk->sync();
        }
    }

    void CPU::startWfiPacing() {
        wfi_host_start = std::chrono::steady_clock::now();
        wfi_sim_start = sc_core::sc_time_stamp();
    }

    void CPU::waitIrqEvent(bool real_time) {
        /* Long against an instruction, short against a timer tick and a person's typing */
        static constexpr double WFI_TIMEOUT_US = 1000.0;
        if (real_time) {
            /* Sleep while the simulated idle time is ahead of the host's */
            auto sim_idle = std::chrono::duration<double>((sc_core::sc_time_stamp() - wfi_sim_start).to_seconds());
            auto host_idle = std::chrono::steady_clock::now() - wfi_host_start;
            if (sim_idle > host_idle) {
                std::this_thread::sleep_for(sim_idle - host_idle);
            }
        }
        sc_core::wait(sc_core::sc_time(WFI_TIMEOUT_US, sc_core::SC_US), irq_event);
    }

    [[noreturn]] void CPU::CPU_thread() {

        while (true) {

            /* Process one instruction */
            CPU_step();

            /* Process IRQ (if any) */
            cpu_process_IRQ();

            /* WFI: no instruction until an interrupt is pending */
            waitForInterrupt();

            /* Fixed instruction time to 10 ns (i.e. 100 MHz) */
            if (decoupled) [[likely]] {
                /* Temporal decoupling: the CPU runs ahead of simulated time up to one quantum
                   (or to the next scheduled event) before it lets the other processes run */
                m_qk->inc(default_time);
                if (m_qk->need_sync()) {
                    m_qk->sync();
                }
            } else {
                sc_core::wait(default_time);
            }
        } // while(1)
    } // CPU_thread
}