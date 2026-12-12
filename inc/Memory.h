/*!
 \file Memory.h
 \brief Basic TLM-2 memory model
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __MEMORY_H__
#define __MEMORY_H__

#include <iostream>
#include <fstream>

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include <vector>

#include "systemc"

#include "tlm.h"
#include "tlm_utils/simple_target_socket.h"

#include "spdlog/spdlog.h"
#include "spdlog/sinks/basic_file_sink.h"

namespace riscv_tlm {
/**
 * @brief Basic TLM-2 memory
 */
    class Memory : sc_core::sc_module {
    public:
        // TLM-2 socket, defaults to 32-bits wide, base protocol
        tlm_utils::simple_target_socket<Memory> socket;

        /* Default RAM of the embedded profile: 16 MiB at address 0 */
        static constexpr std::uint64_t DEFAULT_BASE = 0;
        static constexpr std::uint64_t DEFAULT_SIZE = 0x1000000;

        const sc_core::sc_time LATENCY;

        Memory(sc_core::sc_module_name const &name, std::string const &filename,
               std::uint64_t base = DEFAULT_BASE, std::uint64_t size = DEFAULT_SIZE);

        explicit Memory(const sc_core::sc_module_name &name,
                        std::uint64_t base = DEFAULT_BASE, std::uint64_t size = DEFAULT_SIZE);

        std::uint64_t getBase() const { return base; }
        std::uint64_t getSize() const { return mem.size(); }

        /**
         * @brief true if [address, address + length) is inside the memory
         */
        bool contains(std::uint64_t address, std::uint64_t length = 1) const {
            return address >= base && address - base <= mem.size() && length <= mem.size() - (address - base);
        }

        ~Memory() override;

        /**
         * @brief Entry point of the program file (ELF entry or HEX start address record)
         * @return Initial PC (0 if the file gives none)
         */
        std::uint64_t getEntryPoint() const { return program_counter; }

        /**
         * @brief Load a program file: ELF (PT_LOAD segments at their physical address) or Intel HEX
         *
         * The format is detected from the content. Sets the entry point.
         */
        void loadFile(const std::string &filename);

        /**
         * @brief Load a raw binary file at a physical address
         */
        void loadBinary(const std::string &filename, std::uint64_t address);

        /**
         * @brief Copy bytes (e.g. a generated device tree) to a physical address
         */
        void loadData(const std::vector<std::uint8_t> &data, std::uint64_t address, const std::string &what) {
            write(address, data.data(), data.size(), what);
        }

        /**
         * @brief Address of the "tohost" symbol of the loaded ELF file, if it has one
         */
        bool getToHostSymbol(std::uint64_t &address) const {
            address = tohost_symbol;
            return has_tohost_symbol;
        }

        // TLM-2 blocking transport method
        virtual void b_transport(tlm::tlm_generic_payload &trans,
                                 sc_core::sc_time &delay);

        // *********************************************
        // TLM-2 forward DMI method
        // *********************************************
        virtual bool get_direct_mem_ptr(tlm::tlm_generic_payload &trans,
                                        tlm::tlm_dmi &dmi_data);

        // *********************************************
        // TLM-2 debug transport method
        // *********************************************
        virtual unsigned int transport_dbg(tlm::tlm_generic_payload &trans);

    private:

        /**
         * @brief Memory array in bytes
         */
        std::vector<uint8_t> mem;

        /**
         * @brief Physical address of the first byte
         */
        std::uint64_t base;

        /**
         * @brief Log class
         */
        std::shared_ptr<spdlog::logger> logger;

        /**
         * @brief Program counter (PC) read from hex file
         */
        std::uint64_t program_counter;

        /**
         * @brief DMI can be used?
         */
        bool dmi_allowed;

        /**
         * @brief Read Intel hex file
         * @param filename file name to read
         */
        void readHexFile(const std::string &filename);

        /**
         * @brief Load an ELF file (32 or 64 bits, little endian)
         * @param filename file name, for the messages
         * @param data the whole file
         */
        void readElfFile(const std::string &filename, const std::vector<std::uint8_t> &data);

        /**
         * @brief Copy bytes to physical memory, checking the range
         */
        void write(std::uint64_t address, const std::uint8_t *data, std::uint64_t length, const std::string &what);

        bool has_tohost_symbol = false;
        std::uint64_t tohost_symbol = 0;
    };
}
#endif /* __MEMORY_H__ */
