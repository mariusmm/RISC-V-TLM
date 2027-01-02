/*!
 \file MemoryInterface.h
 \brief CPU to Memory Interface class
 \author Màrius Montón
 \date May 2020
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_MEMORYINTERFACE_H_
#define INC_MEMORYINTERFACE_H_

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>
#include <vector>
#include "systemc"

#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/tlm_quantumkeeper.h"

#include "memory.h"

namespace riscv_tlm {

/**
 * @brief Memory Interface
 */
    /**
     * @brief Kind of memory access, for address translation and permission checks
     */
    enum class AccessType {
        Fetch,
        Load,
        Store      /* stores and AMOs (AMOs need write permission also for their read) */
    };

    /**
     * @brief Synchronous exception raised by a memory access (page fault, access fault)
     *
     * Thrown by the memory path and caught by the CPU, which takes the trap. The
     * instruction that made the access has no further effect.
     */
    struct MemoryTrap {
        std::uint64_t cause;
        std::uint64_t tval;
    };

    /**
     * @brief A data access hit a debugger watchpoint
     *
     * Thrown by the memory path before the access is made, and caught by the CPU: the
     * instruction has no effect and the PC does not move, as GDB expects on RISC-V
     * (the watchpoint triggers before the instruction executes).
     */
    struct WatchpointHit {
    };

    /**
     * @brief Debugger watchpoints on data accesses (virtual addresses)
     */
    class Watchpoints {
    public:
        enum class Kind {
            Write,
            Read,
            Access
        };

        void insert(std::uint64_t addr, std::uint64_t len, Kind kind) {
            list.push_back({addr, len, kind});
        }

        void remove(std::uint64_t addr, std::uint64_t len, Kind kind) {
            list.erase(std::remove_if(list.begin(), list.end(), [&](const Watch &w) {
                return w.addr == addr && w.len == len && w.kind == kind;
            }), list.end());
        }

        [[nodiscard]] bool empty() const { return list.empty(); }

        /**
         * @brief Check one access; on a hit, record it and throw WatchpointHit
         */
        void check(std::uint64_t addr, int size, bool read, bool write) {
            for (const auto &w : list) {
                bool overlap = addr < w.addr + w.len && w.addr < addr + static_cast<std::uint64_t>(size);
                bool kind = w.kind == Kind::Access || (w.kind == Kind::Read && read)
                            || (w.kind == Kind::Write && write);
                if (overlap && kind) {
                    hit = true;
                    hit_addr = std::max(addr, w.addr);
                    hit_kind = w.kind;
                    throw WatchpointHit{};
                }
            }
        }

        bool hit = false;
        std::uint64_t hit_addr = 0;
        Kind hit_kind = Kind::Write;

    private:
        struct Watch {
            std::uint64_t addr;
            std::uint64_t len;
            Kind kind;
        };
        std::vector<Watch> list;
    };

    /**
     * @brief Virtual-to-physical address translation (the MMU)
     */
    class AddressTranslator {
    public:
        /**
         * @param epoch counter that changes whenever an address could translate differently
         *              (see Registers::translationEpoch)
         */
        explicit AddressTranslator(const std::uint64_t *epoch) : translation_epoch(epoch) {}

        virtual ~AddressTranslator() = default;

        /**
         * @brief Translate a virtual address
         * @return the physical address
         * @throws MemoryTrap on a page fault
         */
        virtual std::uint64_t translate(std::uint64_t vaddr, AccessType type) = 0;

        /**
         * @brief translate() behind a one-page cache per access type
         *
         * Almost every access falls in the page of the previous access of its type (the code
         * page for fetches). The cached page is used while the translation epoch keeps its
         * value: no mode, satp or mstatus change, no trap and no SFENCE.VMA since it was
         * translated, so translate() would give the same result and the same permissions.
         */
        std::uint64_t translateCached(std::uint64_t vaddr, AccessType type) {
            RecentPage &recent = recent_pages[static_cast<std::size_t>(type)];
            std::uint64_t page = vaddr >> PAGE_BITS;
            if (recent.page == page && recent.epoch == *translation_epoch) [[likely]] {
                return recent.frame | (vaddr & PAGE_OFFSET);
            }
            std::uint64_t physical = translate(vaddr, type);
            recent = {page, physical & ~PAGE_OFFSET, *translation_epoch};
            return physical;
        }

        /**
         * @brief Forget cached translations (SFENCE.VMA)
         */
        virtual void flush() = 0;

        /**
         * @brief Translation for the debugger: a data access in the current mode, without
         *        permission checks, page faults, TLB fill or A/D updates
         * @return false if the address is not mapped
         */
        virtual bool debugTranslate(std::uint64_t vaddr, std::uint64_t &paddr) {
            paddr = vaddr;
            return true;
        }

    private:
        static constexpr unsigned PAGE_BITS = 12;
        static constexpr std::uint64_t PAGE_OFFSET = (1ULL << PAGE_BITS) - 1;

        struct RecentPage {
            std::uint64_t page = ~0ULL;   /* virtual page number; ~0 is no page */
            std::uint64_t frame = 0;      /* physical address of the page */
            std::uint64_t epoch = 0;
        };

        const std::uint64_t *translation_epoch;
        std::array<RecentPage, 3> recent_pages{};   /* indexed by AccessType */
    };

    class MemoryInterface {
    public:

        tlm_utils::simple_initiator_socket<MemoryInterface> data_bus;

        MemoryInterface();

        /**
         * @brief Data read at a virtual address (translated when an MMU is set)
         * @param addr virtual address
         * @param size size of the data to read in bytes
         * @param type Load, or Store for the read of an AMO
         */
        std::uint32_t readDataMem(std::uint64_t addr, int size, AccessType type = AccessType::Load) {
            if ((addr & static_cast<std::uint64_t>(size - 1)) != 0) [[unlikely]] {
                std::uint32_t value = 0;
                accessMisaligned(addr, reinterpret_cast<unsigned char *>(&value), size, type);
                return value;
            }
            std::uint64_t physical = addr;
            if (translator != nullptr) {
                physical = translator->translateCached(addr, type);
            }
            if (watchpoints != nullptr) [[unlikely]] {
                watchpoints->check(addr, size, true, type == AccessType::Store);
            }
            return readBus(physical, size, addr, type == AccessType::Store ? STORE_ACCESS_FAULT : LOAD_ACCESS_FAULT);
        }

        /**
         * @brief Data write at a virtual address (translated when an MMU is set)
         */
        void writeDataMem(std::uint64_t addr, std::uint32_t data, int size) {
            if ((addr & static_cast<std::uint64_t>(size - 1)) != 0) [[unlikely]] {
                accessMisaligned(addr, reinterpret_cast<unsigned char *>(&data), size, AccessType::Store, true);
                return;
            }
            std::uint64_t physical = addr;
            if (translator != nullptr) {
                physical = translator->translateCached(addr, AccessType::Store);
            }
            if (watchpoints != nullptr) [[unlikely]] {
                watchpoints->check(addr, size, false, true);
            }
            writeBus(physical, data, size, addr);
        }

        /**
         * @brief 64-bit data read (LD, FLD and their compressed forms)
         *
         * Aligned: two 32-bit accesses, as the bus and the devices expect. Misaligned: one
         * access, so that a page fault on either part leaves no effect.
         */
        std::uint64_t readDataMem64(std::uint64_t addr, AccessType type = AccessType::Load) {
            if ((addr & 7) != 0) [[unlikely]] {
                std::uint64_t value = 0;
                accessMisaligned(addr, reinterpret_cast<unsigned char *>(&value), 8, type);
                return value;
            }
            std::uint64_t low = readDataMem(addr, 4, type);
            std::uint64_t high = readDataMem(addr + 4, 4, type);
            return low | (high << 32);
        }

        /**
         * @brief 64-bit data write (SD, FSD and their compressed forms)
         */
        void writeDataMem64(std::uint64_t addr, std::uint64_t data) {
            if ((addr & 7) != 0) [[unlikely]] {
                accessMisaligned(addr, reinterpret_cast<unsigned char *>(&data), 8, AccessType::Store, true);
                return;
            }
            writeDataMem(addr, static_cast<std::uint32_t>(data), 4);
            writeDataMem(addr + 4, static_cast<std::uint32_t>(data >> 32), 4);
        }

        /**
         * @brief Bus access at a physical address (no translation)
         * @throws MemoryTrap access fault (tval = the address) if nothing answers at the address
         */
        std::uint32_t readPhysical(std::uint64_t addr, int size) {
            return readBus(addr, size, addr, LOAD_ACCESS_FAULT);
        }

        void writePhysical(std::uint64_t addr, std::uint32_t data, int size) {
            writeBus(addr, data, size, addr);
        }

        static constexpr std::uint64_t INSTRUCTION_ACCESS_FAULT = 1;
        static constexpr std::uint64_t LOAD_ACCESS_FAULT = 5;
        static constexpr std::uint64_t STORE_ACCESS_FAULT = 7;
        static constexpr std::uint64_t LOAD_ADDRESS_MISALIGNED = 4;
        static constexpr std::uint64_t STORE_ADDRESS_MISALIGNED = 6;

        /**
         * @brief Set the MMU (nullptr: no translation, as in the embedded profile)
         */
        void setTranslator(AddressTranslator *mmu) { translator = mmu; }

        /**
         * @brief The MMU, or nullptr without one
         */
        [[nodiscard]] AddressTranslator *getTranslator() const { return translator; }

        /**
         * @brief Debugger watchpoints (nullptr: none, the default)
         */
        void setWatchpoints(Watchpoints *watch) { watchpoints = watch; }

        /**
         * @brief Temporal decoupling: the CPU's quantum keeper, synchronised before every
         * access that is not to RAM, so that a device sees the access at the CPU's local time
         * (nullptr: no decoupling)
         */
        void setQuantumKeeper(tlm_utils::tlm_quantumkeeper *keeper) { quantum_keeper = keeper; }

        /**
         * @brief Main memory (RAM) range: misaligned accesses are supported there only
         */
        void setMainMemory(std::uint64_t start, std::uint64_t length) {
            ram_start = start;
            ram_length = length;
        }

        /**
         * @brief SFENCE.VMA: forget cached translations
         */
        void flushTranslations() {
            if (translator != nullptr) {
                translator->flush();
            }
        }

    private:
        AddressTranslator *translator = nullptr;
        Watchpoints *watchpoints = nullptr;
        tlm_utils::tlm_quantumkeeper *quantum_keeper = nullptr;
        std::uint64_t ram_start = 0;
        std::uint64_t ram_length = 0;

        /* One payload for every bus access: building one per access costs more than the access */
        tlm::tlm_generic_payload trans;

        /* Direct memory interface to the RAM (from the bus), for loads and stores */
        bool dmi_valid = false;
        unsigned char *dmi_ptr = nullptr;
        std::uint64_t dmi_start = 0;
        std::uint64_t dmi_end = 0;

        [[nodiscard]] bool inDmi(std::uint64_t addr, int size) const {
            return dmi_valid && addr >= dmi_start && addr + static_cast<std::uint64_t>(size) - 1 <= dmi_end;
        }
        void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end);
        void transport(tlm::tlm_command command, std::uint64_t addr, unsigned char *data, int size);

        /* RAM through the DMI pointer here, inline; anything else through the bus */
        std::uint32_t readBus(std::uint64_t addr, int size, std::uint64_t tval, std::uint64_t fault) {
            if (inDmi(addr, size)) [[likely]] {
                return loadHost(dmi_ptr + (addr - dmi_start), size);
            }
            return readBusSlow(addr, size, tval, fault);
        }

        void writeBus(std::uint64_t addr, std::uint32_t data, int size, std::uint64_t tval) {
            if (inDmi(addr, size)) [[likely]] {
                storeHost(dmi_ptr + (addr - dmi_start), data, size);
                return;
            }
            writeBusSlow(addr, data, size, tval);
        }

        /* A memcpy of constant size compiles to one load or store; of variable size, to a call */
        static std::uint32_t loadHost(const unsigned char *host, int size) {
            switch (size) {
                case 1:
                    return *host;
                case 2: {
                    std::uint16_t value;
                    std::memcpy(&value, host, 2);
                    return value;
                }
                case 4: {
                    std::uint32_t value;
                    std::memcpy(&value, host, 4);
                    return value;
                }
                default: {
                    std::uint32_t value = 0;
                    std::memcpy(&value, host, static_cast<std::size_t>(size));
                    return value;
                }
            }
        }

        static void storeHost(unsigned char *host, std::uint32_t data, int size) {
            switch (size) {
                case 1:
                    *host = static_cast<unsigned char>(data);
                    break;
                case 2: {
                    auto value = static_cast<std::uint16_t>(data);
                    std::memcpy(host, &value, 2);
                    break;
                }
                case 4:
                    std::memcpy(host, &data, 4);
                    break;
                default:
                    std::memcpy(host, &data, static_cast<std::size_t>(size));
                    break;
            }
        }

        std::uint32_t readBusSlow(std::uint64_t addr, int size, std::uint64_t tval, std::uint64_t fault);

        /**
         * @brief Misaligned load or store (Zicclsm), to main memory only
         *
         * Both pages are translated before any byte is accessed, so a page fault on either
         * one (tval = addr) leaves no effect. An access that is not entirely in RAM (see
         * setMainMemory; a device) raises the address-misaligned exception, as before.
         * @param bytes the data, little-endian, read into or written from
         */
        void accessMisaligned(std::uint64_t addr, unsigned char *bytes, int size, AccessType type,
                              bool write = false);
        void writeBusSlow(std::uint64_t addr, std::uint32_t data, int size, std::uint64_t tval);
    };
}
#endif /* INC_MEMORYINTERFACE_H_ */
