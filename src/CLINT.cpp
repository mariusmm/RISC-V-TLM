/*!
 \file CLINT.cpp
 \brief Core-local interruptor (SiFive CLINT layout), one hart
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CLINT.h"

#include <cstring>

namespace riscv_tlm::peripherals {

    SC_HAS_PROCESS(CLINT);

    CLINT::CLINT(sc_core::sc_module_name const &name, std::uint64_t base) :
            sc_module(name), socket("clint_socket"), irq_line("clint_irq"), base(base) {
        socket.register_b_transport(this, &CLINT::b_transport);
        socket.register_transport_dbg(this, &CLINT::transport_dbg);
        SC_THREAD(run);
    }

    std::uint64_t CLINT::mtime() {
        return platform::mtime();
    }

    [[noreturn]] void CLINT::run() {
        while (true) {
            sc_core::wait(timer_event);
            updateTimer();
        }
    }

    void CLINT::updateTimer() {
        std::uint64_t now = mtime();
        bool level = now >= mtimecmp;
        if (level != mtip) {
            mtip = level;
            setLine(7, level);
        }
        timer_event.cancel();
        std::uint64_t ticks = mtimecmp - now;
        if (!level && ticks <= ~static_cast<std::uint64_t>(0) / platform::MTIME_PERIOD_NS) {
            /* Wake up when mtime reaches mtimecmp: at the start of that tick */
            std::uint64_t now_ns = sc_core::sc_time_stamp().value();
            std::uint64_t delay_ns = ticks * platform::MTIME_PERIOD_NS - now_ns % platform::MTIME_PERIOD_NS;
            timer_event.notify(sc_core::sc_time(static_cast<double>(delay_ns), sc_core::SC_NS));
        }
    }

    void CLINT::setLine(unsigned int cause_code, bool level) {
        tlm::tlm_generic_payload trans;
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        std::uint32_t cause = 1U << 31 | cause_code;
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

    void CLINT::b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
        std::uint64_t offset = trans.get_address() - base;
        unsigned int len = trans.get_data_length();
        unsigned char *data = trans.get_data_ptr();
        bool write = trans.get_command() == tlm::TLM_WRITE_COMMAND;
        delay = sc_core::SC_ZERO_TIME;

        /* Find the register (msip 4 bytes, mtimecmp and mtime 8 bytes); no access across two */
        std::uint64_t reg_offset;
        unsigned int reg_size;
        if (offset < MSIP_OFFSET + 4) {
            reg_offset = MSIP_OFFSET;
            reg_size = 4;
        } else if (offset >= MTIMECMP_OFFSET && offset < MTIMECMP_OFFSET + 8) {
            reg_offset = MTIMECMP_OFFSET;
            reg_size = 8;
        } else if (offset >= MTIME_OFFSET && offset < MTIME_OFFSET + 8) {
            reg_offset = MTIME_OFFSET;
            reg_size = 8;
        } else {
            /* Other harts' registers: reads as zero, writes ignored */
            if (!write) {
                std::memset(data, 0, len);
            }
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            return;
        }
        std::uint64_t byte = offset - reg_offset;
        if (byte + len > reg_size || trans.get_byte_enable_ptr() != nullptr) {
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }

        /* Little-endian host: the register bytes are those of the integer */
        std::uint64_t value;
        switch (reg_offset) {
            case MSIP_OFFSET:
                value = msip;
                break;
            case MTIMECMP_OFFSET:
                value = mtimecmp;
                break;
            default:
                value = mtime();
                break;
        }
        auto *bytes = reinterpret_cast<unsigned char *>(&value);
        if (!write) {
            std::memcpy(data, bytes + byte, len);
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            return;
        }
        std::memcpy(bytes + byte, data, len);
        switch (reg_offset) {
            case MSIP_OFFSET: {
                std::uint32_t new_msip = static_cast<std::uint32_t>(value) & 1;
                if (new_msip != msip) {
                    msip = new_msip;
                    setLine(3, msip != 0);
                }
                break;
            }
            case MTIMECMP_OFFSET:
                mtimecmp = value;
                updateTimer();
                break;
            default:
                /* mtime: the counter goes on from the written value */
                platform::mtime_offset = value - sc_core::sc_time_stamp().value() / platform::MTIME_PERIOD_NS;
                updateTimer();
                break;
        }
        trans.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    /* Debug access: the reads have no side effects */
    unsigned int CLINT::transport_dbg(tlm::tlm_generic_payload &trans) {
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        b_transport(trans, delay);
        return trans.get_response_status() == tlm::TLM_OK_RESPONSE ? trans.get_data_length() : 0;
    }
}
