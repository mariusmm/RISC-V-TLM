/*!
 \file PLIC.cpp
 \brief Platform-level interrupt controller (SiFive layout), one hart, contexts M and S
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PLIC.h"

#include <cstring>

namespace riscv_tlm::peripherals {

    namespace {
        /* mip bit driven by each context: MEIP (11), SEIP (9) */
        constexpr std::array<unsigned int, PLIC::CONTEXTS> CONTEXT_CAUSE = {11, 9};
        constexpr std::uint32_t VALID_SOURCES = ~static_cast<std::uint32_t>(1);   /* source 0 does not exist */
    }

    PLIC::PLIC(sc_core::sc_module_name const &name, std::uint64_t base) :
            sc_module(name), socket("plic_socket"), irq_line("plic_irq"), base(base) {
        socket.register_b_transport(this, &PLIC::b_transport);
        socket.register_transport_dbg(this, &PLIC::transport_dbg);
    }

    void PLIC::setSource(unsigned int source, bool level) {
        if (source == 0 || source >= platform::PLIC_SOURCES) {
            return;
        }
        std::uint32_t bit = 1U << source;
        lines = level ? (lines | bit) : (lines & ~bit);
        update();
    }

    unsigned int PLIC::best(unsigned int context) const {
        std::uint32_t candidates = pending & enable[context];
        unsigned int best_source = 0;
        std::uint32_t best_priority = threshold[context];
        for (unsigned int source = 1; source < platform::PLIC_SOURCES; source++) {
            if ((candidates >> source & 1) && priority[source] > best_priority) {
                best_source = source;
                best_priority = priority[source];
            }
        }
        return best_source;
    }

    unsigned int PLIC::claimable(unsigned int context) const {
        /* A claim takes the highest-priority pending enabled source, even under the threshold */
        std::uint32_t candidates = pending & enable[context];
        unsigned int best_source = 0;
        std::uint32_t best_priority = 0;
        for (unsigned int source = 1; source < platform::PLIC_SOURCES; source++) {
            if ((candidates >> source & 1) && priority[source] > best_priority) {
                best_source = source;
                best_priority = priority[source];
            }
        }
        return best_source;
    }

    unsigned int PLIC::claim(unsigned int context) {
        unsigned int best_source = claimable(context);
        if (best_source != 0) {
            pending &= ~(1U << best_source);
            claimed |= 1U << best_source;
            update();
        }
        return best_source;
    }

    void PLIC::complete(unsigned int context, std::uint32_t source) {
        /* Ignored unless the source is enabled for this context (as in the specification) */
        if (source == 0 || source >= platform::PLIC_SOURCES || !(enable[context] >> source & 1)) {
            return;
        }
        claimed &= ~(1U << source);
        update();
    }

    void PLIC::update() {
        /* Gateway: a high line not being served becomes pending */
        pending |= lines & ~claimed & VALID_SOURCES;

        for (unsigned int context = 0; context < CONTEXTS; context++) {
            bool level = best(context) != 0;
            if (level == output[context]) {
                continue;
            }
            output[context] = level;
            tlm::tlm_generic_payload trans;
            sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
            std::uint32_t cause = 1U << 31 | CONTEXT_CAUSE[context];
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
    }

    void PLIC::b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
        std::uint64_t offset = trans.get_address() - base;
        unsigned char *data = trans.get_data_ptr();
        bool write = trans.get_command() == tlm::TLM_WRITE_COMMAND;
        delay = sc_core::SC_ZERO_TIME;

        if (trans.get_data_length() != 4 || (offset & 3) != 0 || trans.get_byte_enable_ptr() != nullptr) {
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }
        std::uint32_t value = 0;
        if (write) {
            std::memcpy(&value, data, 4);
        }

        if (offset < PENDING_OFFSET) {
            /* Source priorities */
            auto source = static_cast<unsigned int>(offset / 4);
            if (source != 0 && source < platform::PLIC_SOURCES) {
                if (write) {
                    priority[source] = value & MAX_PRIORITY;
                    update();
                } else {
                    value = priority[source];
                }
            }
        } else if (offset < ENABLE_OFFSET) {
            /* Pending bits (read-only) */
            if (!write) {
                value = offset == PENDING_OFFSET ? pending : 0;
            }
        } else if (offset < CONTEXT_OFFSET) {
            /* Enable bits: word 0 of each context holds sources 0 to 31 */
            std::uint64_t context = (offset - ENABLE_OFFSET) / ENABLE_STRIDE;
            std::uint64_t word = (offset - ENABLE_OFFSET) % ENABLE_STRIDE;
            if (context < CONTEXTS && word == 0) {
                if (write) {
                    enable[context] = value & VALID_SOURCES;
                    update();
                } else {
                    value = enable[context];
                }
            }
        } else {
            /* Threshold and claim/complete */
            std::uint64_t context = (offset - CONTEXT_OFFSET) / CONTEXT_STRIDE;
            std::uint64_t reg = (offset - CONTEXT_OFFSET) % CONTEXT_STRIDE;
            if (context < CONTEXTS) {
                auto ctx = static_cast<unsigned int>(context);
                if (reg == 0) {
                    if (write) {
                        threshold[ctx] = value & MAX_PRIORITY;
                        update();
                    } else {
                        value = threshold[ctx];
                    }
                } else if (reg == 4) {
                    if (write) {
                        complete(ctx, value);
                    } else {
                        value = claim(ctx);
                    }
                }
            }
        }

        if (!write) {
            std::memcpy(data, &value, 4);
        }
        trans.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    /* Debug access: as b_transport, but reading claim/complete does not claim */
    unsigned int PLIC::transport_dbg(tlm::tlm_generic_payload &trans) {
        std::uint64_t offset = trans.get_address() - base;
        if (trans.get_command() == tlm::TLM_READ_COMMAND && trans.get_data_length() == 4
            && offset >= CONTEXT_OFFSET && (offset - CONTEXT_OFFSET) % CONTEXT_STRIDE == 4) {
            std::uint64_t context = (offset - CONTEXT_OFFSET) / CONTEXT_STRIDE;
            std::uint32_t value = context < CONTEXTS ? claimable(static_cast<unsigned int>(context)) : 0;
            std::memcpy(trans.get_data_ptr(), &value, 4);
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            return 4;
        }
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        b_transport(trans, delay);
        return trans.get_response_status() == tlm::TLM_OK_RESPONSE ? 4 : 0;
    }
}
