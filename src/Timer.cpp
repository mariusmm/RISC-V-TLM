/*!
 \file Timer.cpp
 \brief Basic TLM-2 Timer module
 \author Màrius Montón
 \date January 2019
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Timer.h"
#include <cstdint>

namespace riscv_tlm::peripherals {

    SC_HAS_PROCESS(Timer);

    Timer::Timer(sc_core::sc_module_name const &name) :
            sc_module(name), socket("timer_socket"), m_mtime(0), m_mtimecmp(0) {

        socket.register_b_transport(this, &Timer::b_transport);
        socket.register_transport_dbg(this, &Timer::transport_dbg);

        SC_THREAD(run);
    }

    [[noreturn]] void Timer::run() {

        auto *irq_trans = new tlm::tlm_generic_payload;
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        std::uint32_t cause = 1 << 31 | 0x07;     // Machine timer interrupt
        irq_trans->set_command(tlm::TLM_WRITE_COMMAND);
        irq_trans->set_data_ptr(reinterpret_cast<unsigned char *>(&cause));
        irq_trans->set_data_length(4);
        irq_trans->set_streaming_width(4);
        irq_trans->set_byte_enable_ptr(nullptr);
        irq_trans->set_dmi_allowed(false);
        irq_trans->set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        irq_trans->set_address(0);

        while (true) {
            wait(timer_event);
            irq_line->b_transport(*irq_trans, delay);
        }
    }

    void Timer::scheduleInterrupt() {
        /* mtime is the simulated time (ns), mtimecmp an absolute value: the interrupt comes
           mtimecmp - now from now, at once if mtimecmp is already past. A new mtimecmp replaces
           the pending one (notify() alone would keep an earlier pending notification) */
        std::uint64_t now = sc_core::sc_time_stamp().value();
        std::uint64_t compare = m_mtimecmp.to_uint64();
        timer_event.cancel();
        if (compare <= now) {
            timer_event.notify(sc_core::SC_ZERO_TIME);
        } else {
            timer_event.notify(sc_core::sc_time::from_value(compare - now));
        }
    }

    void Timer::b_transport(tlm::tlm_generic_payload &trans,
                            sc_core::sc_time &delay) {

        const sc_dt::uint64 addr = trans.get_address();
        unsigned char *ptr = trans.get_data_ptr();
        const unsigned int len = trans.get_data_length();
        delay = sc_core::SC_ZERO_TIME;

        /* mtime at +0 and mtimecmp at +8, 64 bits each: a 4-byte access reads or writes one half,
           an 8-byte access the whole register */
        const std::uint64_t offset = addr - TIMER_MEMORY_ADDRESS_LO;
        if ((len != 4 && len != 8) || offset >= 16 || offset % len != 0) {
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }
        const bool compare = offset >= 8;
        const unsigned int shift = static_cast<unsigned int>(offset % 8) * 8;
        const std::uint64_t mask = len == 8 ? ~std::uint64_t{0} : std::uint64_t{0xFFFFFFFF} << shift;
        sc_dt::sc_uint<64> &reg = compare ? m_mtimecmp : m_mtime;

        if (trans.get_command() == tlm::TLM_WRITE_COMMAND) {
            std::uint64_t value = 0;
            memcpy(&value, ptr, len);
            reg = (reg.to_uint64() & ~mask) | ((value << shift) & mask);
            /* Every write to mtimecmp moves the interrupt (a program writes the halves in the
               order it likes: Zephyr writes the high half last, FreeRTOS the low half first) */
            if (compare) {
                scheduleInterrupt();
            }
        } else {
            /* mtime is the simulated time, whichever half is read */
            if (!compare) {
                m_mtime = sc_core::sc_time_stamp().value();
            }
            const std::uint64_t value = (reg.to_uint64() & mask) >> shift;
            memcpy(ptr, &value, len);
        }

        trans.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    /* Debug access: the reads have no side effects */
    unsigned int Timer::transport_dbg(tlm::tlm_generic_payload &trans) {
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        b_transport(trans, delay);
        return trans.get_response_status() == tlm::TLM_OK_RESPONSE ? trans.get_data_length() : 0;
    }
}
