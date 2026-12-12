/*!
 \file Memory.cpp
 \brief Basic TLM-2 memory model
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstring>
#include <iterator>

#include "Memory.h"

namespace riscv_tlm {

    SC_HAS_PROCESS(Memory);

    Memory::Memory(sc_core::sc_module_name const &name, std::string const &filename,
                   std::uint64_t base_address, std::uint64_t size) :
            sc_module(name), socket("socket"), LATENCY(sc_core::SC_ZERO_TIME),
            mem(size, 0), base(base_address) {
        // Register callbacks for incoming interface method calls
        socket.register_b_transport(this, &Memory::b_transport);
        socket.register_get_direct_mem_ptr(this, &Memory::get_direct_mem_ptr);
        socket.register_transport_dbg(this, &Memory::transport_dbg);

        dmi_allowed = true;
        program_counter = 0;
        if (!filename.empty()) {
            loadFile(filename);
        }

        logger = spdlog::get("my_logger");
        logger->debug("Using file {}", filename);
    }

    Memory::Memory(sc_core::sc_module_name const &name, std::uint64_t base_address, std::uint64_t size) :
            sc_module(name), socket("socket"), LATENCY(sc_core::SC_ZERO_TIME),
            mem(size, 0), base(base_address) {
        socket.register_b_transport(this, &Memory::b_transport);
        socket.register_get_direct_mem_ptr(this, &Memory::get_direct_mem_ptr);
        socket.register_transport_dbg(this, &Memory::transport_dbg);

        dmi_allowed = true;
        program_counter = 0;

        logger = spdlog::get("my_logger");
        logger->debug("Memory instantiated wihtout file");
    }

    Memory::~Memory() = default;

    void Memory::loadFile(const std::string &filename) {
        std::ifstream file(filename, std::ios::binary);
        if (!file) {
            SC_REPORT_ERROR("Memory", ("Cannot open " + filename).c_str());
            return;
        }
        std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

        if (data.size() >= 4 && data[0] == 0x7F && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') {
            readElfFile(filename, data);
        } else {
            readHexFile(filename);
        }
    }

    void Memory::loadBinary(const std::string &filename, std::uint64_t address) {
        std::ifstream file(filename, std::ios::binary);
        if (!file) {
            SC_REPORT_ERROR("Memory", ("Cannot open " + filename).c_str());
            return;
        }
        std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        write(address, data.data(), data.size(), filename);
        std::cout << "Loaded " << filename << " (" << data.size() << " bytes) at 0x" << std::hex << address
                  << std::dec << std::endl;
    }

    void Memory::write(std::uint64_t address, const std::uint8_t *data, std::uint64_t length,
                       const std::string &what) {
        if (!contains(address, length)) {
            std::cerr << what << ": 0x" << std::hex << address << " to 0x" << address + length
                      << " is outside memory (0x" << base << " to 0x" << base + mem.size() << ")"
                      << std::dec << std::endl;
            SC_REPORT_ERROR("Memory", "Load outside memory");
            return;
        }
        std::copy_n(data, length, mem.begin() + static_cast<std::ptrdiff_t>(address - base));
    }

    void Memory::readElfFile(const std::string &filename, const std::vector<std::uint8_t> &data) {
        /* Little-endian field of 'size' bytes at 'offset', checked against the file size */
        auto field = [&data, &filename](std::uint64_t offset, unsigned size) -> std::uint64_t {
            if (offset + size > data.size()) {
                SC_REPORT_ERROR("Memory", ("Truncated ELF file " + filename).c_str());
                return 0;
            }
            std::uint64_t value = 0;
            for (unsigned i = 0; i < size; i++) {
                value |= static_cast<std::uint64_t>(data[offset + i]) << (8 * i);
            }
            return value;
        };

        if (data.size() < 52 || (data[4] != 1 && data[4] != 2) || data[5] != 1) {
            SC_REPORT_ERROR("Memory", ("Not a little-endian ELF32/ELF64 file: " + filename).c_str());
            return;
        }
        const bool elf64 = data[4] == 2;
        const unsigned word = elf64 ? 8 : 4;
        constexpr std::uint64_t EM_RISCV = 243;
        if (field(18, 2) != EM_RISCV) {
            std::cerr << "Warning: " << filename << " is not a RISC-V ELF file" << std::endl;
        }

        program_counter = field(24, word);
        std::uint64_t phoff = field(elf64 ? 32 : 28, word);
        std::uint64_t shoff = field(elf64 ? 40 : 32, word);
        std::uint64_t phentsize = field(elf64 ? 54 : 42, 2);
        std::uint64_t phnum = field(elf64 ? 56 : 44, 2);
        std::uint64_t shentsize = field(elf64 ? 58 : 46, 2);
        std::uint64_t shnum = field(elf64 ? 60 : 48, 2);

        /* Program headers: copy PT_LOAD segments to their physical address, zero the rest (.bss) */
        constexpr std::uint64_t PT_LOAD = 1;
        for (std::uint64_t i = 0; i < phnum; i++) {
            std::uint64_t ph = phoff + i * phentsize;
            if (field(ph, 4) != PT_LOAD) {
                continue;
            }
            std::uint64_t offset = field(ph + (elf64 ? 8 : 4), word);
            std::uint64_t paddr = field(ph + (elf64 ? 24 : 12), word);
            std::uint64_t filesz = field(ph + (elf64 ? 32 : 16), word);
            std::uint64_t memsz = field(ph + (elf64 ? 40 : 20), word);
            if (memsz == 0) {
                continue;
            }
            if (filesz > memsz || offset + filesz > data.size()) {
                SC_REPORT_ERROR("Memory", ("Bad ELF segment in " + filename).c_str());
                return;
            }
            if (!contains(paddr, memsz)) {
                write(paddr, data.data() + offset, memsz, filename);   /* reports the error */
                return;
            }
            std::copy_n(data.data() + offset, filesz, mem.begin() + static_cast<std::ptrdiff_t>(paddr - base));
            std::fill_n(mem.begin() + static_cast<std::ptrdiff_t>(paddr - base + filesz), memsz - filesz, 0);
        }

        /* Symbol table: look for "tohost" (riscv-tests end-of-test address) */
        constexpr std::uint64_t SHT_SYMTAB = 2;
        for (std::uint64_t i = 0; i < shnum; i++) {
            std::uint64_t sh = shoff + i * shentsize;
            if (field(sh + 4, 4) != SHT_SYMTAB) {
                continue;
            }
            std::uint64_t sym_offset = field(sh + (elf64 ? 24 : 16), word);
            std::uint64_t sym_size = field(sh + (elf64 ? 32 : 20), word);
            std::uint64_t str_index = field(sh + (elf64 ? 40 : 24), 4);
            std::uint64_t str_header = shoff + str_index * shentsize;
            std::uint64_t str_offset = field(str_header + (elf64 ? 24 : 16), word);
            std::uint64_t str_size = field(str_header + (elf64 ? 32 : 20), word);
            const unsigned sym_entry = elf64 ? 24 : 16;

            for (std::uint64_t sym = sym_offset; sym + sym_entry <= sym_offset + sym_size; sym += sym_entry) {
                std::uint64_t name = field(sym, 4);
                if (name >= str_size || str_offset + name >= data.size()) {
                    continue;
                }
                const char *sym_name = reinterpret_cast<const char *>(data.data() + str_offset + name);
                std::size_t max_len = data.size() - (str_offset + name);
                if (strnlen(sym_name, max_len) == 6 && std::strncmp(sym_name, "tohost", 6) == 0) {
                    has_tohost_symbol = true;
                    tohost_symbol = field(sym + (elf64 ? 8 : 4), word);
                }
            }
        }

        std::cout << "Loaded ELF file " << filename << ", entry point 0x" << std::hex << program_counter
                  << std::dec << std::endl;
    }

    void Memory::b_transport(tlm::tlm_generic_payload &trans,
                             sc_core::sc_time &delay) {
        tlm::tlm_command cmd = trans.get_command();
        sc_dt::uint64 adr = trans.get_address();
        unsigned char *ptr = trans.get_data_ptr();
        unsigned int len = trans.get_data_length();
        unsigned char *byt = trans.get_byte_enable_ptr();
        unsigned int wid = trans.get_streaming_width();

        // *********************************************
        // Generate the appropriate error response
        // *********************************************
        if (!contains(adr, len)) {
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }
        adr -= base;
        if (byt != nullptr) {
            trans.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
            return;
        }
        if (len > 4 || wid < len) {
            trans.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
            return;
        }

        // Obliged to implement read and write commands
        if (cmd == tlm::TLM_READ_COMMAND) {
            std::copy_n(mem.cbegin() + static_cast<std::ptrdiff_t>(adr), len, ptr);
        } else if (cmd == tlm::TLM_WRITE_COMMAND) {
            std::copy_n(ptr, len, mem.begin() + static_cast<std::ptrdiff_t>(adr));
        }

        // Illustrates that b_transport may block
        //sc_core::wait(delay);

        // Reset timing annotation after waiting
        delay = sc_core::SC_ZERO_TIME;

        // *********************************************
        // Set DMI hint to indicated that DMI is supported
        // *********************************************
        trans.set_dmi_allowed(dmi_allowed);

        // Obliged to set response status to indicate successful completion
        trans.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    bool Memory::get_direct_mem_ptr(tlm::tlm_generic_payload &trans,
                                    tlm::tlm_dmi &dmi_data) {

        (void) trans;

        if (!dmi_allowed) {
            return false;
        }

        // Permit read and write access
        dmi_data.allow_read_write();

        // Set other details of DMI region
        dmi_data.set_dmi_ptr(mem.data());
        dmi_data.set_start_address(base);
        dmi_data.set_end_address(base + mem.size() - 1);
        dmi_data.set_read_latency(LATENCY);
        dmi_data.set_write_latency(LATENCY);

        return true;
    }

    unsigned int Memory::transport_dbg(tlm::tlm_generic_payload &trans) {
        tlm::tlm_command cmd = trans.get_command();
        sc_dt::uint64 adr = trans.get_address();
        unsigned char *ptr = trans.get_data_ptr();
        unsigned int len = trans.get_data_length();

        if (!contains(adr)) {
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return 0;
        }
        adr -= base;

        // Calculate the number of bytes to be actually copied
        auto num_bytes = static_cast<unsigned int>(std::min<std::uint64_t>(len, mem.size() - adr));

        if (cmd == tlm::TLM_READ_COMMAND) {
            std::copy_n(mem.cbegin() + static_cast<std::ptrdiff_t>(adr), num_bytes, ptr);
        } else if (cmd == tlm::TLM_WRITE_COMMAND) {
            std::copy_n(ptr, num_bytes, mem.begin() + static_cast<std::ptrdiff_t>(adr));
        }
        trans.set_response_status(tlm::TLM_OK_RESPONSE);

        return num_bytes;
    }

    void Memory::readHexFile(std::string const &filename) {
        std::ifstream hexfile;
        std::uint64_t memory_offset = 0;

        hexfile.open(filename);

        if (hexfile.is_open()) {
            std::uint64_t extended_address = 0;
            std::string line;

            while (getline(hexfile, line)) {
                if (line[0] == ':') {
                    if (line.substr(7, 2) == "00") {
                        /* Data */
                        int byte_count;
                        std::uint64_t address;
                        byte_count = std::stoi(line.substr(1, 2), nullptr, 16);
                        address = std::stoul(line.substr(3, 4), nullptr, 16);
                        address = address + extended_address + memory_offset;

                        if (!contains(address, byte_count)) {
                            std::cerr << "HEX record at 0x" << std::hex << address
                                      << " is outside memory (0x" << base << " to 0x"
                                      << base + mem.size() - 1 << ")" << std::dec << std::endl;
                            SC_REPORT_ERROR("Memory", "HEX record outside memory");
                            continue;
                        }
                        for (int i = 0; i < byte_count; i++) {
                            mem[address - base + i] = stol(line.substr(9 + (i * 2), 2),
                                                           nullptr, 16);
                        }
                    } else if (line.substr(7, 2) == "02") {
                        /* Extended segment address */
                        extended_address = stol(line.substr(9, 4), nullptr, 16)
                                           * 16;
                        std::cout << "02 extended address 0x" << std::hex
                                  << extended_address << std::dec << std::endl;
                    } else if (line.substr(7, 2) == "03") {
                        /* Start segment address */
                        std::uint32_t code_segment;
                        code_segment = stol(line.substr(9, 4), nullptr, 16) * 16; /* ? */
                        program_counter = stol(line.substr(13, 4), nullptr, 16);
                        program_counter = program_counter + code_segment;
                        std::cout << "03 PC set to 0x" << std::hex
                                  << program_counter << std::dec << std::endl;
                    } else if (line.substr(7, 2) == "04") {
                        /* Start segment address */
                        memory_offset = static_cast<std::uint64_t>(std::stoul(line.substr(9, 4), nullptr, 16)) << 16;
                        extended_address = 0;
                        std::cout << "04 address set to 0x" << std::hex
                                  << extended_address << std::dec << std::endl;
                        std::cout << "04 offset set to 0x" << std::hex
                                  << memory_offset << std::dec << std::endl;
                    } else if (line.substr(7, 2) == "05") {
                        program_counter = std::stoul(line.substr(9, 8), nullptr, 16);
                        std::cout << "05 PC set to 0x" << std::hex
                                  << program_counter << std::dec << std::endl;
                    }
                }
            }
            hexfile.close();
            dmi_allowed = true;

        } else {
            SC_REPORT_ERROR("Memory", "Open file error");
        }
    }
}
