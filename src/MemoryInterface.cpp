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
 * Access data memory to get data, outside the DMI region (devices, or the RAM before the
 * DMI pointer is known)
 * @param  addr physical address to access to
 * @param size size of the data to read in bytes
 * @param tval value for mtval/stval if the access faults (the virtual address)
 * @param fault exception cause if nothing answers at the address (load or store access fault)
 * @return data value read
 */
    std::uint32_t MemoryInterface::readBusSlow(std::uint64_t addr, int size, std::uint64_t tval, std::uint64_t fault) {
        std::uint32_t data = 0;

        transport(tlm::TLM_READ_COMMAND, addr, reinterpret_cast<unsigned char *>(&data), size);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: access fault */
            throw MemoryTrap{fault, tval};
        }

        return data;
    }

/**
 * @brief Access data memory to write data, outside the DMI region
 * @param addr physical address to access to
 * @param data data to write
 * @param size size of the data to write in bytes
 * @param tval value for mtval/stval if the access faults (the virtual address)
 */
    void MemoryInterface::writeBusSlow(std::uint64_t addr, std::uint32_t data, int size, std::uint64_t tval) {
        transport(tlm::TLM_WRITE_COMMAND, addr, reinterpret_cast<unsigned char *>(&data), size);

        if (trans.is_response_error()) {
            /* Nothing at this physical address: store/AMO access fault */
            throw MemoryTrap{STORE_ACCESS_FAULT, tval};
        }
    }

    void MemoryInterface::accessMisaligned(std::uint64_t addr, unsigned char *bytes, int size, AccessType type,
                                           bool write) {
        constexpr std::uint64_t PAGE = 4096;
        const bool store = write || type == AccessType::Store;

        /* The access in at most two parts, one per page */
        std::uint64_t first = PAGE - (addr & (PAGE - 1));
        std::uint64_t length[2] = {std::min<std::uint64_t>(first, static_cast<std::uint64_t>(size)), 0};
        length[1] = static_cast<std::uint64_t>(size) - length[0];
        std::uint64_t physical[2] = {addr, addr + length[0]};
        if (translator != nullptr) {
            physical[0] = translator->translateCached(addr, type);
            if (length[1] != 0) {
                try {
                    physical[1] = translator->translateCached(addr + length[0], type);
                } catch (const MemoryTrap &trap) {
                    /* A fault in the second page: tval is the address of the access */
                    throw MemoryTrap{trap.cause, addr};
                }
            }
        }
        if (watchpoints != nullptr) {
            watchpoints->check(addr, size, !write, store);
        }

        for (int part = 0; part < 2; ++part) {
            if (length[part] != 0
                && (physical[part] - ram_start >= ram_length || length[part] > ram_start + ram_length - physical[part])) {
                /* Not RAM: a device (a debug read, which has no side effects, answers) or nothing */
                unsigned char probe = 0;
                tlm::tlm_generic_payload dbg;
                dbg.set_command(tlm::TLM_READ_COMMAND);
                dbg.set_address(physical[part]);
                dbg.set_data_ptr(&probe);
                dbg.set_data_length(1);
                if (data_bus->transport_dbg(dbg) == 0) {
                    throw MemoryTrap{store ? STORE_ACCESS_FAULT : LOAD_ACCESS_FAULT, addr};
                }
                throw MemoryTrap{store ? STORE_ADDRESS_MISALIGNED : LOAD_ADDRESS_MISALIGNED, addr};
            }
        }

        unsigned char *data = bytes;
        for (int part = 0; part < 2; ++part) {
            const auto count = static_cast<int>(length[part]);
            if (count == 0) {
                continue;
            }
            if (inDmi(physical[part], count)) {
                unsigned char *host = dmi_ptr + (physical[part] - dmi_start);
                if (write) {
                    std::memcpy(host, data, length[part]);
                } else {
                    std::memcpy(data, host, length[part]);
                }
            } else {
                /* The RAM without DMI (the bus refuses it while tohost is watched): byte by byte */
                for (int i = 0; i < count; ++i) {
                    if (write) {
                        writeBusSlow(physical[part] + i, data[i], 1, addr);
                    } else {
                        data[i] = static_cast<unsigned char>(readBusSlow(physical[part] + i, 1, addr, LOAD_ACCESS_FAULT));
                    }
                }
            }
            data += length[part];
        }
    }
}
