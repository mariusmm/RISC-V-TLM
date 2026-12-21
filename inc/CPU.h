/*!
 \file CPU.h
 \brief Main CPU class
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CPU_BASE_H
#define CPU_BASE_H

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include <chrono>
#include <cstring>
#include "systemc"
#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/simple_target_socket.h"
#include "tlm_utils/multi_passthrough_target_socket.h"

#include "BASE_ISA.h"
#include "C_extension.h"
#include "M_extension.h"
#include "A_extension.h"
#include "F_extension.h"
#include "MMU.h"
#include "Memory.h"
#include "MemoryInterface.h"
#include "Performance.h"
#include "Registers.h"

namespace riscv_tlm {

    typedef enum {RV32, RV64} cpu_types_t;

    /**
     * @brief Quantum keeper of the CPU: counts instructions in an integer
     *
     * The sync points are those of a tlm_quantumkeeper given inc(instruction time) and asked
     * need_sync() after every instruction, without the sc_time arithmetic and the
     * sc_time_stamp() call per instruction: the number of instructions to the next sync point
     * is computed when the local quantum starts.
     *
     * The local quantum also ends at the next scheduled activity (a timer deadline, a device
     * poll): with a plain quantum an interrupt from a timer is taken up to one quantum late,
     * while this way the event runs at its time and the CPU takes the interrupt at the same
     * instruction as without temporal decoupling.
     */
    class InstructionQuantumKeeper : public tlm_utils::tlm_quantumkeeper {
    public:
        explicit InstructionQuantumKeeper(const sc_core::sc_time &instruction_time) :
                instruction_value(instruction_time.value()) {}

        /**
         * @brief One instruction ran
         * @return true when the CPU must synchronise (call sync())
         */
        bool tick() { return ++pending >= budget; }

        /**
         * @brief Simulated time went on outside the quantum (a WFI): count again from now
         */
        void restart() { flush(); }

        void inc(const sc_core::sc_time &t) override {
            m_local_time += t;
            flush();
        }

        void set(const sc_core::sc_time &t) override {
            pending = 0;
            m_local_time = t;
            flush();
        }

        bool need_sync() const override {
            return sc_core::sc_time_stamp() + localTime() >= m_next_sync_point;
        }

        void sync() override {
            flush();
            tlm_utils::tlm_quantumkeeper::sync();
        }

        void reset() override {
            pending = 0;
            tlm_utils::tlm_quantumkeeper::reset();
            flush();
        }

        sc_core::sc_time get_current_time() const override {
            return sc_core::sc_time_stamp() + localTime();
        }

        sc_core::sc_time get_local_time() const override { return localTime(); }

    protected:
        sc_core::sc_time compute_local_quantum() override {
            sc_core::sc_time quantum = tlm_utils::tlm_quantumkeeper::compute_local_quantum();
            sc_core::sc_time next_activity = sc_core::sc_time_to_pending_activity();
            return next_activity < quantum ? next_activity : quantum;
        }

    private:
        std::uint64_t instruction_value;   /* time of one instruction, in time-resolution units */
        std::uint64_t pending = 0;         /* instructions not yet added to m_local_time */
        std::uint64_t budget = 1;          /* instructions from the last flush to the sync point */

        [[nodiscard]] sc_core::sc_time localTime() const {
            return m_local_time + sc_core::sc_time::from_value(instruction_value * pending);
        }

        /**
         * @brief Add the pending instructions to the local time, and count the instructions
         *        to the sync point: the first n >= 1 with now + n * instruction >= sync point
         */
        void flush() {
            m_local_time += sc_core::sc_time::from_value(instruction_value * pending);
            pending = 0;
            sc_core::sc_time now = sc_core::sc_time_stamp() + m_local_time;
            if (now >= m_next_sync_point) {
                budget = 1;
            } else {
                std::uint64_t left = (m_next_sync_point - now).value();
                budget = std::max<std::uint64_t>(1, (left + instruction_value - 1) / instruction_value);
            }
        }
    };


    class CPU : sc_core::sc_module  {
    public:

        /* Constructors */
        explicit CPU(sc_core::sc_module_name const &name, bool debug);

        CPU() noexcept = delete;
        CPU(const CPU& other) noexcept = delete;
        CPU(CPU && other) noexcept = delete;
        CPU& operator=(const CPU& other) noexcept = delete;
        CPU& operator=(CPU&& other) noexcept = delete;

        /* Destructors */
        ~CPU() override;

        /**
         * @brief Perform one instruction step
         * @return Breackpoint found (TBD, always true)
         */
        virtual bool CPU_step() = 0;

        /**
         * @brief Instruction Memory bus socket
         * @param trans transction to perfoem
         * @param delay time to annotate
         */
        tlm_utils::simple_initiator_socket<CPU> instr_bus;

        /**
         * @brief IRQ line socket
         * @param trans transction to perform (empty)
         * @param delay time to annotate
         */
        /* Interrupt lines: any number of devices (legacy Timer, CLINT, PLIC) bind here */
        tlm_utils::multi_passthrough_target_socket<CPU> irq_line_socket;

        /**
        * @brief DMI pointer is not longer valid
        * @param start memory address region start
        * @param end memory address region end
        */
        void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end);

        /**
        * @brief CPU main thread
        */
        [[noreturn]] void CPU_thread() {
            while (true) {
                run();   /* never returns: the loop only tells the compiler so */
            }
        }

        /**
         * @brief Process and triggers IRQ if all conditions met
         * @return true if IRQ is triggered, false otherwise
         */
        virtual bool cpu_process_IRQ() = 0;

        /**
         * @brief callback for IRQ simple socket
         * @param trans transaction to perform (empty)
         * @param delay time to annotate
         *
         * it triggers an IRQ when called
         */
        virtual void call_interrupt(tlm::tlm_generic_payload &trans,
                            sc_core::sc_time &delay) = 0;

        void irq_b_transport(int /* id */, tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
            call_interrupt(trans, delay);
            irq_event.notify();
        }

        /**
         * @brief After a WFI: stop fetching until an interrupt is pending and enabled in mie
         * (the global enables do not matter). Simulated time goes on to the next device event.
         * Implemented by the derived classes, which own the register bank.
         */
        virtual void waitForInterrupt() = 0;

        /**
         * @brief Boot convention of OpenSBI and Linux: a0 = hart ID, a1 = device tree address
         */
        virtual void setBootArguments(std::uint64_t hartid, std::uint64_t dtb_address) = 0;

        virtual std::uint64_t getStartDumpAddress() = 0;
        virtual std::uint64_t getEndDumpAddress() = 0;

    public:
        MemoryInterface *mem_intf;
    protected:
        Performance *perf;
        std::shared_ptr<spdlog::logger> logger;
        InstructionQuantumKeeper *m_qk;
        bool decoupled = false;         /* temporal decoupling (a global quantum is set) */
        Instruction inst;
        sc_core::sc_time default_time;
        sc_core::sc_event irq_event;    /* an interrupt line changed */

        /**
         * @brief Wait for a device interrupt line to change, or for the WFI time-out
         * @param real_time keep simulated time from running ahead of the host clock
         *
         * The time-out lets a WFI end even when nothing in the simulation will notify the event
         * (WFI may end at any time; the software loops on it).
         *
         * With real_time (linux profile) the idle time of one WFI takes at least as long on the
         * host as in the simulation: an idle system then hardly uses the host CPU, and a
         * one-second sleep takes about one second. Busy code still runs as fast as it can.
         */
        void waitIrqEvent(bool real_time);

        /**
         * @brief Start of the current WFI: host clock and simulated time (for real_time)
         */
        void startWfiPacing();

        /**
         * @brief Temporal decoupling: bring simulated time to the CPU's local time
         */
        void syncLocalTime();
        std::chrono::steady_clock::time_point wfi_host_start;
        sc_core::sc_time wfi_sim_start;
        bool dmi_ptr_valid;
        tlm::tlm_generic_payload trans;
        unsigned char *dmi_ptr = nullptr;
        std::uint64_t dmi_start = 0;
        std::uint64_t dmi_end = 0;
        AddressTranslator *mmu = nullptr;   /* only with the linux profile */

        /**
         * @brief Read 4 bytes of instruction memory at a physical address (DMI when possible)
         * @param address physical address of the fetch
         * @param vaddr virtual address of the fetch, for the access-fault tval
         * @throws MemoryTrap instruction access fault if nothing answers at the address
         */
        std::uint32_t fetchPhysical(std::uint64_t address, std::uint64_t vaddr) {
            if (dmi_ptr_valid && address >= dmi_start && address + 4 <= dmi_end + 1) [[likely]] {
                std::uint32_t data;
                std::memcpy(&data, dmi_ptr + (address - dmi_start), 4);
                return data;
            }
            return fetchBus(address, vaddr);
        }

        /**
         * @brief fetchPhysical() outside the DMI region: through the instruction bus
         */
        std::uint32_t fetchBus(std::uint64_t address, std::uint64_t vaddr);

        /**
         * @brief The CPU thread: the instruction loop of the derived class
         */
        [[noreturn]] virtual void run() = 0;

        /**
         * @brief The instruction loop, for each derived class
         *
         * Core is the final derived class, so the calls in the loop are direct, not virtual.
         * The checks for a pending interrupt and for a WFI are inline: the functions that
         * handle them run only when there is something to do.
         */
        template<typename Core>
        [[noreturn]] void runInstructions(Core &core) {
            auto *regs = core.register_bank;
            while (true) {
                /* Process one instruction */
                core.CPU_step();

                /* Process IRQ (if any) */
                if (regs->wakeUpPending()) [[unlikely]] {
                    core.cpu_process_IRQ();
                }

                /* WFI: no instruction until an interrupt is pending */
                if (regs->waitForInterruptRequested()) [[unlikely]] {
                    core.waitForInterrupt();
                    m_qk->restart();
                }

                /* Fixed instruction time to 10 ns (i.e. 100 MHz) */
                if (decoupled) [[likely]] {
                    /* Temporal decoupling: the CPU runs ahead of simulated time up to one quantum
                       (or to the next scheduled event) before it lets the other processes run */
                    if (m_qk->tick()) [[unlikely]] {
                        m_qk->sync();
                    }
                } else {
                    sc_core::wait(default_time);
                }
            }
        }
    };

    /**
     * @brief RISC_V CPU 32 bits model
     * @param name name of the module
     */
    class CPURV32 final : public CPU {
        friend class CPU;   /* runInstructions() */
    public:
        using BaseType = std::uint32_t;

        /**
         * @brief Constructor
         * @param name Module name
         * @param PC   Program Counter initialize value
         * @param debug To start debugging
         * @param profile embedded (M-mode only) or linux (M/S/U modes, MMU)
         * @param ram_end first address after the main memory: the stack starts below it
         * @param fp floating-point extensions (none, F, or F and D)
         */
        CPURV32(sc_core::sc_module_name const &name, BaseType PC, bool debug,
                Profile profile = Profile::Embedded,
                std::uint64_t ram_end = Memory::DEFAULT_BASE + Memory::DEFAULT_SIZE,
                FpExtension fp = FpExtension::None);

        /**
         * @brief Destructor
         */
        ~CPURV32() override;

        bool CPU_step() override;
        Registers<BaseType> *getRegisterBank() { return register_bank; }

    private:
        Registers<BaseType> *register_bank;
        C_extension<BaseType> *c_inst;
        M_extension<BaseType> *m_inst;
        A_extension<BaseType> *a_inst;
        FP_extension<BaseType> *fp_inst;
        BASE_ISA<BaseType> *base_inst;
        BaseType INSTR;

        /**
         *
         * @brief Process and triggers IRQ if all conditions met
         * @return true if IRQ is triggered, false otherwise
         */
        bool cpu_process_IRQ() override;

        void waitForInterrupt() override;

        [[noreturn]] void run() override { runInstructions(*this); }

        /**
         * @brief callback for IRQ simple socket
         * @param trans transaction to perform (empty)
         * @param delay time to annotate
         *
         * it triggers an IRQ when called
         */
        void call_interrupt(tlm::tlm_generic_payload &trans,
                            sc_core::sc_time &delay) override;

        void setBootArguments(std::uint64_t hartid, std::uint64_t dtb_address) override {
            register_bank->setValue(Registers<BaseType>::a0, static_cast<BaseType>(hartid));
            register_bank->setValue(Registers<BaseType>::a1, static_cast<BaseType>(dtb_address));
        }

        std::uint64_t getStartDumpAddress() override;
        std::uint64_t getEndDumpAddress() override;
    }; // RV32 class

    /**
     * @brief RISC_V CPU 64 bits model
     * @param name name of the module
     */
    class CPURV64 final : public CPU {
        friend class CPU;   /* runInstructions() */
    public:
        using BaseType = std::uint64_t;

        /**
         * @brief Constructor
         * @param name Module name
         * @param PC   Program Counter initialize value
         * @param debug To start debugging
         * @param profile embedded (M-mode only) or linux (M/S/U modes, MMU)
         * @param ram_end first address after the main memory: the stack starts below it
         * @param fp floating-point extensions (none, F, or F and D)
         */
        CPURV64(sc_core::sc_module_name const &name, BaseType PC, bool debug,
                Profile profile = Profile::Embedded,
                std::uint64_t ram_end = Memory::DEFAULT_BASE + Memory::DEFAULT_SIZE,
                FpExtension fp = FpExtension::None);

        /**
         * @brief Destructor
         */
        ~CPURV64() override;

        bool CPU_step() override;
        Registers<BaseType> *getRegisterBank() { return register_bank; }

    private:
        Registers<BaseType> *register_bank;
        C_extension<BaseType> *c_inst;
        M_extension<BaseType> *m_inst;
        A_extension<BaseType> *a_inst;
        FP_extension<BaseType> *fp_inst;
        BASE_ISA<BaseType> *base_inst;
        BaseType INSTR;

        /**
         *
         * @brief Process and triggers IRQ if all conditions met
         * @return true if IRQ is triggered, false otherwise
         */
        bool cpu_process_IRQ() override;

        void waitForInterrupt() override;

        [[noreturn]] void run() override { runInstructions(*this); }

        /**
         * @brief callback for IRQ simple socket
         * @param trans transaction to perform (empty)
         * @param delay time to annotate
         *
         * it triggers an IRQ when called
         */
        void call_interrupt(tlm::tlm_generic_payload &trans,
                            sc_core::sc_time &delay) override;

        void setBootArguments(std::uint64_t hartid, std::uint64_t dtb_address) override {
            register_bank->setValue(Registers<BaseType>::a0, static_cast<BaseType>(hartid));
            register_bank->setValue(Registers<BaseType>::a1, static_cast<BaseType>(dtb_address));
        }

        std::uint64_t getStartDumpAddress() override;
        std::uint64_t getEndDumpAddress() override;
    }; // RV64 class

}
#endif
