/*!
 \file UART.cpp
 \brief NS16550A UART (8-bit registers), console on stdin/stdout
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#include "UART.h"

#include <cstring>
#include <poll.h>
#include <unistd.h>

namespace riscv_tlm::peripherals {

    SC_HAS_PROCESS(UART);

    UART::UART(sc_core::sc_module_name const &name, std::uint64_t base, bool start_console) :
            sc_module(name), socket("uart_socket"), base(base), enabled(false) {
        socket.register_b_transport(this, &UART::b_transport);
        socket.register_transport_dbg(this, &UART::transport_dbg);
        SC_THREAD(pollInput);
        if (start_console) {
            startConsole();
        }
    }

    void UART::startConsole() {
        if (enabled) {
            return;
        }
        enabled = true;
        /* Characters as they are typed, without local echo (the guest echoes them) */
        if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &saved_terminal) == 0) {
            struct termios raw = saved_terminal;
            raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            terminal_changed = tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
        }
        /* pollInput waits for this only when the console starts during the simulation */
        if (sc_core::sc_is_running()) {
            console_started.notify(sc_core::SC_ZERO_TIME);
        }
    }

    UART::~UART() {
        restoreTerminal();
    }

    void UART::restoreTerminal() {
        if (terminal_changed) {
            tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
            terminal_changed = false;
        }
    }

    [[noreturn]] void UART::pollInput() {
        /* Simulated time between two checks of stdin (10000 instructions at 100 MHz) */
        const sc_core::sc_time poll_period(100, sc_core::SC_US);
        if (!enabled) {
            sc_core::wait(console_started);
        }
        while (true) {
            sc_core::wait(poll_period);
            /* Read what is there, without blocking, while the FIFO has room */
            while (stdin_open && rx_fifo.size() < FIFO_SIZE) {
                struct pollfd pfd = {STDIN_FILENO, POLLIN, 0};
                if (poll(&pfd, 1, 0) <= 0 || (pfd.revents & (POLLIN | POLLHUP)) == 0) {
                    break;
                }
                std::uint8_t byte;
                if (read(STDIN_FILENO, &byte, 1) != 1) {
                    stdin_open = false;   /* end of input (e.g. /dev/null) */
                    break;
                }
                receive(byte);
            }
        }
    }

    void UART::receive(std::uint8_t byte) {
        if (rx_fifo.size() < FIFO_SIZE) {
            rx_fifo.push_back(byte);
        }
        updateIrq();
    }

    void UART::updateIrq() {
        bool level = ((ier & IER_RDI) && !rx_fifo.empty()) || ((ier & IER_THRI) && thr_interrupt);
        if (level != irq_level) {
            irq_level = level;
            if (irq_handler) {
                irq_handler(level);
            }
        }
    }

    std::uint8_t UART::readRegister(unsigned int offset, bool peek) {
        bool dlab = lcr & LCR_DLAB;
        switch (offset) {
            case 0:
                if (dlab) {
                    return dll;
                } else {
                    std::uint8_t byte = 0;
                    if (!rx_fifo.empty()) {
                        byte = rx_fifo.front();
                        if (!peek) {
                            rx_fifo.pop_front();
                            updateIrq();
                        }
                    }
                    return byte;
                }
            case 1:
                return dlab ? dlm : ier;
            case 2: {
                std::uint8_t iir = IIR_NO_INT;
                if ((ier & IER_RDI) && !rx_fifo.empty()) {
                    iir = IIR_RDI;
                } else if ((ier & IER_THRI) && thr_interrupt) {
                    iir = IIR_THRI;
                    if (!peek) {
                        thr_interrupt = false;   /* reading IIR clears a THRE interrupt */
                        updateIrq();
                    }
                }
                return iir | ((fcr & FCR_ENABLE) ? IIR_FIFO : 0);
            }
            case 3:
                return lcr;
            case 4:
                return mcr;
            case 5:
                return LSR_THRE | LSR_TEMT | (rx_fifo.empty() ? 0 : LSR_DR);
            case 6:
                if (mcr & MCR_LOOP) {
                    /* CTS = RTS, DSR = DTR, RI = OUT1, DCD = OUT2 */
                    return static_cast<std::uint8_t>(((mcr & 0x02) << 3) | ((mcr & 0x01) << 5)
                                                     | ((mcr & 0x04) << 4) | ((mcr & 0x08) << 4));
                }
                return 0xB0;   /* DCD, DSR, CTS: a terminal is connected */
            default:
                return scr;
        }
    }

    void UART::writeRegister(unsigned int offset, std::uint8_t value) {
        bool dlab = lcr & LCR_DLAB;
        switch (offset) {
            case 0:
                if (dlab) {
                    dll = value;
                    return;
                }
                if (mcr & MCR_LOOP) {
                    receive(value);
                } else if (enabled) {
                    ssize_t written = write(STDOUT_FILENO, &value, 1);
                    (void) written;
                }
                thr_interrupt = true;   /* sent at once: the holding register is empty again */
                break;
            case 1:
                if (dlab) {
                    dlm = value;
                    return;
                }
                /* Enabling the THRE interrupt with an empty transmitter raises it */
                if ((value & IER_THRI) && !(ier & IER_THRI)) {
                    thr_interrupt = true;
                }
                ier = value & 0x0F;
                break;
            case 2:
                fcr = value;
                if (value & FCR_CLEAR_RX) {
                    rx_fifo.clear();
                }
                break;
            case 3:
                lcr = value;
                return;
            case 4:
                mcr = value & 0x1F;
                return;
            case 7:
                scr = value;
                return;
            default:
                return;   /* LSR and MSR are read-only */
        }
        updateIrq();
    }

    void UART::b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
        std::uint64_t offset = trans.get_address() - base;
        unsigned int len = trans.get_data_length();
        unsigned char *data = trans.get_data_ptr();
        delay = sc_core::SC_ZERO_TIME;
        startConsole();

        /* Byte registers; a wider access reads or writes the register at its first byte */
        if (offset >= 8 || len == 0) {
            if (trans.get_command() == tlm::TLM_READ_COMMAND) {
                std::memset(data, 0, len);
            }
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            return;
        }
        if (trans.get_command() == tlm::TLM_READ_COMMAND) {
            std::memset(data, 0, len);
            data[0] = readRegister(static_cast<unsigned int>(offset));
        } else if (trans.get_command() == tlm::TLM_WRITE_COMMAND) {
            writeRegister(static_cast<unsigned int>(offset), data[0]);
        }
        trans.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    unsigned int UART::transport_dbg(tlm::tlm_generic_payload &trans) {
        std::uint64_t offset = trans.get_address() - base;
        unsigned int len = trans.get_data_length();
        unsigned char *data = trans.get_data_ptr();
        if (trans.get_command() == tlm::TLM_WRITE_COMMAND) {
            sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
            b_transport(trans, delay);
            return len;
        }
        std::memset(data, 0, len);
        if (offset < 8 && len != 0) {
            data[0] = readRegister(static_cast<unsigned int>(offset), true);
        }
        return len;
    }
}
