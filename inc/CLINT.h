/*!
 \file CLINT.h
 \brief Core-local interruptor (SiFive CLINT layout), one hart
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __CLINT_H__
#define __CLINT_H__

#include <cstdint>

#include "systemc"
#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/simple_target_socket.h"

#include "Platform.h"

namespace riscv_tlm::peripherals {

    /**
     * @brief CLINT: msip (+0x0000), mtimecmp (+0x4000), mtime (+0xBFF8)
     *
     * mtime counts at platform::TIMEBASE_HZ from the simulated time, like the time CSR.
     * MTIP is a level: high while mtime >= mtimecmp. MSIP follows msip bit 0.
     * 32- and 64-bit accesses. A write to mtime sets the counter (platform::mtime_offset).
     */
    class CLINT : sc_core::sc_module {
    public:
        tlm_utils::simple_target_socket<CLINT> socket;

        tlm_utils::simple_initiator_socket<CLINT> irq_line;

        CLINT(sc_core::sc_module_name const &name, std::uint64_t base = platform::CLINT_BASE);

        static constexpr std::uint64_t MSIP_OFFSET = 0x0000;
        static constexpr std::uint64_t MTIMECMP_OFFSET = 0x4000;
        static constexpr std::uint64_t MTIME_OFFSET = 0xBFF8;

    private:
        std::uint64_t base;
        std::uint64_t mtimecmp = ~static_cast<std::uint64_t>(0);
        std::uint32_t msip = 0;
        bool mtip = false;
        sc_core::sc_event timer_event;

        void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay);
        unsigned int transport_dbg(tlm::tlm_generic_payload &trans);

        [[noreturn]] void run();

        static std::uint64_t mtime();

        /* Recompute MTIP and schedule the next change */
        void updateTimer();

        void setLine(unsigned int cause_code, bool level);
    };
}

#endif /* __CLINT_H__ */
