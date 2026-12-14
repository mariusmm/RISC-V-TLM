/**
 @file BusCtrl.h
 @brief Basic TLM-2 Bus controller
 @author Màrius Montón
 @date September 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __BUSCTRL_H__
#define __BUSCTRL_H__

#include <iostream>
#include <fstream>

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include "systemc"

#include "tlm.h"
#include "Platform.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/simple_target_socket.h"

namespace riscv_tlm {

/**
 * Memory mapped Trace peripheral address
 */
#define TRACE_MEMORY_ADDRESS 0x40000000

#define TIMER_MEMORY_ADDRESS_LO 0x40004000
#define TIMER_MEMORY_ADDRESS_HI 0x40004004
#define TIMERCMP_MEMORY_ADDRESS_LO 0x40004008
#define TIMERCMP_MEMORY_ADDRESS_HI 0x4000400C

/* Legacy end of simulation (embedded profile): any access at or above this address */
#define TO_HOST_ADDRESS 0x90000000

/**
 * @brief Simple bus controller
 *
 * This module manages instructon & data bus. It has 2 target ports,
 * cpu_instr_socket and cpu_data_socket that receives accesses from CPU and
 * has 2 initiator ports to access main Memory and Trace module.
 * It will be expanded with more ports when required (for DMA,
 * other peripherals, etc.)
 */
    class BusCtrl : sc_core::sc_module {
    public:
        /**
         * @brief TLM target socket CPU instruction memory bus
         */
        tlm_utils::simple_target_socket<BusCtrl> cpu_instr_socket;

        /**
         * @brief TLM target socket CPU data memory bus
         */
        tlm_utils::simple_target_socket<BusCtrl> cpu_data_socket;

        /**
         * @brief TLM initiator socket Main memory bus
         */
        tlm_utils::simple_initiator_socket<BusCtrl> memory_socket;

        /**
         * @brief TLM initiator socket Trace module
         */
        tlm_utils::simple_initiator_socket<BusCtrl> trace_socket;

        /**
         * @brief TLM initiator socket Trace module
         */
        tlm_utils::simple_initiator_socket<BusCtrl> timer_socket;

        tlm_utils::simple_initiator_socket<BusCtrl> clint_socket;

        tlm_utils::simple_initiator_socket<BusCtrl> uart_socket;

        tlm_utils::simple_initiator_socket<BusCtrl> plic_socket;

        /**
         * @brief constructor
         * @param name module's name
         */
        explicit BusCtrl(sc_core::sc_module_name const &name);

        /**
         * @brief TLM-2 blocking mechanism
         * @param trans transtractino to perform
         * @param delay delay associated to this transaction
         */
        virtual void b_transport(tlm::tlm_generic_payload &trans,
                                 sc_core::sc_time &delay);

        /**
         * @brief Debug access (TLM transport_dbg) at a physical address: the main memory and
         *        the devices, without simulated time and without read side effects. Device
         *        writes are refused while the simulation is not running
         * @return the number of bytes read or written (0 if nothing answers at the address)
         */
        unsigned int transport_dbg(tlm::tlm_generic_payload &trans);

        /**
         * @brief Set the tohost address (riscv-tests convention)
         *
         * A write to this address stops the simulation and stores the
         * written value: 1 means pass, (n << 1) | 1 means test n failed.
         * @param address tohost address
         */
        void setToHost(std::uint64_t address) {
            tohost_enabled = true;
            tohost_address = address;
        }

        /**
         * @brief Address map
         * @param ram_base first address of the main memory
         * @param ram_size main memory size in bytes
         * @param legacy embedded map: legacy Timer, and any access at or above
         *        TO_HOST_ADDRESS (0x90000000) stops the simulation; otherwise (linux) the
         *        CLINT, the PLIC, the UART and the test device
         *
         * Accesses outside the main memory and the devices get TLM_ADDRESS_ERROR_RESPONSE,
         * which the CPU turns into an access fault.
         */
        void setMemoryMap(std::uint64_t ram_base, std::uint64_t ram_size, bool legacy) {
            ram_start = ram_base;
            ram_length = ram_size;
            legacy_map = legacy;
        }

        /**
         * @brief True when the program wrote to the tohost address
         */
        bool toHostWritten() const { return tohost_written; }

        /* linux profile: the test device was written (power off, failure or reboot) */
        bool powerOffRequested() const { return power_off_requested; }

        /* 0: power off or reboot; otherwise the failure code */
        std::uint32_t powerOffCode() const { return power_off_code; }

        /**
         * @brief Value written to the tohost address
         */
        std::uint64_t toHostValue() const { return tohost_value; }

    private:
        std::uint64_t ram_start = 0;
        std::uint64_t ram_length = 0x1000000;
        bool legacy_map = true;
        bool tohost_enabled = false;
        std::uint64_t tohost_address = 0;
        bool tohost_written = false;
        bool power_off_requested = false;
        std::uint32_t power_off_code = 0;

        void testDevice(tlm::tlm_generic_payload &trans);

        /* Debug access to a device, split into accesses of its register width */
        static unsigned int deviceDebug(tlm::tlm_fw_transport_if<> *device, unsigned int width,
                                        tlm::tlm_generic_payload &trans);
        std::uint64_t tohost_value = 0;

        bool data_direct_mem_ptr(tlm::tlm_generic_payload &gp, tlm::tlm_dmi &dmi_data);

        bool instr_direct_mem_ptr(tlm::tlm_generic_payload &,
                                  tlm::tlm_dmi &dmi_data);

        void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end);
    };
}
#endif
