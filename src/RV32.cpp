/*!
 \file CPU.cpp
 \brief Main CPU class
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cstring>

#include "CPU.h"

namespace riscv_tlm {

    SC_HAS_PROCESS(CPURV32);

    CPURV32::CPURV32(sc_core::sc_module_name const &name, BaseType PC, bool debug, Profile profile,
                     std::uint64_t ram_end, FpExtension fp, IsaOptions isa) :
            CPU(name, debug), INSTR(0) {

        register_bank = new Registers<BaseType>(profile, fp, isa);
        mem_intf = new MemoryInterface();
        if (decoupled) {
            mem_intf->setQuantumKeeper(m_qk);
        }
        register_bank->setPC(PC);
        /* Stack at the top of RAM, 16-byte aligned as the ABI requires */
        register_bank->setValue(Registers<BaseType>::sp, static_cast<BaseType>(ram_end - 16));


        instr_bus.register_invalidate_direct_mem_ptr(this,
                                                     &CPURV32::invalidate_direct_mem_ptr);

        base_inst = new BASE_ISA<BaseType>(0, register_bank, mem_intf);
        c_inst = new C_extension<BaseType>(0, register_bank, mem_intf);
        m_inst = new M_extension<BaseType>(0, register_bank, mem_intf);
        a_inst = new A_extension<BaseType>(0, register_bank, mem_intf);
        b_inst = new B_extension<BaseType>(0, register_bank, mem_intf);
        fp_inst = new FP_extension<BaseType>(0, register_bank, mem_intf);

        /* Virtual memory only with S-mode (linux profile) */
        if (profile == Profile::Linux) {
            mmu = new MMU<BaseType>(register_bank, mem_intf);
            mem_intf->setTranslator(mmu);
        }

        trans.set_data_ptr(reinterpret_cast<unsigned char *>(&INSTR));

        logger->info("Created CPURV32 CPU");
        std::cout << "Created CPURV32 CPU" << std::endl;
    }

    CPURV32::~CPURV32() {
        if (register_bank) {
            delete register_bank;
            register_bank = nullptr;
        }
        if (mem_intf) {
            delete mem_intf;
            mem_intf = nullptr;
        }
        if (base_inst) {
            delete base_inst;
            base_inst = nullptr;
        }
        if (c_inst) {
            delete c_inst;
            c_inst = nullptr;
        }
        if (m_inst) {
            delete m_inst;
            m_inst = nullptr;
        }
        if (a_inst) {
            delete a_inst;
            a_inst = nullptr;
        }
        delete b_inst;
        b_inst = nullptr;
        delete fp_inst;
        fp_inst = nullptr;
        delete mmu;
        mmu = nullptr;
        // m_qk is handled by base class destructor
    }

    bool CPURV32::cpu_process_IRQ() {
        /* Take the highest-priority enabled interrupt, in M-mode or (delegated) in S-mode */
        int cause = register_bank->pendingInterrupt();
        if (cause < 0) {
            return false;
        }
        RISCV_TLM_DEBUG(logger, "{} ns. PC: 0x{:x}. Interrupt {}", sc_core::sc_time_stamp().value(),
                                register_bank->getPC(), cause);
        register_bank->takeInterrupt(cause);
        return true;
    }

    bool CPURV32::CPU_step() {

        bool breakpoint = false;
        register_bank->startInstruction();

        try {
            /* Fetch: translated by the MMU (linux profile). A 32-bit instruction can cross a page */
            std::uint64_t pc = register_bank->getPC();
            std::uint64_t pa = mmu ? mmu->translateCached(pc, AccessType::Fetch) : pc;
            INSTR = fetchPhysical(pa, pc);
            if (mmu && (INSTR & 0x3) == 0x3 && (pc & 0xFFF) == 0xFFE) {
                std::uint64_t pa_high = mmu->translateCached(pc + 2, AccessType::Fetch);
                INSTR = (INSTR & 0xFFFF) | (fetchPhysical(pa_high, pc + 2) << 16);
            }

            perf->codeMemoryRead();
            inst.setInstr(INSTR);

            /* Low bits other than 11: a compressed instruction, never a 32-bit one. Decode it
               first (about half of the instructions in C-extension code) */
            bool executed = false;
            if ((INSTR & 0x3) != 0x3) {
                c_inst->setInstr(INSTR);
                auto c_deco = c_inst->decode();
                if (c_deco != OP_C_ERROR) {
                    if (c_inst->exec_instruction(inst, &breakpoint, c_deco)) {
                        register_bank->incPCby2();
                    }
                    executed = true;
                }
            }

            if (!executed) {
                base_inst->setInstr(INSTR);
                auto deco = base_inst->decode();

                if (deco != OP_ERROR) {
                    auto PC_not_affected = base_inst->exec_instruction(inst, &breakpoint, deco);
                    if (PC_not_affected) {
                        register_bank->incPC();
                    }

                } else {
                    c_inst->setInstr(INSTR);
                    auto c_deco = c_inst->decode();
                    if (c_deco != OP_C_ERROR ) {
                        auto PC_not_affected = c_inst->exec_instruction(inst, &breakpoint, c_deco);
                        if (PC_not_affected) {
                            register_bank->incPCby2();
                        }
                    } else {
                        m_inst->setInstr(INSTR);
                        auto m_deco = m_inst->decode();
                        if (m_deco != OP_M_ERROR) {
                            auto PC_not_affected = m_inst->exec_instruction(inst, m_deco);
                            if (PC_not_affected) {
                                register_bank->incPC();
                            }
                        } else {
                            a_inst->setInstr(INSTR);
                            auto a_deco = a_inst->decode();
                            if (a_deco != OP_A_ERROR) {
                                auto PC_not_affected = a_inst->exec_instruction(inst, a_deco);
                                if (PC_not_affected) {
                                    register_bank->incPC();
                                }
                            } else {
                                b_inst->setInstr(INSTR);
                                fp_inst->setInstr(INSTR);
                                auto b_deco = b_inst->decode();
                                auto fp_deco = b_deco == OP_B_ERROR ? fp_inst->decode() : OP_FP_ERROR;
                                if (b_deco != OP_B_ERROR) {
                                    if (b_inst->exec_instruction(inst, b_deco)) {
                                        register_bank->incPC();
                                    }
                                } else if (fp_deco != OP_FP_ERROR) {
                                    if (fp_inst->exec_instruction(inst, fp_deco)) {
                                        register_bank->incPC();
                                    }
                                } else {
                                    if (register_bank->stopsOnTrap()) {
                                        if (!register_bank->hasF() && isFpOpcode(INSTR)) {
                                            std::cout << "Floating-point instruction: enable the FPU with -F f or -F fd" << std::endl;
                                        } else if (b_inst->decodeAny() != OP_B_ERROR) {
                                            std::cout << "Bit-manipulation or Zicond instruction: enable it with -X (e.g. -X b,zicond)" << std::endl;
                                        } else {
                                            std::cout << "Extension not implemented yet" << std::endl;
                                        }
                                        inst.dump();
                                    }
                                    base_inst->NOP();
                                }
                            }
                        }
                    }
                }
            }
        } catch (const WatchpointHit &) {
            /* A debugger watchpoint: the instruction has not run, GDB takes over */
            return false;
        } catch (const MemoryTrap &memory_trap) {
            /* Page fault: the instruction has no effect */
            register_bank->enterTrap(static_cast<BaseType>(memory_trap.cause), false,
                                     static_cast<BaseType>(memory_trap.tval));
        }

        if (breakpoint && !register_bank->hasSupervisor()) {
            std::cout << "Breakpoint set to true\n";
        }

        register_bank->endInstruction();
        perf->instructionsInc();

        return breakpoint;
    }



    void CPURV32::waitForInterrupt() {
        if (!register_bank->takeWaitForInterrupt()) [[likely]] {
            return;
        }
        /* The wait starts at the CPU's local time */
        syncLocalTime();
        /* With every interrupt disabled in mie nothing could end it: WFI is then a no-op */
        if (!register_bank->anyInterruptEnabled()) {
            return;
        }
        startWfiPacing();
        while (!register_bank->wakeUpPending()) {
            waitIrqEvent(register_bank->hasSupervisor());
        }
        perf->addIdleTime(std::chrono::duration<double>(std::chrono::steady_clock::now() - wfi_host_start).count());
        /* The interrupt is taken (if enabled) before the next instruction */
        cpu_process_IRQ();
    }

    void CPURV32::call_interrupt(tlm::tlm_generic_payload &m_trans,
                              sc_core::sc_time &delay) {
        /* The device sends its mcause value (interrupt bit and code) as a 32-bit word */
        std::uint32_t cause = 0;
        memcpy(&cause, m_trans.get_data_ptr(), std::min<std::size_t>(sizeof(cause), m_trans.get_data_length()));
        /* The address says whether the line pulses (legacy Timer) or is a level (CLINT, PLIC) */
        switch (m_trans.get_address()) {
            case platform::IRQ_LEVEL_HIGH:
                register_bank->setHwLevel(cause & 0x3F, true);
                break;
            case platform::IRQ_LEVEL_LOW:
                register_bank->setHwLevel(cause & 0x3F, false);
                break;
            default:
                register_bank->raiseHwInterrupt(cause & 0x3F);
                break;
        }
        m_trans.set_response_status(tlm::TLM_OK_RESPONSE);
        delay = sc_core::SC_ZERO_TIME;
    }

    std::uint64_t CPURV32::getStartDumpAddress() {
        return register_bank->getValue(Registers<std::uint32_t>::t0);
    }

    std::uint64_t CPURV32::getEndDumpAddress() {
        return register_bank->getValue(Registers<std::uint32_t>::t1);
    }
}