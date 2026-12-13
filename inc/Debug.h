/*!
 \file Debug.h
 \brief GDB connector
 \author Màrius Montón
 \date February 2021
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_DEBUG_H_
#define INC_DEBUG_H_

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include <cstdint>
#include <string>
#include <unordered_set>
#include "systemc"

#include "tlm.h"

#include "CPU.h"
#include "Memory.h"

namespace riscv_tlm {

    /**
     * @brief GDB remote serial protocol server
     *
     * Waits for GDB on a TCP port and serves it until GDB detaches, kills the program or closes
     * the connection; then the simulation ends (the CPU only runs under GDB control).
     * Registers follow the GDB RISC-V numbering: x0-x31 (0-31), pc (32), f0-f31 (33-64,
     * unavailable) and CSRs (65 + CSR number). Memory accesses go to the main memory.
     */
    class Debug : sc_core::sc_module {
    public:
        static constexpr unsigned DEFAULT_PORT = 1234;

        Debug(riscv_tlm::CPURV32 *cpu, Memory *mem, unsigned port = DEFAULT_PORT);
        Debug(riscv_tlm::CPURV64 *cpu, Memory *mem, unsigned port = DEFAULT_PORT);

        ~Debug() override;

        Debug(const Debug &) = delete;
        Debug &operator=(const Debug &) = delete;

    private:
        /* Connection */
        void wait_for_gdb(unsigned port);
        bool read_more();
        bool get_packet(std::string &packet);
        bool interrupt_requested();
        void put_packet(const std::string &payload);

        /* Protocol */
        template<typename T>
        void serve(CPU *cpu, Registers<T> *regs);

        template<typename T>
        std::string resume(CPU *cpu, Registers<T> *regs, bool step);

        std::string read_memory(const std::string &args);
        std::string write_memory(const std::string &args);
        std::string breakpoint(const std::string &packet);

        int listen_sock = -1;
        int conn = -1;
        bool connection_closed = false;
        std::string inbuf;
        Memory *dbg_mem;
        std::unordered_set<std::uint64_t> breakpoints;
    };
}

#endif /* INC_DEBUG_H_ */
