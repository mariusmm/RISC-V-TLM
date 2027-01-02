/*!
 \file DeviceTree.cpp
 \brief Flattened device tree (DTB) of the linux platform, built from the configuration
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DeviceTree.h"

#include <cstring>
#include <sstream>

#include "Platform.h"

namespace riscv_tlm {

    namespace {
        constexpr std::uint32_t FDT_MAGIC = 0xD00DFEED;
        constexpr std::uint32_t FDT_BEGIN_NODE = 1;
        constexpr std::uint32_t FDT_END_NODE = 2;
        constexpr std::uint32_t FDT_PROP = 3;
        constexpr std::uint32_t FDT_END = 9;
        constexpr std::uint32_t HEADER_SIZE = 40;
        constexpr std::uint32_t RESERVE_MAP_SIZE = 16;   /* the terminating entry */

        void putBigEndian(std::vector<std::uint8_t> &out, std::uint32_t value) {
            for (int shift = 24; shift >= 0; shift -= 8) {
                out.push_back(static_cast<std::uint8_t>(value >> shift));
            }
        }

        /* Two cells (high, low) of a 64-bit address or size */
        std::vector<std::uint32_t> cells64(std::uint64_t value) {
            return {static_cast<std::uint32_t>(value >> 32), static_cast<std::uint32_t>(value)};
        }

        /* reg = <address size> with two cells each */
        std::vector<std::uint32_t> reg(std::uint64_t address, std::uint64_t size) {
            auto cells = cells64(address);
            auto size_cells = cells64(size);
            cells.insert(cells.end(), size_cells.begin(), size_cells.end());
            return cells;
        }

        std::string hex(std::uint64_t value) {
            std::ostringstream text;
            text << std::hex << value;
            return text.str();
        }

        constexpr std::uint32_t CPU_INTC_PHANDLE = 1;
        constexpr std::uint32_t PLIC_PHANDLE = 2;
        constexpr std::uint32_t TEST_PHANDLE = 3;
    }

    void FdtWriter::token(std::uint32_t value) {
        putBigEndian(structure, value);
    }

    void FdtWriter::align() {
        while (structure.size() % 4 != 0) {
            structure.push_back(0);
        }
    }

    std::uint32_t FdtWriter::stringOffset(const std::string &name) {
        /* Reuse a name already in the strings block */
        for (std::size_t offset = 0; offset < strings.size();) {
            const char *existing = reinterpret_cast<const char *>(strings.data() + offset);
            if (name == existing) {
                return static_cast<std::uint32_t>(offset);
            }
            offset += std::strlen(existing) + 1;
        }
        auto offset = static_cast<std::uint32_t>(strings.size());
        strings.insert(strings.end(), name.begin(), name.end());
        strings.push_back(0);
        return offset;
    }

    void FdtWriter::beginNode(const std::string &name) {
        token(FDT_BEGIN_NODE);
        structure.insert(structure.end(), name.begin(), name.end());
        structure.push_back(0);
        align();
    }

    void FdtWriter::endNode() {
        token(FDT_END_NODE);
    }

    void FdtWriter::property(const std::string &name, const std::vector<std::uint8_t> &value) {
        token(FDT_PROP);
        token(static_cast<std::uint32_t>(value.size()));
        token(stringOffset(name));
        structure.insert(structure.end(), value.begin(), value.end());
        align();
    }

    void FdtWriter::propertyCells(const std::string &name, const std::vector<std::uint32_t> &cells) {
        std::vector<std::uint8_t> value;
        for (auto cell : cells) {
            putBigEndian(value, cell);
        }
        property(name, value);
    }

    void FdtWriter::propertyStrings(const std::string &name, const std::vector<std::string> &values) {
        std::vector<std::uint8_t> value;
        for (const auto &text : values) {
            value.insert(value.end(), text.begin(), text.end());
            value.push_back(0);
        }
        property(name, value);
    }

    std::vector<std::uint8_t> FdtWriter::finish() {
        token(FDT_END);
        std::uint32_t off_reserve = HEADER_SIZE;
        std::uint32_t off_struct = off_reserve + RESERVE_MAP_SIZE;
        auto size_struct = static_cast<std::uint32_t>(structure.size());
        std::uint32_t off_strings = off_struct + size_struct;
        auto size_strings = static_cast<std::uint32_t>(strings.size());
        std::uint32_t total = off_strings + size_strings;

        std::vector<std::uint8_t> blob;
        for (std::uint32_t field : {FDT_MAGIC, total, off_struct, off_strings, off_reserve,
                                    17U /* version */, 16U /* last compatible version */,
                                    0U /* boot CPU */, size_strings, size_struct}) {
            putBigEndian(blob, field);
        }
        blob.resize(blob.size() + RESERVE_MAP_SIZE, 0);
        blob.insert(blob.end(), structure.begin(), structure.end());
        blob.insert(blob.end(), strings.begin(), strings.end());
        return blob;
    }

    std::vector<std::uint8_t> buildDeviceTree(const DeviceTreeConfig &config) {
        using namespace platform;
        const bool rv64 = config.xlen == 64;
        const std::string uart_path = "/soc/serial@" + hex(UART_BASE);
        FdtWriter fdt;

        fdt.beginNode("");
        fdt.propertyU32("#address-cells", 2);
        fdt.propertyU32("#size-cells", 2);
        fdt.propertyString("compatible", "riscv-tlm,linux");
        fdt.propertyString("model", "RISC-V TLM");

        fdt.beginNode("chosen");
        if (!config.bootargs.empty()) {
            fdt.propertyString("bootargs", config.bootargs);
        }
        fdt.propertyString("stdout-path", uart_path);
        if (config.has_initrd) {
            fdt.propertyCells("linux,initrd-start", cells64(config.initrd_start));
            fdt.propertyCells("linux,initrd-end", cells64(config.initrd_end));
        }
        fdt.endNode();

        fdt.beginNode("aliases");
        fdt.propertyString("serial0", uart_path);
        fdt.endNode();

        fdt.beginNode("cpus");
        fdt.propertyU32("#address-cells", 1);
        fdt.propertyU32("#size-cells", 0);
        fdt.propertyU32("timebase-frequency", static_cast<std::uint32_t>(TIMEBASE_HZ));
        fdt.beginNode("cpu@0");
        fdt.propertyString("device_type", "cpu");
        fdt.propertyU32("reg", 0);
        fdt.propertyString("status", "okay");
        fdt.propertyString("compatible", "riscv");
        /* ISA string in canonical order: i m a f d c */
        std::string isa = rv64 ? "rv64ima" : "rv32ima";
        std::vector<std::string> extensions = {"i", "m", "a"};
        if (config.has_f) {
            isa += "f";
            extensions.emplace_back("f");
        }
        if (config.has_d) {
            isa += "d";
            extensions.emplace_back("d");
        }
        isa += "c";
        extensions.emplace_back("c");
        /* Multi-letter extensions, by category (Zi*, Zb*, Zk*, then Sv*), each alphabetical */
        std::vector<std::string> multi = {"zicntr"};
        if (config.isa.zicond) {
            multi.emplace_back("zicond");
        }
        /* Zihintpause: PAUSE is a FENCE hint. Zihpm: hpmcounter3..31, read-only zero */
        multi.insert(multi.end(), {"zicsr", "zifencei", "zihintpause", "zihpm"});
        if (config.isa.zba) {
            multi.emplace_back("zba");
        }
        if (config.isa.zbb) {
            multi.emplace_back("zbb");
        }
        if (config.isa.zbs) {
            multi.emplace_back("zbs");
        }
        /* Zkt: every instruction takes the same time whatever its operands. Svade: page faults
           on clear A/D bits (the MMU does not set them) */
        multi.insert(multi.end(), {"zkt", "svade"});
        for (const auto &ext : multi) {
            isa += "_" + ext;
        }
        extensions.insert(extensions.end(), multi.begin(), multi.end());
        fdt.propertyString("riscv,isa", isa);
        fdt.propertyString("riscv,isa-base", rv64 ? "rv64i" : "rv32i");
        fdt.propertyStrings("riscv,isa-extensions", extensions);
        fdt.propertyString("mmu-type", rv64 ? "riscv,sv39" : "riscv,sv32");
        fdt.beginNode("interrupt-controller");
        fdt.propertyU32("#interrupt-cells", 1);
        fdt.propertyEmpty("interrupt-controller");
        fdt.propertyString("compatible", "riscv,cpu-intc");
        fdt.propertyU32("phandle", CPU_INTC_PHANDLE);
        fdt.endNode();
        fdt.endNode();   /* cpu@0 */
        fdt.endNode();   /* cpus */

        fdt.beginNode("memory@" + hex(config.ram_base));
        fdt.propertyString("device_type", "memory");
        fdt.propertyCells("reg", reg(config.ram_base, config.ram_size));
        fdt.endNode();

        fdt.beginNode("soc");
        fdt.propertyU32("#address-cells", 2);
        fdt.propertyU32("#size-cells", 2);
        fdt.propertyString("compatible", "simple-bus");
        fdt.propertyEmpty("ranges");

        fdt.beginNode("test@" + hex(TEST_BASE));
        fdt.propertyStrings("compatible", {"sifive,test1", "sifive,test0", "syscon"});
        fdt.propertyCells("reg", reg(TEST_BASE, TEST_SIZE));
        fdt.propertyU32("phandle", TEST_PHANDLE);
        fdt.endNode();

        fdt.beginNode("clint@" + hex(CLINT_BASE));
        fdt.propertyStrings("compatible", {"sifive,clint0", "riscv,clint0"});
        fdt.propertyCells("reg", reg(CLINT_BASE, CLINT_SIZE));
        /* machine software (3) and machine timer (7) interrupts of hart 0 */
        fdt.propertyCells("interrupts-extended", {CPU_INTC_PHANDLE, 3, CPU_INTC_PHANDLE, 7});
        fdt.endNode();

        fdt.beginNode("plic@" + hex(PLIC_BASE));
        fdt.propertyStrings("compatible", {"sifive,plic-1.0.0", "riscv,plic0"});
        fdt.propertyCells("reg", reg(PLIC_BASE, PLIC_SIZE));
        fdt.propertyU32("#address-cells", 0);
        fdt.propertyU32("#interrupt-cells", 1);
        fdt.propertyEmpty("interrupt-controller");
        fdt.propertyU32("riscv,ndev", PLIC_SOURCES - 1);
        /* context 0: machine external (11), context 1: supervisor external (9) */
        fdt.propertyCells("interrupts-extended", {CPU_INTC_PHANDLE, 11, CPU_INTC_PHANDLE, 9});
        fdt.propertyU32("phandle", PLIC_PHANDLE);
        fdt.endNode();

        fdt.beginNode("serial@" + hex(UART_BASE));
        fdt.propertyString("compatible", "ns16550a");
        fdt.propertyCells("reg", reg(UART_BASE, UART_SIZE));
        fdt.propertyU32("clock-frequency", 3686400);
        fdt.propertyU32("interrupt-parent", PLIC_PHANDLE);
        fdt.propertyU32("interrupts", UART_IRQ);
        fdt.endNode();

        fdt.endNode();   /* soc */

        /* Power off and reboot through the test device (syscon) */
        fdt.beginNode("poweroff");
        fdt.propertyString("compatible", "syscon-poweroff");
        fdt.propertyU32("regmap", TEST_PHANDLE);
        fdt.propertyU32("offset", 0);
        fdt.propertyU32("value", TEST_PASS);
        fdt.endNode();

        fdt.beginNode("reboot");
        fdt.propertyString("compatible", "syscon-reboot");
        fdt.propertyU32("regmap", TEST_PHANDLE);
        fdt.propertyU32("offset", 0);
        fdt.propertyU32("value", TEST_RESET);
        fdt.endNode();
        fdt.endNode();   /* root */
        return fdt.finish();
    }
}
