/*!
 \file MemoryInterface.cpp
 \brief CPU to Memory Interface class
 \author Màrius Montón
 \date May 2020
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstring>

#include "MemoryInterface.h"

namespace riscv_tlm {

    MemoryInterface::MemoryInterface() :
            data_bus("data_bus") {
        data_bus.register_invalidate_direct_mem_ptr(this, &MemoryInterface::invalidate_direct_mem_ptr);
    }

    void MemoryInterface::invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end) {
        (void) start;
        (void) end;
        dmi_valid = false;
    }

/**
 * @brief Bus access through b_transport (devices, or the RAM until the DMI pointer is known)
 */
    void MemoryInterface::transport(tlm::tlm_command command, std::uint64_t addr, unsigned char *data, int size) {
        /* Temporal decoupling: bring simulated time to the CPU's local time first */
        if (quantum_keeper != nullptr) {
            quantum_keeper->sync();
        }

        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        trans.set_command(command);
        trans.set_data_ptr(data);
        trans.set_data_length(size);
        trans.set_streaming_width(4); // = data_length to indicate no streaming
        trans.set_byte_enable_ptr(nullptr); // 0 indicates unused
        trans.set_dmi_allowed(false); // Mandatory initial value
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        trans.set_address(addr);

        data_bus->b_transport(trans, delay);

        /* The access may have scheduled an event (a new mtimecmp): end the local quantum there */
        if (quantum_keeper != nullptr) {
            quantum_keeper->reset();
        }

        if (!dmi_valid && trans.is_response_ok() && trans.is_dmi_allowed()) {
            tlm::tlm_generic_payload dmi_request;
            tlm::tlm_dmi dmi_data;
            dmi_request.set_address(addr);
            dmi_request.set_command(command);
            if (data_bus->get_direct_mem_ptr(dmi_request, dmi_data) && dmi_data.is_read_write_allowed()) {
                dmi_ptr = dmi_data.get_dmi_ptr();
                dmi_start = dmi_data.get_start_address();
                dmi_end = dmi_data.get_end_address();
                dmi_valid = true;
            }
        }
    }

/**
 * Access data memory to get data
 * @param  addr physical address to access to
 * @param size size of the data to read in bytes
 * @param tval value for mtval/stval if the access faults (the virtual address)
 * @param fault exception cause if nothing answers at the address (load or store access fault)
 * @return data value read
 */
    std::uint32_t MemoryInterface::readBus(std::uint64_t addr, int size, std::uint64_t tval, std::uint64_t fault) {
        std::uint32_t data = 0;

        if (inDmi(addr, size)) [[likely]] {
            std::memcpy(&data, dmi_ptr + (addr - dmi_start), size);
            return data;
        }

        transport(tlm::TLM_READ_COMMAND, addr, reinterpret_cast<unsigned char *>(&data), size);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: access fault */
            throw MemoryTrap{fault, tval};
        }

        return data;
    }

/**
 * @brief Access data memory to write data
 * @param addr physical address to access to
 * @param data data to write
 * @param size size of the data to write in bytes
 * @param tval value for mtval/stval if the access faults (the virtual address)
 */
    void MemoryInterface::writeBus(std::uint64_t addr, std::uint32_t data, int size, std::uint64_t tval) {
        if (inDmi(addr, size)) [[likely]] {
            std::memcpy(dmi_ptr + (addr - dmi_start), &data, size);
            return;
        }

        transport(tlm::TLM_WRITE_COMMAND, addr, reinterpret_cast<unsigned char *>(&data), size);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: store/AMO access fault */
            throw MemoryTrap{STORE_ACCESS_FAULT, tval};
        }
    }
}
