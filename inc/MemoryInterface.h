/*!
 \file MemoryInterface.h
 \brief CPU to Memory Interface class
 \author Màrius Montón
 \date May 2020
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_MEMORYINTERFACE_H_
#define INC_MEMORYINTERFACE_H_

#include <cstdint>
#include "systemc"

#include "tlm.h"
#include "tlm_utils/simple_initiator_socket.h"
#include "tlm_utils/tlm_quantumkeeper.h"

#include "memory.h"
#include <cstdint>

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
     * @brief Virtual-to-physical address translation (the MMU)
     */
    class AddressTranslator {
    public:
        virtual ~AddressTranslator() = default;

        /**
         * @brief Translate a virtual address
         * @return the physical address
         * @throws MemoryTrap on a page fault
         */
        virtual std::uint64_t translate(std::uint64_t vaddr, AccessType type) = 0;

        /**
         * @brief Forget cached translations (SFENCE.VMA)
         */
        virtual void flush() = 0;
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
            std::uint64_t physical = addr;
            if (translator != nullptr) {
                physical = translator->translate(addr, type);
            }
            return readBus(physical, size, addr, type == AccessType::Store ? STORE_ACCESS_FAULT : LOAD_ACCESS_FAULT);
        }

        /**
         * @brief Data write at a virtual address (translated when an MMU is set)
         */
        void writeDataMem(std::uint64_t addr, std::uint32_t data, int size) {
            std::uint64_t physical = addr;
            if (translator != nullptr) {
                physical = translator->translate(addr, AccessType::Store);
            }
            writeBus(physical, data, size, addr);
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

        /**
         * @brief Set the MMU (nullptr: no translation, as in the embedded profile)
         */
        void setTranslator(AddressTranslator *mmu) { translator = mmu; }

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

        std::uint32_t readBus(std::uint64_t addr, int size, std::uint64_t tval, std::uint64_t fault);
        void writeBus(std::uint64_t addr, std::uint32_t data, int size, std::uint64_t tval);
    };
}
#endif /* INC_MEMORYINTERFACE_H_ */
