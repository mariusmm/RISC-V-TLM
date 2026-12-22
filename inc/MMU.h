/*!
 \file MMU.h
 \brief Memory management unit: Sv32 (RV32) and Sv39 (RV64) address translation
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_MMU_H_
#define INC_MMU_H_

#include <array>
#include <cstdint>

#include "MemoryInterface.h"
#include "Registers.h"

namespace riscv_tlm {

    /**
     * @brief Page-based virtual memory, as in the RISC-V privileged spec
     *
     * - Sv32 on RV32 and Sv39 on RV64, with megapages and gigapages.
     * - Permission checks: R/W/X, U, mstatus.SUM and mstatus.MXR. M-mode loads and
     *   stores use the MPP mode when mstatus.MPRV = 1.
     * - The A and D bits are set by hardware when a page is accessed (or written).
     * - Page faults (12 fetch, 13 load, 15 store/AMO) with tval = the virtual address.
     * - A direct-mapped TLB of 4 KiB entries, tagged with satp, flushed by SFENCE.VMA.
     */
    template<typename T>
    class MMU : public AddressTranslator {
    public:
        MMU(Registers<T> *registers, MemoryInterface *memory) :
                AddressTranslator(registers->translationEpoch()), regs(registers), mem(memory) {
            satp = regs->csrPointer(CSR_SATP);
            mstatus = regs->csrPointer(CSR_MSTATUS);
            flush();
        }

        std::uint64_t translate(std::uint64_t vaddr, AccessType type) override {
            PrivilegeMode priv = regs->getMode();
            T status = *mstatus;
            if (type != AccessType::Fetch && priv == PrivilegeMode::Machine && (status & MSTATUS_MPRV)) {
                priv = static_cast<PrivilegeMode>((status >> MSTATUS_MPP_SHIFT) & 0x3);
            }
            T satp_value = *satp;
            if (priv == PrivilegeMode::Machine || !pagingEnabled(satp_value)) [[likely]] {
                return vaddr;
            }

            if constexpr (sizeof(T) == 4) {
                vaddr &= 0xFFFFFFFFULL;
            }

            /* TLB hit: check the permissions with the current mode and mstatus */
            std::uint64_t vpn = vaddr >> PAGE_SHIFT;
            TlbEntry &entry = tlb[vpn % TLB_SIZE];
            if (entry.valid && entry.vpn == vpn && entry.satp == satp_value
                && (type != AccessType::Store || (entry.flags & PTE_D))) {
                if (!allowed(entry.flags, type, priv, status)) {
                    throw MemoryTrap{pageFault(type), vaddr};
                }
                return (entry.ppn << PAGE_SHIFT) | (vaddr & PAGE_MASK);
            }

            try {
                return walk(vaddr, type, priv, status, satp_value);
            } catch (const MemoryTrap &trap) {
                if (trap.cause == pageFault(type)) {
                    throw;
                }
                /* A page-table access hit nothing on the bus: access fault for this access */
                throw MemoryTrap{accessFault(type), vaddr};
            }
        }

        bool debugTranslate(std::uint64_t vaddr, std::uint64_t &paddr) override {
            PrivilegeMode priv = regs->getMode();
            T status = *mstatus;
            if (priv == PrivilegeMode::Machine && (status & MSTATUS_MPRV)) {
                priv = static_cast<PrivilegeMode>((status >> MSTATUS_MPP_SHIFT) & 0x3);
            }
            T satp_value = *satp;
            if (priv == PrivilegeMode::Machine || !pagingEnabled(satp_value)) {
                paddr = vaddr;
                return true;
            }
            if constexpr (sizeof(T) == 4) {
                vaddr &= 0xFFFFFFFFULL;
            } else {
                auto high = static_cast<std::int64_t>(vaddr) >> 38;
                if (high != 0 && high != -1) {
                    return false;
                }
            }

            std::uint64_t table = (static_cast<std::uint64_t>(satp_value) & ((1ULL << PPN_BITS) - 1)) << PAGE_SHIFT;
            try {
                for (int level = LEVELS - 1; level >= 0; --level) {
                    std::uint64_t vpn_i = (vaddr >> (PAGE_SHIFT + level * VPN_BITS)) & ((1ULL << VPN_BITS) - 1);
                    std::uint64_t pte = readPte(table + vpn_i * PTE_SIZE);
                    if (!(pte & PTE_V) || (!(pte & PTE_R) && (pte & PTE_W))) {
                        return false;
                    }
                    std::uint64_t ppn = (pte >> 10) & ((1ULL << PPN_BITS) - 1);
                    if (pte & (PTE_R | PTE_X)) {
                        std::uint64_t offset_mask = (1ULL << (PAGE_SHIFT + level * VPN_BITS)) - 1;
                        paddr = ((ppn << PAGE_SHIFT) & ~offset_mask) | (vaddr & offset_mask);
                        return true;
                    }
                    table = ppn << PAGE_SHIFT;
                }
            } catch (const MemoryTrap &) {
                /* A page-table access hit nothing on the bus */
            }
            return false;
        }

        void flush() override {
            for (auto &entry : tlb) {
                entry.valid = false;
            }
            /* And the pages cached in translateCached() */
            regs->bumpTranslationEpoch();
        }

    private:
        static constexpr unsigned PAGE_SHIFT = 12;
        static constexpr std::uint64_t PAGE_MASK = (1ULL << PAGE_SHIFT) - 1;
        static constexpr std::size_t TLB_SIZE = 256;

        static constexpr std::uint64_t PTE_V = 1 << 0;
        static constexpr std::uint64_t PTE_R = 1 << 1;
        static constexpr std::uint64_t PTE_W = 1 << 2;
        static constexpr std::uint64_t PTE_X = 1 << 3;
        static constexpr std::uint64_t PTE_U = 1 << 4;
        static constexpr std::uint64_t PTE_A = 1 << 6;
        static constexpr std::uint64_t PTE_D = 1 << 7;

        /* Sv32: 2 levels of 10-bit VPNs, 4-byte PTEs. Sv39: 3 levels of 9-bit VPNs, 8-byte PTEs */
        static constexpr bool rv64 = sizeof(T) == 8;
        static constexpr int LEVELS = rv64 ? 3 : 2;
        static constexpr unsigned VPN_BITS = rv64 ? 9 : 10;
        static constexpr unsigned PTE_SIZE = rv64 ? 8 : 4;
        static constexpr unsigned PPN_BITS = rv64 ? 44 : 22;

        struct TlbEntry {
            bool valid;
            std::uint64_t vpn;    /* virtual page number (4 KiB) */
            std::uint64_t ppn;    /* physical page number (4 KiB) */
            T satp;               /* translation context (mode, ASID, root) */
            std::uint64_t flags;  /* PTE flags */
        };

        Registers<T> *regs;
        MemoryInterface *mem;
        const T *satp;
        const T *mstatus;
        std::array<TlbEntry, TLB_SIZE> tlb{};

        static bool pagingEnabled(T satp_value) {
            if constexpr (rv64) {
                return (satp_value >> 60) == SATP_MODE_SV39;
            } else {
                return (satp_value >> 31) != 0;
            }
        }

        static std::uint64_t accessFault(AccessType type) {
            switch (type) {
                case AccessType::Fetch:
                    return MemoryInterface::INSTRUCTION_ACCESS_FAULT;
                case AccessType::Load:
                    return MemoryInterface::LOAD_ACCESS_FAULT;
                default:
                    return MemoryInterface::STORE_ACCESS_FAULT;
            }
        }

        static std::uint64_t pageFault(AccessType type) {
            switch (type) {
                case AccessType::Fetch:
                    return 12;
                case AccessType::Load:
                    return 13;
                default:
                    return 15;
            }
        }

        /**
         * @brief Leaf PTE permissions for one access
         */
        static bool allowed(std::uint64_t flags, AccessType type, PrivilegeMode priv, T status) {
            if (flags & PTE_U) {
                /* S-mode may load/store user pages only with SUM, and never execute them */
                if (priv == PrivilegeMode::Supervisor
                    && (type == AccessType::Fetch || !(status & MSTATUS_SUM))) {
                    return false;
                }
            } else if (priv == PrivilegeMode::User) {
                return false;
            }
            switch (type) {
                case AccessType::Fetch:
                    return flags & PTE_X;
                case AccessType::Load:
                    return (flags & PTE_R) || ((status & MSTATUS_MXR) && (flags & PTE_X));
                default:
                    return flags & PTE_W;
            }
        }

        std::uint64_t readPte(std::uint64_t address) {
            std::uint64_t pte = mem->readPhysical(address, 4);
            if constexpr (rv64) {
                pte |= static_cast<std::uint64_t>(mem->readPhysical(address + 4, 4)) << 32;
            }
            return pte;
        }

        void writePte(std::uint64_t address, std::uint64_t pte) {
            mem->writePhysical(address, static_cast<std::uint32_t>(pte), 4);
            if constexpr (rv64) {
                mem->writePhysical(address + 4, static_cast<std::uint32_t>(pte >> 32), 4);
            }
        }

        /**
         * @brief Page-table walk; fills the TLB
         */
        std::uint64_t walk(std::uint64_t vaddr, AccessType type, PrivilegeMode priv, T status, T satp_value) {
            const std::uint64_t fault = pageFault(type);

            if constexpr (rv64) {
                /* Bits 63:39 must all equal bit 38 */
                auto high = static_cast<std::int64_t>(vaddr) >> 38;
                if (high != 0 && high != -1) {
                    throw MemoryTrap{fault, vaddr};
                }
            }

            std::uint64_t table = (static_cast<std::uint64_t>(satp_value) & ((1ULL << PPN_BITS) - 1)) << PAGE_SHIFT;
            std::uint64_t pte = 0;
            std::uint64_t pte_address = 0;
            int level = LEVELS - 1;

            for (;; --level) {
                std::uint64_t vpn_i = (vaddr >> (PAGE_SHIFT + level * VPN_BITS)) & ((1ULL << VPN_BITS) - 1);
                pte_address = table + vpn_i * PTE_SIZE;
                pte = readPte(pte_address);

                if (!(pte & PTE_V) || (!(pte & PTE_R) && (pte & PTE_W))) {
                    throw MemoryTrap{fault, vaddr};
                }
                if constexpr (rv64) {
                    /* Bits 63:54 are reserved, PBMT and NAPOT (Svpbmt, Svnapot) are not implemented */
                    if ((pte >> 54) != 0) {
                        throw MemoryTrap{fault, vaddr};
                    }
                }
                if (pte & (PTE_R | PTE_X)) {
                    break;   /* leaf */
                }
                /* Non-leaf: A, D and U are reserved */
                if (level == 0 || (pte & (PTE_A | PTE_D | PTE_U))) {
                    throw MemoryTrap{fault, vaddr};
                }
                table = ((pte >> 10) & ((1ULL << PPN_BITS) - 1)) << PAGE_SHIFT;
            }

            std::uint64_t ppn = (pte >> 10) & ((1ULL << PPN_BITS) - 1);
            /* Superpage: the low PPN bits must be zero */
            std::uint64_t superpage_mask = (1ULL << (level * VPN_BITS)) - 1;
            if (ppn & superpage_mask) {
                throw MemoryTrap{fault, vaddr};
            }

            if (!allowed(pte, type, priv, status)) {
                throw MemoryTrap{fault, vaddr};
            }

            /* Hardware A/D update */
            std::uint64_t new_pte = pte | PTE_A | (type == AccessType::Store ? PTE_D : 0);
            if (new_pte != pte) {
                writePte(pte_address, new_pte);
            }

            /* The 4 KiB page inside a superpage takes its low PPN bits from the VPN */
            std::uint64_t vpn = vaddr >> PAGE_SHIFT;
            std::uint64_t page = (ppn & ~superpage_mask) | (vpn & superpage_mask);

            TlbEntry &entry = tlb[vpn % TLB_SIZE];
            entry.valid = true;
            entry.vpn = vpn;
            entry.ppn = page;
            entry.satp = satp_value;
            entry.flags = new_pte & 0xFF;

            return (page << PAGE_SHIFT) | (vaddr & PAGE_MASK);
        }
    };
}

#endif /* INC_MMU_H_ */
