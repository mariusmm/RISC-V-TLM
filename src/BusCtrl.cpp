/**
 @file BusCtrl.cpp
 @brief Basic TLM-2 Bus controller
 @author Màrius Montón
 @date September 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BusCtrl.h"

#include <algorithm>
#include <cstring>

namespace riscv_tlm {

    SC_HAS_PROCESS(BusCtrl);

    BusCtrl::BusCtrl(sc_core::sc_module_name const &name) :
            sc_module(name), cpu_instr_socket("cpu_instr_socket"), cpu_data_socket(
            "cpu_data_socket"), memory_socket("memory_socket"), trace_socket(
            "trace_socket") {
        cpu_instr_socket.register_b_transport(this, &BusCtrl::b_transport);
        cpu_data_socket.register_b_transport(this, &BusCtrl::b_transport);
        cpu_data_socket.register_transport_dbg(this, &BusCtrl::transport_dbg);

        cpu_instr_socket.register_get_direct_mem_ptr(this,
                                                     &BusCtrl::instr_direct_mem_ptr);
        cpu_data_socket.register_get_direct_mem_ptr(this,
                                                    &BusCtrl::data_direct_mem_ptr);
        memory_socket.register_invalidate_direct_mem_ptr(this,
                                                         &BusCtrl::invalidate_direct_mem_ptr);
    }

    void BusCtrl::testDevice(tlm::tlm_generic_payload &trans) {
        if (trans.get_command() == tlm::TLM_READ_COMMAND) {
            std::memset(trans.get_data_ptr(), 0, trans.get_data_length());
            return;
        }
        std::uint32_t value = 0;
        std::memcpy(&value, trans.get_data_ptr(), std::min<std::size_t>(trans.get_data_length(), sizeof(value)));
        switch (value & 0xFFFF) {
            case platform::TEST_PASS:
                std::cout << std::endl << "Power off" << std::endl;
                break;
            case platform::TEST_RESET:
                std::cout << std::endl << "Reboot requested: the simulation ends" << std::endl;
                break;
            case platform::TEST_FAIL:
                power_off_code = value >> 16 != 0 ? value >> 16 : 1;
                break;
            default:
                return;
        }
        power_off_requested = true;
        sc_core::sc_stop();
    }

    unsigned int BusCtrl::deviceDebug(tlm::tlm_fw_transport_if<> *device, unsigned int width,
                                      tlm::tlm_generic_payload &trans) {
        const std::uint64_t start = trans.get_address();
        const unsigned int len = trans.get_data_length();
        unsigned char *data = trans.get_data_ptr();
        const bool write = trans.get_command() == tlm::TLM_WRITE_COMMAND;

        unsigned int done = 0;
        while (done < len) {
            std::uint64_t addr = start + done;
            std::uint64_t word = addr & ~static_cast<std::uint64_t>(width - 1);
            auto first = static_cast<unsigned int>(addr - word);
            unsigned int count = std::min(width - first, len - done);

            unsigned char buffer[8] = {};
            tlm::tlm_generic_payload part;
            part.set_address(word);
            part.set_data_ptr(buffer);
            part.set_data_length(width);
            /* A partial write keeps the other bytes of the register */
            if (!write || count != width) {
                part.set_command(tlm::TLM_READ_COMMAND);
                if (device->transport_dbg(part) != width) {
                    break;
                }
            }
            if (write) {
                std::memcpy(buffer + first, data + done, count);
                part.set_command(tlm::TLM_WRITE_COMMAND);
                if (device->transport_dbg(part) != width) {
                    break;
                }
            } else {
                std::memcpy(data + done, buffer + first, count);
            }
            done += count;
        }
        return done;
    }

    unsigned int BusCtrl::transport_dbg(tlm::tlm_generic_payload &trans) {
        const std::uint64_t address = trans.get_address();
        const unsigned int len = trans.get_data_length();

        if (address - ram_start < ram_length) {
            trans.set_data_length(static_cast<unsigned int>(
                    std::min<std::uint64_t>(len, ram_start + ram_length - address)));
            unsigned int done = memory_socket->transport_dbg(trans);
            trans.set_data_length(len);
            return done;
        }

        /* The device, its end address and its register width */
        tlm::tlm_fw_transport_if<> *device = nullptr;
        std::uint64_t device_end = 0;
        unsigned int width = 4;
        if (!legacy_map) {
            if (address - platform::UART_BASE < platform::UART_SIZE) {
                device = uart_socket.operator->();
                device_end = platform::UART_BASE + platform::UART_SIZE;
                width = 1;
            } else if (address - platform::PLIC_BASE < platform::PLIC_SIZE) {
                device = plic_socket.operator->();
                device_end = platform::PLIC_BASE + platform::PLIC_SIZE;
            } else if (address - platform::CLINT_BASE < platform::CLINT_SIZE) {
                device = clint_socket.operator->();
                device_end = platform::CLINT_BASE + platform::CLINT_SIZE;
            } else if (address - platform::TEST_BASE < platform::TEST_SIZE) {
                /* The test device reads as zero; a debugger write must not power off */
                if (trans.get_command() != tlm::TLM_READ_COMMAND) {
                    return 0;
                }
                auto count = static_cast<unsigned int>(
                        std::min<std::uint64_t>(len, platform::TEST_BASE + platform::TEST_SIZE - address));
                std::memset(trans.get_data_ptr(), 0, count);
                return count;
            }
        } else if (address - TIMER_MEMORY_ADDRESS_LO < 16) {
            device = timer_socket.operator->();
            device_end = TIMER_MEMORY_ADDRESS_LO + 16;
        } else if (address - platform::EMBEDDED_UART_BASE < platform::UART_SIZE) {
            device = uart_socket.operator->();
            device_end = platform::EMBEDDED_UART_BASE + platform::UART_SIZE;
            width = 1;
        }
        /* The Trace peripheral is on both profiles, as in b_transport */
        if (device == nullptr && address - TRACE_MEMORY_ADDRESS < 4) {
            device = trace_socket.operator->();
            device_end = TRACE_MEMORY_ADDRESS + 4;
            width = 1;
        }
        if (device == nullptr) {
            return 0;
        }
        /* Before sc_start a device write could raise an interrupt line, whose socket is not
           bound until the end of elaboration: device registers are read-only then */
        if (trans.get_command() == tlm::TLM_WRITE_COMMAND && !sc_core::sc_is_running()) {
            return 0;
        }

        trans.set_data_length(static_cast<unsigned int>(std::min<std::uint64_t>(len, device_end - address)));
        unsigned int done = deviceDebug(device, width, trans);
        trans.set_data_length(len);
        return done;
    }

    void BusCtrl::b_transport(tlm::tlm_generic_payload &trans,
                              sc_core::sc_time &delay) {

        if (tohost_enabled && trans.get_address() == tohost_address
            && trans.get_command() == tlm::TLM_WRITE_COMMAND) {
            std::uint32_t value = 0;
            std::memcpy(&value, trans.get_data_ptr(),
                        std::min<std::size_t>(trans.get_data_length(), sizeof(value)));
            tohost_written = true;
            tohost_value = value;
            trans.set_response_status(tlm::TLM_OK_RESPONSE);
            sc_core::sc_stop();
            return;
        }

        sc_dt::uint64 address = trans.get_address();

        /* Devices set their own response; unmapped addresses get an address error */
        trans.set_response_status(tlm::TLM_OK_RESPONSE);

        if (address - ram_start < ram_length) [[likely]] {
            memory_socket->b_transport(trans, delay);
            return;
        }

        if (!legacy_map) {
            if (address - platform::UART_BASE < platform::UART_SIZE) {
                uart_socket->b_transport(trans, delay);
                return;
            }
            if (address - platform::TEST_BASE < platform::TEST_SIZE) {
                testDevice(trans);
                return;
            }
            if (address - platform::PLIC_BASE < platform::PLIC_SIZE) {
                plic_socket->b_transport(trans, delay);
                return;
            }
            if (address - platform::CLINT_BASE < platform::CLINT_SIZE) {
                clint_socket->b_transport(trans, delay);
                return;
            }
        } else if (address - platform::EMBEDDED_UART_BASE < platform::UART_SIZE) {
            uart_socket->b_transport(trans, delay);
            return;
        }

        switch (address / 4) {
            case TIMER_MEMORY_ADDRESS_HI / 4:
            case TIMER_MEMORY_ADDRESS_LO / 4:
            case TIMERCMP_MEMORY_ADDRESS_HI / 4:
            case TIMERCMP_MEMORY_ADDRESS_LO / 4:
                if (!legacy_map) {
                    break;
                }
                timer_socket->b_transport(trans, delay);
                return;
            case TRACE_MEMORY_ADDRESS / 4:
                trace_socket->b_transport(trans, delay);
                return;
            default:
                break;
        }

        if (legacy_map && address >= TO_HOST_ADDRESS) {
            std::cout << "To host\n" << std::flush;
            sc_core::sc_stop();
            return;
        }

        trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
#if 0
        if (cmd == tlm::TLM_READ_COMMAND) {
          log->SC_log(Log::DEBUG) << "RD Address: @0x" << hex << adr << dec << endl;
        } else {
          log->SC_log(Log::DEBUG) << "WR Address: @0x" << hex << adr << dec << endl;
        }
#endif
    }

    bool BusCtrl::instr_direct_mem_ptr(tlm::tlm_generic_payload &gp,
                                       tlm::tlm_dmi &dmi_data) {
        return memory_socket->get_direct_mem_ptr(gp, dmi_data);
    }

    bool BusCtrl::data_direct_mem_ptr(tlm::tlm_generic_payload &gp,
                                      tlm::tlm_dmi &dmi_data) {
        /* The tohost word is in RAM: its write must come through b_transport */
        if (tohost_enabled) {
            return false;
        }
        return memory_socket->get_direct_mem_ptr(gp, dmi_data);
    }

    void BusCtrl::invalidate_direct_mem_ptr(sc_dt::uint64 start,
                                            sc_dt::uint64 end) {
        cpu_instr_socket->invalidate_direct_mem_ptr(start, end);
        cpu_data_socket->invalidate_direct_mem_ptr(start, end);
    }
}