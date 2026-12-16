/*!
 \file IrqLine.h
 \brief A device interrupt wired straight to a CPU interrupt, without an interrupt controller
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __IRQLINE_H__
#define __IRQLINE_H__

#include <cstdint>

#include "systemc"
#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"

#include "Platform.h"

namespace riscv_tlm::peripherals {

    /**
     * @brief A level interrupt line to the CPU: while it is high, the mip bit of the
     * interrupt code is set (the embedded profile wires the UART to MEIP with it)
     */
    class IrqLine : sc_core::sc_module {
    public:
        tlm_utils::simple_initiator_socket<IrqLine> irq_line;

        IrqLine(sc_core::sc_module_name const &name, unsigned int code) :
                sc_module(name), irq_line("irq_line"), code(code) {}

        void set(bool level) {
            if (level == current) {
                return;
            }
            current = level;
            tlm::tlm_generic_payload trans;
            sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
            std::uint32_t cause = 1U << 31 | code;
            trans.set_command(tlm::TLM_WRITE_COMMAND);
            trans.set_address(level ? platform::IRQ_LEVEL_HIGH : platform::IRQ_LEVEL_LOW);
            trans.set_data_ptr(reinterpret_cast<unsigned char *>(&cause));
            trans.set_data_length(4);
            trans.set_streaming_width(4);
            trans.set_byte_enable_ptr(nullptr);
            trans.set_dmi_allowed(false);
            trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
            irq_line->b_transport(trans, delay);
        }

    private:
        unsigned int code;
        bool current = false;
    };
}

#endif /* __IRQLINE_H__ */
