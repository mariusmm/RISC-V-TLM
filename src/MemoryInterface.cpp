/*!
 \file MemoryInterface.cpp
 \brief CPU to Memory Interface class
 \author Màrius Montón
 \date May 2020
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MemoryInterface.h"

namespace riscv_tlm {

    MemoryInterface::MemoryInterface() :
            data_bus("data_bus") {}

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
        tlm::tlm_generic_payload trans;
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;

        trans.set_command(tlm::TLM_READ_COMMAND);
        trans.set_data_ptr(reinterpret_cast<unsigned char *>(&data));
        trans.set_data_length(size);
        trans.set_streaming_width(4); // = data_length to indicate no streaming
        trans.set_byte_enable_ptr(nullptr); // 0 indicates unused
        trans.set_dmi_allowed(false); // Mandatory initial value
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        trans.set_address(addr);

        data_bus->b_transport(trans, delay);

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
        tlm::tlm_generic_payload trans;
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;

        trans.set_command(tlm::TLM_WRITE_COMMAND);
        trans.set_data_ptr(reinterpret_cast<unsigned char *>(&data));
        trans.set_data_length(size);
        trans.set_streaming_width(4); // = data_length to indicate no streaming
        trans.set_byte_enable_ptr(nullptr); // 0 indicates unused
        trans.set_dmi_allowed(false); // Mandatory initial value
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        trans.set_address(addr);

        data_bus->b_transport(trans, delay);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: store/AMO access fault */
            throw MemoryTrap{STORE_ACCESS_FAULT, tval};
        }
    }
}