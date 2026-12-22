/*!
 \file DeviceTree.h
 \brief Flattened device tree (DTB) of the linux platform, built from the configuration
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __DEVICETREE_H__
#define __DEVICETREE_H__

#include <cstdint>
#include <string>
#include <vector>

#include "IsaOptions.h"

namespace riscv_tlm {

    /**
     * @brief What the device tree describes
     */
    struct DeviceTreeConfig {
        unsigned int xlen = 64;
        bool has_f = false;     /* F extension */
        bool has_d = false;     /* D extension */
        IsaOptions isa;         /* Zba, Zbb, Zbs, Zicond (-X) */
        std::uint64_t ram_base = 0x80000000;
        std::uint64_t ram_size = 128ULL << 20;
        std::string bootargs;
        bool has_initrd = false;
        std::uint64_t initrd_start = 0;
        std::uint64_t initrd_end = 0;
    };

    /**
     * @brief Build the DTB (version 17) of the linux platform: one hart (cpu-intc), memory,
     * CLINT, PLIC, UART and /chosen (bootargs, stdout-path, initrd)
     */
    std::vector<std::uint8_t> buildDeviceTree(const DeviceTreeConfig &config);

    /**
     * @brief Minimal flattened device tree writer
     */
    class FdtWriter {
    public:
        void beginNode(const std::string &name);

        void endNode();

        void property(const std::string &name, const std::vector<std::uint8_t> &value);

        void propertyEmpty(const std::string &name) { property(name, {}); }

        void propertyU32(const std::string &name, std::uint32_t value) { propertyCells(name, {value}); }

        void propertyCells(const std::string &name, const std::vector<std::uint32_t> &cells);

        void propertyString(const std::string &name, const std::string &value) {
            propertyStrings(name, {value});
        }

        void propertyStrings(const std::string &name, const std::vector<std::string> &values);

        /* The whole blob: header, memory reservation map (empty), structure, strings */
        std::vector<std::uint8_t> finish();

    private:
        std::vector<std::uint8_t> structure;
        std::vector<std::uint8_t> strings;

        void token(std::uint32_t value);

        void align();

        std::uint32_t stringOffset(const std::string &name);
    };
}

#endif /* __DEVICETREE_H__ */
