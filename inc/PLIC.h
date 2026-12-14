/*!
 \file PLIC.h
 \brief Platform-level interrupt controller (SiFive layout), one hart, contexts M and S
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __PLIC_H__
#define __PLIC_H__

#include <array>
#include <cstdint>

#include "systemc"
#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/simple_target_socket.h"

#include "Platform.h"

namespace riscv_tlm::peripherals {

    /**
     * @brief PLIC with platform::PLIC_SOURCES - 1 sources (1 to 31) and two contexts:
     * 0 = hart 0 M-mode (mip.MEIP), 1 = hart 0 S-mode (mip.SEIP)
     *
     * Registers: priority (+0x0 + 4 * source, 0 to 7), pending bits (+0x1000),
     * enable bits (+0x2000 + 0x80 * context), threshold (+0x200000 + 0x1000 * context)
     * and claim/complete (+0x200004 + 0x1000 * context). 32-bit accesses.
     *
     * Sources are level-triggered: a source becomes pending while its line is high and it is
     * not being served; a claim takes the highest-priority pending source (lowest ID on a tie)
     * and a complete lets the source become pending again.
     */
    class PLIC : sc_core::sc_module {
    public:
        tlm_utils::simple_target_socket<PLIC> socket;

        tlm_utils::simple_initiator_socket<PLIC> irq_line;

        PLIC(sc_core::sc_module_name const &name, std::uint64_t base = platform::PLIC_BASE);

        /**
         * @brief Interrupt input from a device
         * @param source source ID (1 to 31)
         * @param level line level
         */
        void setSource(unsigned int source, bool level);

        static constexpr unsigned int CONTEXTS = 2;
        static constexpr std::uint64_t PENDING_OFFSET = 0x1000;
        static constexpr std::uint64_t ENABLE_OFFSET = 0x2000;
        static constexpr std::uint64_t ENABLE_STRIDE = 0x80;
        static constexpr std::uint64_t CONTEXT_OFFSET = 0x200000;
        static constexpr std::uint64_t CONTEXT_STRIDE = 0x1000;
        static constexpr std::uint32_t MAX_PRIORITY = 7;

    private:
        std::uint64_t base;
        std::array<std::uint32_t, platform::PLIC_SOURCES> priority{};
        std::uint32_t lines = 0;       /* input levels, bit per source */
        std::uint32_t pending = 0;
        std::uint32_t claimed = 0;     /* being served (claimed, not yet completed) */
        std::array<std::uint32_t, CONTEXTS> enable{};
        std::array<std::uint32_t, CONTEXTS> threshold{};
        std::array<bool, CONTEXTS> output{};

        void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay);
        unsigned int transport_dbg(tlm::tlm_generic_payload &trans);

        /* Highest-priority source a context can take (0: none) */
        unsigned int best(unsigned int context) const;

        unsigned int claim(unsigned int context);

        /* The source a claim would take now (0: none) */
        unsigned int claimable(unsigned int context) const;

        void complete(unsigned int context, std::uint32_t source);

        /* Gateways and outputs to the CPU */
        void update();
    };
}

#endif /* __PLIC_H__ */
