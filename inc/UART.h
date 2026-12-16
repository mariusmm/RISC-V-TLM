/*!
 \file UART.h
 \brief NS16550A UART (8-bit registers), console on stdin/stdout
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __UART_H__
#define __UART_H__

#include <cstdint>
#include <deque>
#include <functional>

#include <termios.h>

#include "systemc"
#include "tlm.h"
#include "tlm_utils/simple_target_socket.h"

namespace riscv_tlm::peripherals {

    /**
     * @brief NS16550A UART: registers at byte offsets 0 to 7 (reg-shift 0, reg-io-width 1)
     *
     * Transmitted bytes go to stdout at once, so the transmitter is always empty.
     * Received bytes come from stdin, polled every 100 us of simulated time
     * (a 16-byte FIFO). If stdin is a terminal, it is put in non-canonical mode
     * without echo while the simulator runs (Ctrl+C still works).
     * Loopback mode (MCR bit 4) sends transmitted bytes back to the receiver.
     * Interrupts: received data and transmitter empty, as a level (setIrqHandler).
     */
    class UART : sc_core::sc_module {
    public:
        tlm_utils::simple_target_socket<UART> socket;

        /**
         * @brief Constructor
         * @param name Module name
         * @param base first address of the UART registers
         * @param start_console true: the console (stdin polling, terminal mode) starts at once;
         *        false: it starts at the first access of the program to the UART, so that a
         *        program that does not use it sees no change in the terminal or stdin
         */
        UART(sc_core::sc_module_name const &name, std::uint64_t base, bool start_console);

        ~UART() override;

        /* Called when the interrupt output changes */
        void setIrqHandler(std::function<void(bool)> handler) { irq_handler = std::move(handler); }

        static constexpr unsigned int FIFO_SIZE = 16;

    private:
        static constexpr std::uint8_t IER_RDI = 0x01;    /* received data available */
        static constexpr std::uint8_t IER_THRI = 0x02;   /* transmitter holding register empty */
        static constexpr std::uint8_t IIR_NO_INT = 0x01;
        static constexpr std::uint8_t IIR_THRI = 0x02;
        static constexpr std::uint8_t IIR_RDI = 0x04;
        static constexpr std::uint8_t IIR_FIFO = 0xC0;
        static constexpr std::uint8_t FCR_ENABLE = 0x01;
        static constexpr std::uint8_t FCR_CLEAR_RX = 0x02;
        static constexpr std::uint8_t LCR_DLAB = 0x80;
        static constexpr std::uint8_t MCR_LOOP = 0x10;
        static constexpr std::uint8_t LSR_DR = 0x01;
        static constexpr std::uint8_t LSR_THRE = 0x20;
        static constexpr std::uint8_t LSR_TEMT = 0x40;

        std::uint64_t base;
        bool enabled;   /* the console has started */
        std::function<void(bool)> irq_handler;
        bool irq_level = false;

        std::deque<std::uint8_t> rx_fifo;
        std::uint8_t ier = 0;
        std::uint8_t fcr = 0;
        std::uint8_t lcr = 0;
        std::uint8_t mcr = 0;
        std::uint8_t scr = 0;
        std::uint8_t dll = 0;
        std::uint8_t dlm = 0;
        bool thr_interrupt = false;   /* THRE interrupt pending (until IIR is read or THR written) */

        sc_core::sc_event console_started;

        bool stdin_open = true;
        bool terminal_changed = false;
        struct termios saved_terminal {};

        void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay);
        unsigned int transport_dbg(tlm::tlm_generic_payload &trans);

        /* peek: a debugger read, without side effects (RBR pop, THRE interrupt clear) */
        std::uint8_t readRegister(unsigned int offset, bool peek = false);

        void writeRegister(unsigned int offset, std::uint8_t value);

        [[noreturn]] void pollInput();

        void receive(std::uint8_t byte);

        void updateIrq();

        void restoreTerminal();

        /* Take over the console: stdin polling and, for a terminal, the terminal mode */
        void startConsole();
    };
}

#endif /* __UART_H__ */
