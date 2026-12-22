/*!
 \file Registers.h
 \brief Basic register file
 \author Màrius Montón
 \date August 2018
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef REGISTERS_H
#define REGISTERS_H

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include "IsaOptions.h"
#include <iomanip>
#include <unordered_map>

#include "systemc"
#include "Platform.h"
#include "tlm.h"

#include "Performance.h"
#include "Memory.h"

namespace riscv_tlm {

#define MISA_A_EXTENSION (1 << 0)
#define MISA_B_EXTENSION (1 << 1)
#define MISA_C_EXTENSION (1 << 2)
#define MISA_D_EXTENSION (1 << 3)
#define MISA_F_EXTENSION (1 << 5)
#define MISA_I_BASE (1 << 8)
#define MISA_M_EXTENSION (1 << 12)
/* misa.MXL: 1 = 32-bit (bits 31:30), 2 = 64-bit (bits 63:62) */
#define MISA_MXL (1 << 30)
#define MISA_MXL_64 (2ULL << 62)

/* Floating-point CSRs (F extension) */
#define CSR_FFLAGS (0x001)
#define CSR_FRM (0x002)
#define CSR_FCSR (0x003)

#define CSR_MVENDORID (0xF11)
#define CSR_MARCHID (0xF12)
#define CSR_MIMPID (0xF13)
#define CSR_MHARTID (0xF14)

#define CSR_SSTATUS (0x100)
#define CSR_SEDELEG (0x102)

#define CSR_MSTATUS (0x300)
#define CSR_MISA (0x301)
#define CSR_MEDELEG (0x302)
#define CSR_MIDELEG (0x303)
#define CSR_MIE (0x304)
#define CSR_MTVEC (0x305)
#define CSR_MCOUNTEREN (0x306)
#define CSR_MSTATUSH (0x310)

#define CSR_MSCRATCH (0x340)
#define CSR_MEPC (0x341)
#define CSR_MCAUSE (0x342)
#define CSR_MTVAL (0x343)
#define CSR_MIP (0x344)

#define CSR_SSCRATCH (0x140)
#define CSR_SEPC (0x141)
#define CSR_SCAUSE (0x142)
#define CSR_STVAL (0x143)
#define CSR_SIP (0x144)

#define CSR_MCYCLE (0xB00)
#define CSR_MINSTRET (0xB02)
#define CSR_MCYCLEH (0xB80)
#define CSR_MINSTRETH (0xB82)

#define CSR_CYCLE (0xC00)
#define CSR_TIME (0xC01)
#define CSR_INSTRET (0xC02)

#define CSR_CYCLEH (0xC80)
#define CSR_TIMEH (0xC81)
#define CSR_INSTRETH (0xC82)

#define CSR_STVEC (0x105)
#define CSR_SIE (0x104)
#define CSR_SCOUNTEREN (0x106)
#define CSR_SATP (0x180)
#define SATP_MODE_SV39 (8)
#define CSR_PMPCFG0 (0x3A0)
#define CSR_PMPADDR0 (0x3B0)

/* Supervisor interrupt bits, and the bits sstatus shows of mstatus */
#define MIP_S_BITS (MIP_SSIP | MIP_STIP | MIP_SEIP)
#define MIP_M_BITS (MIP_MSIP | MIP_MTIP | MIP_MEIP)
#define SSTATUS_WRITE_MASK (MSTATUS_SIE | MSTATUS_SPIE | MSTATUS_SPP | MSTATUS_SUM | MSTATUS_MXR)
/* Exceptions that medeleg can delegate: all standard causes except ECALL from M-mode */
#define MEDELEG_MASK (0xB3FF & ~(1 << 11))

#define MSTATUS_UIE (1 << 0)
#define MSTATUS_SIE (1 << 1)
#define MSTATUS_MIE (1 << 3)
#define MSTATUS_UPIE (1 << 4)
#define MSTATUS_SPIE (1 << 5)
#define MSTATUS_MPIE (1 << 7)
#define MSTATUS_SPP (1 << 8)
#define MSTATUS_MPP (1 << 11)
/* mstatus.FS (bits 14:13): floating-point state Off (0), Initial (1), Clean (2), Dirty (3) */
#define MSTATUS_FS_SHIFT 13
#define MSTATUS_FS_MASK (0x3 << MSTATUS_FS_SHIFT)
#define MSTATUS_FS_INITIAL (0x1 << MSTATUS_FS_SHIFT)
#define MSTATUS_FS_DIRTY (0x3 << MSTATUS_FS_SHIFT)

#define USTATUS_UIE (1 << 0)
#define USTATUS_UPIE (1 << 4)

#define SSTATUS_SIE (1 << 1)
#define SSTATUS_SPIE (1 << 5)
#define SSTATUS_SPP (1 << 8)
#define MSTATUS_XS_MASK (0x3 << 15)
#define MSTATUS_MPRV (1 << 17)
#define MSTATUS_SUM (1 << 18)
#define MSTATUS_MXR (1 << 19)
#define MSTATUS_TVM (1 << 20)
#define MSTATUS_TW (1 << 21)
#define MSTATUS_TSR (1 << 22)

#define MIP_USIP (1 << 0)
#define MIP_SSIP (1 << 1)
#define MIP_MSIP (1 << 3)
#define MIP_UTIP (1 << 4)
#define MIP_STIP (1 << 5)
#define MIP_MTIP (1 << 7)
#define MIP_UEIP (1 << 8)
#define MIP_SEIP (1 << 9)
#define MIP_MEIP (1 << 11)

#define MIE_USIE (1 << 0)
#define MIE_SSIE (1 << 1)
#define MIE_MSIE (1 << 3)
#define MIE_UTIE (1 << 4)
#define MIE_STIE (1 << 5)
#define MIE_MTIE (1 << 7)
#define MIE_UEIE (1 << 8)
#define MIE_SEIE (1 << 9)
#define MIE_MEIE (1 << 11)

#define MISA_S_EXTENSION (1 << 18)
#define MISA_U_EXTENSION (1 << 20)

/* mstatus.MPP field (bits 12:11) */
#define MSTATUS_MPP_SHIFT 11
#define MSTATUS_MPP_MASK (0x3 << MSTATUS_MPP_SHIFT)

/**
 * @brief Privilege modes
 */
    typedef enum {
        User = 0,
        Supervisor = 1,
        Reserved = 2,
        Machine = 3,
    } PrivilegeMode;

/**
 * @brief Simulated platform profile
 *
 * Embedded: M-mode only, as for bare-metal programs and RTOSes (FreeRTOS).
 * Linux: M, S and U modes, and (in later steps) MMU and Linux platform devices.
 */
    enum class Profile {
        Embedded,
        Linux
    };

/**
 * @brief Floating-point extensions of the simulated hart (optional, -F)
 *
 * None: no FPU (the default). F: single precision, FLEN = 32. D: single and double
 * precision (D needs F), FLEN = 64.
 */
    enum class FpExtension {
        None,
        F,
        D
    };


/* 1 ns tick in CYCLE & TIME counters */
#define TICKS_PER_SECOND (1000000)

/**
 * @brief Register file implementation
 */
    template<typename T>
    class Registers {
    public:

        enum {
            x0 = 0,
            x1 = 1,
            x2,
            x3,
            x4,
            x5,
            x6,
            x7,
            x8,
            x9,
            x10,
            x11,
            x12,
            x13,
            x14,
            x15,
            x16,
            x17,
            x18,
            x19,
            x20,
            x21,
            x22,
            x23,
            x24,
            x25,
            x26,
            x27,
            x28,
            x29,
            x30,
            x31,
            zero = x0,
            ra = x1,
            sp = x2,
            gp = x3,
            tp = x4,
            t0 = x5,
            t1 = x6,
            t2 = x7,
            s0 = x8,
            fp = x8,
            s1 = x9,
            a0 = x10,
            a1 = x11,
            a2 = x12,
            a3 = x13,
            a4 = x14,
            a5 = x15,
            a6 = x16,
            a7 = x17,
            s2 = x18,
            s3 = x19,
            s4 = x20,
            s5 = x21,
            s6 = x22,
            s7 = x23,
            s8 = x24,
            s9 = x25,
            s10 = x26,
            s11 = x27,
            t3 = x28,
            t4 = x29,
            t5 = x30,
            t6 = x31
        };

        /**
         * Default constructor
         */
        /* Not copyable: it keeps pointers into its own CSR map */
        Registers(const Registers &) = delete;
        Registers &operator=(const Registers &) = delete;

        explicit Registers(Profile p = Profile::Embedded, FpExtension fp = FpExtension::None,
                           IsaOptions isa = {})
                : profile(p), fp_ext(fp), isa_opts(isa) {
            perf = Performance::getInstance();

            initCSR();
            if (hasSupervisor()) {
                CSR[CSR_MISA] |= MISA_S_EXTENSION;
            }
            if (hasUser()) {
                CSR[CSR_MISA] |= MISA_U_EXTENSION;
            }
            if (hasF()) {
                CSR[CSR_MISA] |= MISA_F_EXTENSION;
                /* embedded profile: FS starts Initial, so a bare-metal program can use the FPU
                   without enabling it. linux profile: Off, the firmware and the kernel manage it */
                if (!hasSupervisor()) {
                    CSR[CSR_MSTATUS] |= MSTATUS_FS_INITIAL;
                }
            }
            if (hasD()) {
                CSR[CSR_MISA] |= MISA_D_EXTENSION;
            }
            if (isa_opts.b()) {
                CSR[CSR_MISA] |= MISA_B_EXTENSION;
            }
            setCSR(CSR_MSTATUS, CSR[CSR_MSTATUS]);   /* apply the WARL fields */

            /* The interrupt check runs after every instruction: keep direct pointers to its CSRs
             * (unordered_map elements do not move) */
            csr_mstatus = &CSR[CSR_MSTATUS];
            csr_mie = &CSR[CSR_MIE];
            csr_mip = &CSR[CSR_MIP];
            csr_mideleg = &CSR[CSR_MIDELEG];
            register_PC = 0x80000000;       // default _start address
        };

        /**
         * Set value for a register
         * @param reg_num register number
         * @param value   register value
         */
        void setValue(unsigned int reg_num, T value) {
            if ((reg_num != 0) && (reg_num < 32)) {
                register_bank[reg_num] = value;
                perf->registerWrite();
            }
        }

        /**
         * Returns register value
         * @param  reg_num register number
         * @return         register value
         */
        T getValue(unsigned int reg_num) const {
            if (reg_num < 32) {
                perf->registerRead();
                return register_bank[reg_num];
            } else {
                /* Extend sign for any possible T type */
                return static_cast<T>(std::numeric_limits<T>::max());
            }
        }

        /**
         * @brief Register access for the debugger: not counted in the performance statistics
         */
        T peekValue(unsigned int reg_num) const {
            return reg_num < 32 ? register_bank[reg_num] : 0;
        }

        void pokeValue(unsigned int reg_num, T value) {
            if ((reg_num != 0) && (reg_num < 32)) {
                register_bank[reg_num] = value;
            }
        }

        /**
         * Returns PC value
         * @return PC value
         */
        T getPC() const {
            return register_PC;
        }

        /**
         * Sets arbitrary value to PC
         * @param new_pc new address to PC
         */
        void setPC(T new_pc) {
            register_PC = new_pc;
        }

        /**
         * Increments PC counter to next address
         */
        /**
         * @brief Advance the PC past the instruction (4 bytes), unless it trapped: then the PC
         *        is already the trap vector
         */
        inline void incPC() {
            if (!trap_taken) {
                register_PC += 4;
            }
        }

        inline void incPCby2() {
            if (!trap_taken) {
                register_PC += 2;
            }
        }

        /**
         * @brief Called before each instruction: no trap taken yet
         */
        /**
         * @brief embedded profile without a trap handler (mtvec = 0): an EBREAK or an unknown
         *        instruction ends the run, as bare-metal programs expect. With a handler, and in
         *        the linux profile, they trap.
         */
        [[nodiscard]] bool stopsOnTrap() const {
            auto mtvec = CSR.find(CSR_MTVEC);
            return !hasSupervisor() && (mtvec == CSR.end() || mtvec->second == 0);
        }

        inline void startInstruction() {
            trap_taken = false;
            cycle_written = false;
            instret_written = false;
        }

        /**
         * @brief Called after each instruction: one cycle per instruction, and instret counts
         *        the instructions that retired (not one that trapped). A counter that the
         *        instruction itself wrote keeps the written value.
         */
        inline void endInstruction() {
            if (!cycle_written) {
                cycle_count++;
            }
            if (!instret_written && !trap_taken) {
                instret_count++;
            }
        }

        /**
         * @brief Get CSR value
         * @param csr CSR number to access
         * @return CSR value
         */
        T getCSR(int csr) {
            T ret_value;

            switch (csr) {
                case CSR_CYCLE:
                case CSR_MCYCLE:
                    /* RV64 reads all 64 bits; RV32 reads the low half (high half in CYCLEH) */
                    ret_value = static_cast<T>(cycle_count);
                    break;
                case CSR_CYCLEH:
                case CSR_MCYCLEH:
                    ret_value = static_cast<T>(cycle_count >> 32);
                    break;
                case CSR_INSTRET:
                case CSR_MINSTRET:
                    ret_value = static_cast<T>(instret_count);
                    break;
                case CSR_INSTRETH:
                case CSR_MINSTRETH:
                    ret_value = static_cast<T>(instret_count >> 32);
                    break;
                case CSR_TIME:
                    /* embedded: nanoseconds (as before); linux: the CLINT mtime counter */
                    ret_value = static_cast<T>(timeCounter());
                    break;
                case CSR_TIMEH:
                    ret_value = static_cast<T>(timeCounter() >> 32);
                    break;
                case CSR_MIP:
                    ret_value = CSR[CSR_MIP] | hw_pending | hw_level;
                    break;
                case CSR_SSTATUS:
                    ret_value = CSR[CSR_MSTATUS] & sstatusReadMask();
                    break;
                case CSR_SIE:
                    ret_value = CSR[CSR_MIE] & CSR[CSR_MIDELEG];
                    break;
                case CSR_SIP:
                    ret_value = (CSR[CSR_MIP] | hw_pending | hw_level) & CSR[CSR_MIDELEG];
                    break;
                case CSR_FFLAGS:
                    ret_value = fcsr & FCSR_FLAGS_MASK;
                    break;
                case CSR_FRM:
                    ret_value = fcsr >> FCSR_FRM_SHIFT;
                    break;
                case CSR_FCSR:
                    ret_value = fcsr;
                    break;
                    [[likely]] default:
                    ret_value = CSR[csr];
                    break;
            }
            return ret_value;
        }

        /**
         * @brief Check that the current mode can access a CSR
         * @param csr CSR number
         * @param write true if the instruction writes the CSR
         * @return false if the access must raise an illegal-instruction exception:
         *         CSR not implemented, privilege above the current mode, write to a
         *         read-only CSR, counter not enabled in mcounteren/scounteren, or
         *         satp in S-mode with mstatus.TVM = 1
         */
        bool csrAccessible(int csr, bool write) const {
            if (((csr >> 8) & 0x3) > static_cast<int>(mode)) {
                return false;
            }
            if (write && ((csr >> 10) & 0x3) == 0x3) {
                return false;
            }
            if (csr == CSR_SATP && mode == PrivilegeMode::Supervisor && (CSR.at(CSR_MSTATUS) & MSTATUS_TVM)) {
                return false;
            }
            /* The floating-point CSRs, like the FP instructions, are illegal while mstatus.FS is Off */
            if (csr >= CSR_FFLAGS && csr <= CSR_FCSR) {
                return fpEnabled();
            }
            constexpr bool rv32 = sizeof(T) == 4;
            /* Unprivileged counters: cycle, time, instret, hpmcounter3..31 (and the high halves on RV32) */
            if ((csr >= 0xC00 && csr <= 0xC1F) || (rv32 && csr >= 0xC80 && csr <= 0xC9F)) {
                return counterEnabled(csr & 0x1F);
            }
            return csrImplemented(csr);
        }

        /**
         * @brief The CSR exists in this configuration (RV32/RV64, profile), whatever the
         *        current privilege mode
         */
        bool csrImplemented(int csr) const {
            constexpr bool rv32 = sizeof(T) == 4;
            switch (csr) {
                /* Machine mode */
                case CSR_MSTATUS:
                case CSR_MISA:
                case CSR_MIE:
                case CSR_MTVEC:
                case CSR_MSCRATCH:
                case CSR_MEPC:
                case CSR_MCAUSE:
                case CSR_MTVAL:
                case CSR_MIP:
                case CSR_MCYCLE:
                case CSR_MINSTRET:
                case CSR_MVENDORID:
                case CSR_MARCHID:
                case CSR_MIMPID:
                case CSR_MHARTID:
                    return true;
                case CSR_MSTATUSH:
                case CSR_MCYCLEH:
                case CSR_MINSTRETH:
                    return rv32;
                case CSR_MCOUNTEREN:
                    return hasUser();
                case CSR_MEDELEG:
                case CSR_MIDELEG:
                    return hasSupervisor();
                /* Supervisor mode */
                case CSR_SATP:
                case CSR_SSTATUS:
                case CSR_SIE:
                case CSR_STVEC:
                case CSR_SCOUNTEREN:
                case CSR_SSCRATCH:
                case CSR_SEPC:
                case CSR_SCAUSE:
                case CSR_STVAL:
                case CSR_SIP:
                    return hasSupervisor();
                case CSR_FFLAGS:
                case CSR_FRM:
                case CSR_FCSR:
                    return hasF();
                default:
                    break;
            }
            /* PMP: pmpcfg0..15 (only even numbers on RV64) and pmpaddr0..63. Registers only:
             * the checks are not modelled */
            if (csr >= CSR_PMPCFG0 && csr <= CSR_PMPCFG0 + 15) {
                return rv32 || (csr & 1) == 0;
            }
            if (csr >= CSR_PMPADDR0 && csr <= CSR_PMPADDR0 + 63) {
                return true;
            }
            /* Hardware performance monitor: mhpmcounter3..31 and mhpmevent3..31 (read as zero) */
            if ((csr >= 0xB03 && csr <= 0xB1F) || (csr >= 0x323 && csr <= 0x33F)) {
                return true;
            }
            if (csr >= 0xB83 && csr <= 0xB9F) {
                return rv32;
            }
            /* Unprivileged counters: cycle, time, instret, hpmcounter3..31 (and the high halves on RV32) */
            if ((csr >= 0xC00 && csr <= 0xC1F) || (rv32 && csr >= 0xC80 && csr <= 0xC9F)) {
                return true;
            }
            return false;
        }

        /**
         * @brief true for the hardware performance monitor CSRs, which read zero and ignore writes
         */
        static bool isHpmCsr(int csr) {
            return (csr >= 0xB03 && csr <= 0xB1F) || (csr >= 0xB83 && csr <= 0xB9F)
                   || (csr >= 0x323 && csr <= 0x33F) || (csr >= 0xC03 && csr <= 0xC1F)
                   || (csr >= 0xC83 && csr <= 0xC9F);
        }

        /**
         * @brief Set CSR value
         * @param csr   CSR number to access
         * @param value new value to register
         */
        void setCSR(int csr, T value) {
            /* @FIXME: rv32mi-p-ma_fetch tests doesn't allow MISA to be writable,
             * but Volume II: Privileged Architecture v1.10 says MISA is writable (?)
             */
            const T s_int = hasSupervisor() ? static_cast<T>(MIP_S_BITS) : 0;
            if (isHpmCsr(csr)) {
                return;
            }
            /* satp and mstatus (MPRV, MPP, SUM, MXR) decide how addresses translate */
            if (csr == CSR_SATP || csr == CSR_MSTATUS || csr == CSR_SSTATUS) {
                bumpTranslationEpoch();
            }
            switch (csr) {
                case CSR_MISA:
                    break;
                case CSR_MSTATUS:
                    CSR[csr] = legalizeMstatus(value);
                    break;
                case CSR_SSTATUS: {
                    T mask = SSTATUS_WRITE_MASK | (hasF() ? static_cast<T>(MSTATUS_FS_MASK) : 0);
                    CSR[CSR_MSTATUS] = legalizeMstatus((CSR[CSR_MSTATUS] & ~mask) | (value & mask));
                    break;
                }
                case CSR_MEDELEG:
                    CSR[csr] = hasSupervisor() ? (value & static_cast<T>(MEDELEG_MASK)) : 0;
                    break;
                case CSR_MIDELEG:
                    CSR[csr] = value & s_int;
                    break;
                case CSR_MIE: {
                    /* embedded profile: the legacy timer (MTIP) and the UART (MEIP) are the interrupt
                       sources (no CLINT or PLIC) */
                    const T m_int = hasSupervisor() ? static_cast<T>(MIP_M_BITS)
                                                    : static_cast<T>(MIP_MTIP | MIP_MEIP);
                    CSR[csr] = value & (m_int | s_int);
                    break;
                }
                /* Counters: the write sets the value, and the writing instruction does not count */
                case CSR_MCYCLE:
                    cycle_count = writeCounter(cycle_count, value, false);
                    cycle_written = true;
                    break;
                case CSR_MCYCLEH:
                    cycle_count = writeCounter(cycle_count, value, true);
                    cycle_written = true;
                    break;
                case CSR_MINSTRET:
                    instret_count = writeCounter(instret_count, value, false);
                    instret_written = true;
                    break;
                case CSR_MINSTRETH:
                    instret_count = writeCounter(instret_count, value, true);
                    instret_written = true;
                    break;
                case CSR_MCOUNTEREN:
                case CSR_SCOUNTEREN:
                    /* 32-bit registers: on RV64 the upper half reads zero */
                    CSR[csr] = value & static_cast<T>(0xFFFFFFFFULL);
                    break;
                case CSR_MTVEC:
                case CSR_STVEC:
                    /* MODE is WARL: 0 (direct) or 1 (vectored); a reserved MODE leaves the register unchanged */
                    if ((value & 0x3) < 2) {
                        CSR[csr] = value;
                    }
                    break;
                case CSR_SIE: {
                    T mask = CSR[CSR_MIDELEG];
                    CSR[CSR_MIE] = (CSR[CSR_MIE] & ~mask) | (value & mask);
                    break;
                }
                case CSR_MIP:
                    /* Software can only set or clear the S-level bits; M-level bits come from devices */
                    CSR[csr] = value & s_int;
                    break;
                case CSR_SIP: {
                    /* Only SSIP is writable through sip, and only when delegated */
                    T mask = CSR[CSR_MIDELEG] & static_cast<T>(MIP_SSIP);
                    CSR[CSR_MIP] = (CSR[CSR_MIP] & ~mask) | (value & mask);
                    break;
                }
                /* Floating-point CSRs: a write makes the FP state dirty */
                case CSR_FFLAGS:
                    fcsr = (fcsr & ~FCSR_FLAGS_MASK) | (static_cast<std::uint32_t>(value) & FCSR_FLAGS_MASK);
                    setFpDirty();
                    break;
                case CSR_FRM:
                    fcsr = (fcsr & FCSR_FLAGS_MASK) | ((static_cast<std::uint32_t>(value) & 0x7) << FCSR_FRM_SHIFT);
                    setFpDirty();
                    break;
                case CSR_FCSR:
                    fcsr = static_cast<std::uint32_t>(value) & 0xFF;
                    setFpDirty();
                    break;
                case CSR_MEPC:
                case CSR_SEPC:
                    /* With the C extension only bit 0 is always zero */
                    CSR[csr] = value & ~static_cast<T>(1);
                    break;
                case CSR_SATP:
                    if constexpr (sizeof(T) == 8) {
                        /* Bare or Sv39; a write with another mode leaves satp unchanged.
                         * ASID is not used: it reads as zero */
                        T satp_mode = value >> 60;
                        if (satp_mode == 0 || satp_mode == SATP_MODE_SV39) {
                            CSR[csr] = value & ~(static_cast<T>(0xFFFF) << 44);
                        }
                    } else {
                        /* Bare or Sv32; ASID reads as zero */
                        CSR[csr] = value & ~(static_cast<T>(0x1FF) << 22);
                    }
                    break;
                [[likely]] default:
                    if constexpr (sizeof(T) == 8) {
                        /* pmpaddr holds bits 55:2 of the address on RV64 */
                        if (csr >= CSR_PMPADDR0 && csr <= CSR_PMPADDR0 + 63) {
                            value &= (static_cast<T>(1) << 54) - 1;
                        }
                    }
                    CSR[csr] = value;
                    break;
            }
        }

        /**
         * Dump register data to console
         */
        void dump() const;

        /**
         * @brief Direct read-only pointer to a CSR value, for hot paths (the MMU)
         *
         * The value is the stored one: use it only for CSRs without a read view
         * (not mip, sstatus, sie, sip or the counters).
         */
        const T *csrPointer(int csr) { return &CSR[csr]; }

        /* Privilege modes */
        Profile getProfile() const { return profile; }
        bool hasSupervisor() const { return profile == Profile::Linux; }
        bool hasUser() const { return profile == Profile::Linux; }
        PrivilegeMode getMode() const { return mode; }
        void setMode(PrivilegeMode new_mode) {
            mode = new_mode;
            bumpTranslationEpoch();
        }

        /**
         * @brief Counter that changes whenever an address could translate differently: a write
         *        to satp or mstatus, a mode change, a trap, an SFENCE.VMA. A translation cached
         *        under one value is valid while the counter keeps it.
         */
        const std::uint64_t *translationEpoch() const { return &translation_epoch; }

        void bumpTranslationEpoch() { translation_epoch++; }

        /**
         * @brief Least-privileged implemented mode (the value xRET leaves in MPP)
         */
        PrivilegeMode lowestMode() const {
            return hasUser() ? PrivilegeMode::User : PrivilegeMode::Machine;
        }

        /* Floating point (F and D extensions) */
        bool hasF() const { return fp_ext != FpExtension::None; }
        bool hasD() const { return fp_ext == FpExtension::D; }
        FpExtension getFpExtension() const { return fp_ext; }

        /* Optional extensions (-X) */
        bool hasZba() const { return isa_opts.zba; }
        bool hasZbb() const { return isa_opts.zbb; }
        bool hasZbs() const { return isa_opts.zbs; }
        bool hasZicond() const { return isa_opts.zicond; }
        const IsaOptions &getIsaOptions() const { return isa_opts; }

        /**
         * @brief An FP instruction or FP CSR access can run: F is implemented and mstatus.FS is not Off
         */
        bool fpEnabled() const { return hasF() && (*csr_mstatus & MSTATUS_FS_MASK) != 0; }

        /**
         * @brief The FP state changed: mstatus.FS = Dirty, and SD = 1
         */
        void setFpDirty() {
            *csr_mstatus |= static_cast<T>(MSTATUS_FS_DIRTY) | (static_cast<T>(1) << (sizeof(T) * 8 - 1));
        }

        /**
         * @brief f register as stored: FLEN bits (with D, a single-precision value is NaN-boxed)
         */
        std::uint64_t getFRaw(unsigned int reg_num) const { return fregs[reg_num & 0x1F]; }

        /**
         * @brief Write a double-precision value (or the raw FLEN bits) to an f register
         */
        void setFRaw(unsigned int reg_num, std::uint64_t value) {
            fregs[reg_num & 0x1F] = hasD() ? value : (value | 0xFFFFFFFF00000000ULL);
            setFpDirty();
        }

        /**
         * @brief Single-precision operand: with D, a value that is not NaN-boxed (upper 32 bits
         * not all ones) reads as the canonical NaN
         */
        std::uint32_t getF32(unsigned int reg_num) const {
            std::uint64_t value = fregs[reg_num & 0x1F];
            if (hasD() && (value >> 32) != 0xFFFFFFFFULL) {
                return 0x7FC00000;
            }
            return static_cast<std::uint32_t>(value);
        }

        /**
         * @brief Write a single-precision result, NaN-boxed
         */
        void setF32(unsigned int reg_num, std::uint32_t value) {
            fregs[reg_num & 0x1F] = 0xFFFFFFFF00000000ULL | value;
            setFpDirty();
        }

        /**
         * @brief Rounding mode in fcsr.frm
         */
        unsigned int getFrm() const { return fcsr >> FCSR_FRM_SHIFT; }

        /**
         * @brief Accrue IEEE exception flags (NV DZ OF UF NX) in fcsr.fflags
         */
        void accrueFpFlags(unsigned int flags) {
            if (flags != 0) {
                fcsr |= flags & FCSR_FLAGS_MASK;
                setFpDirty();
            }
        }

        /**
         * @brief f register access for the debugger: no change to mstatus.FS
         */
        std::uint64_t peekFReg(unsigned int reg_num) const {
            return hasD() ? fregs[reg_num & 0x1F] : (fregs[reg_num & 0x1F] & 0xFFFFFFFFULL);
        }

        void pokeFReg(unsigned int reg_num, std::uint64_t value) {
            fregs[reg_num & 0x1F] = hasD() ? value : (value | 0xFFFFFFFF00000000ULL);
        }

        /**
         * @brief Take a trap: in S-mode when it comes from S or U and medeleg/mideleg delegates it,
         *        otherwise in M-mode. Updates xstatus, xepc, xcause, xtval, the mode and the PC.
         * @param cause_code exception or interrupt code (without the interrupt bit)
         * @param interrupt true for an interrupt, false for an exception
         * @param tval value for xtval
         */
        void enterTrap(T cause_code, bool interrupt, T tval) {
            constexpr T interrupt_bit = static_cast<T>(1) << (sizeof(T) * 8 - 1);
            trap_taken = true;
            bumpTranslationEpoch();   /* the mode and mstatus change */
            T mstatus = CSR[CSR_MSTATUS];
            T deleg = interrupt ? CSR[CSR_MIDELEG] : CSR[CSR_MEDELEG];
            bool to_s = hasSupervisor() && mode != PrivilegeMode::Machine && ((deleg >> cause_code) & 1);
            T tvec;

            if (to_s) {
                /* SPIE <- SIE, SIE <- 0, SPP <- current mode */
                if (mstatus & MSTATUS_SIE) {
                    mstatus |= MSTATUS_SPIE;
                } else {
                    mstatus &= ~static_cast<T>(MSTATUS_SPIE);
                }
                mstatus &= ~static_cast<T>(MSTATUS_SIE);
                if (mode == PrivilegeMode::Supervisor) {
                    mstatus |= MSTATUS_SPP;
                } else {
                    mstatus &= ~static_cast<T>(MSTATUS_SPP);
                }
                CSR[CSR_SEPC] = register_PC;
                CSR[CSR_SCAUSE] = cause_code | (interrupt ? interrupt_bit : 0);
                CSR[CSR_STVAL] = tval;
                mode = PrivilegeMode::Supervisor;
                tvec = CSR[CSR_STVEC];
            } else {
                /* MPIE <- MIE, MIE <- 0, MPP <- current mode */
                if (mstatus & MSTATUS_MIE) {
                    mstatus |= MSTATUS_MPIE;
                } else {
                    mstatus &= ~static_cast<T>(MSTATUS_MPIE);
                }
                mstatus &= ~static_cast<T>(MSTATUS_MIE);
                mstatus &= ~static_cast<T>(MSTATUS_MPP_MASK);
                mstatus |= static_cast<T>(mode) << MSTATUS_MPP_SHIFT;
                CSR[CSR_MEPC] = register_PC;
                CSR[CSR_MCAUSE] = cause_code | (interrupt ? interrupt_bit : 0);
                CSR[CSR_MTVAL] = tval;
                mode = PrivilegeMode::Machine;
                tvec = CSR[CSR_MTVEC];
            }
            CSR[CSR_MSTATUS] = mstatus;

            /* xtvec MODE 1 (vectored): interrupts go to BASE + 4 * cause */
            T base = tvec & ~static_cast<T>(0x3);
            if (interrupt && (tvec & 0x3) == 1) {
                register_PC = base + 4 * cause_code;
            } else {
                register_PC = base;
            }
        }

        /**
         * @brief A device raises an M-level interrupt line (MSIP, MTIP or MEIP)
         *
         * The line is latched until the interrupt is taken (the devices signal edges).
         */
        void raiseHwInterrupt(unsigned int cause_code) {
            hw_pending |= (static_cast<T>(1) << cause_code) & static_cast<T>(MIP_M_BITS);
        }

        /**
         * @brief Value that CSRRS/CSRRC (and the immediate forms) modify and write back
         * @param csr CSR number
         * @param read_value what the instruction read (and returned in rd)
         *
         * For mip and sip it is only the software-writable bits: a device's interrupt line
         * (e.g. SEIP from the PLIC) is read but must not be copied into the writable bit.
         */
        T getCSRForUpdate(int csr, T read_value) const {
            if (csr == CSR_MIP || csr == CSR_SIP) {
                return *csr_mip;
            }
            return read_value;
        }

        /**
         * @brief A device sets or clears a level interrupt line (MSIP, MTIP, MEIP from the CLINT
         * and the PLIC; SEIP from the PLIC). The mip bit follows the line.
         */
        void setHwLevel(unsigned int cause_code, bool level) {
            T bit = (static_cast<T>(1) << cause_code) & static_cast<T>(MIP_M_BITS | MIP_SEIP);
            hw_level = level ? (hw_level | bit) : (hw_level & ~bit);
        }

        /**
         * @brief Highest-priority interrupt that can be taken now
         * @return its cause code, or -1 if there is none
         *
         * Priority: MEI, MSI, MTI, SEI, SSI, STI. M-level interrupts are enabled below
         * M-mode or when mstatus.MIE = 1; S-level (delegated) ones in U-mode, or in
         * S-mode when mstatus.SIE = 1.
         */
        int pendingInterrupt() const {
            T pending = (*csr_mip | hw_pending | hw_level) & *csr_mie;
            if (pending == 0) [[likely]] {
                return -1;
            }
            T mstatus = *csr_mstatus;
            T deleg = *csr_mideleg;
            bool m_enabled = mode != PrivilegeMode::Machine || (mstatus & MSTATUS_MIE);
            bool s_enabled = mode == PrivilegeMode::User
                             || (mode == PrivilegeMode::Supervisor && (mstatus & MSTATUS_SIE));
            T enabled = (m_enabled ? (pending & ~deleg) : 0) | (s_enabled ? (pending & deleg) : 0);
            for (int cause : {11, 3, 7, 9, 1, 5}) {
                if ((enabled >> cause) & 1) {
                    return cause;
                }
            }
            return -1;
        }

        /**
         * @brief An interrupt is pending and enabled in mie, whatever mstatus.MIE/SIE say:
         * the condition that ends a WFI
         */
        bool wakeUpPending() const {
            return ((*csr_mip | hw_pending | hw_level) & *csr_mie) != 0;
        }

        /**
         * @brief Some interrupt is enabled in mie, so a WFI can end
         */
        bool anyInterruptEnabled() const { return *csr_mie != 0; }

        /**
         * @brief WFI was executed: the CPU thread waits for an interrupt after this instruction
         */
        void requestWaitForInterrupt() { wfi_requested = true; }

        /**
         * @brief WFI was executed and the CPU thread has not waited yet (the request stays set)
         */
        bool waitForInterruptRequested() const { return wfi_requested; }

        /**
         * @brief Read and clear the WFI request
         */
        bool takeWaitForInterrupt() {
            bool requested = wfi_requested;
            wfi_requested = false;
            return requested;
        }

        /**
         * @brief Take an interrupt: clear its latched device line and trap
         */
        void takeInterrupt(int cause_code) {
            hw_pending &= ~(static_cast<T>(1) << cause_code);
            enterTrap(static_cast<T>(cause_code), true, 0);
        }

    private:
        static constexpr std::uint32_t FCSR_FLAGS_MASK = 0x1F;
        static constexpr int FCSR_FRM_SHIFT = 5;

        Profile profile;
        FpExtension fp_ext;
        IsaOptions isa_opts;
        std::array<std::uint64_t, 32> fregs = {{0}};   /* f0-f31 */
        std::uint32_t fcsr = 0;                        /* frm (7:5) and fflags (4:0) */
        PrivilegeMode mode = PrivilegeMode::Machine;
        T hw_pending = 0;   /* latched device interrupt lines (mip M-level bits) */
        T hw_level = 0;     /* level device interrupt lines */
        bool wfi_requested = false;  /* WFI executed, the CPU thread has not waited yet */
        std::uint64_t translation_epoch = 1;  /* see translationEpoch() */

        /* time CSR: nanoseconds (embedded) or mtime at platform::TIMEBASE_HZ (linux) */
        std::uint64_t timeCounter() const {
            std::uint64_t ns = sc_core::sc_time_stamp().value();
            return profile == Profile::Linux ? platform::mtime() : ns;
        }
        T *csr_mstatus = nullptr;
        T *csr_mie = nullptr;
        T *csr_mip = nullptr;
        T *csr_mideleg = nullptr;

        /**
         * @brief Bits of mstatus visible in sstatus
         */
        T sstatusReadMask() const {
            T mask = MSTATUS_SIE | MSTATUS_SPIE | MSTATUS_SPP | MSTATUS_FS_MASK | MSTATUS_XS_MASK
                     | MSTATUS_SUM | MSTATUS_MXR;
            if constexpr (sizeof(T) == 8) {
                mask |= static_cast<T>(0x3) << 32;   /* UXL */
            }
            mask |= static_cast<T>(1) << (sizeof(T) * 8 - 1);   /* SD */
            return mask;
        }

        /**
         * @brief Apply the WARL rules of mstatus for the implemented modes
         */
        /**
         * @brief Counter access below M-mode: mcounteren bit for S and U, and also scounteren for U
         */
        bool counterEnabled(int counter) const {
            if (mode == PrivilegeMode::Machine) {
                return true;
            }
            auto enabled = [this, counter](int csr) {
                auto it = CSR.find(csr);
                return it != CSR.end() && ((it->second >> counter) & 1);
            };
            if (!enabled(CSR_MCOUNTEREN)) {
                return false;
            }
            if (mode == PrivilegeMode::User && hasSupervisor() && !enabled(CSR_SCOUNTEREN)) {
                return false;
            }
            return true;
        }

        T legalizeMstatus(T value) const {
            /* MPP: only implemented modes; anything else reads as M */
            auto mpp = static_cast<PrivilegeMode>((value >> MSTATUS_MPP_SHIFT) & 0x3);
            bool mpp_ok = (mpp == PrivilegeMode::Machine)
                          || (mpp == PrivilegeMode::Supervisor && hasSupervisor())
                          || (mpp == PrivilegeMode::User && hasUser());
            if (!mpp_ok) {
                value |= static_cast<T>(MSTATUS_MPP_MASK);
            }
            /* Only the fields of the implemented modes are writable. Everything else reads zero:
               the WPRI bits, UIE/UPIE (no N extension), FS without F, VS/XS (no V or other state),
               and the endianness bits (little-endian only). SD summarises FS */
            T writable = static_cast<T>(MSTATUS_MIE | MSTATUS_MPIE | MSTATUS_MPP_MASK);
            if (hasF()) {
                writable |= static_cast<T>(MSTATUS_FS_MASK);
            }
            if (hasUser()) {
                writable |= static_cast<T>(MSTATUS_MPRV | MSTATUS_TW);
            }
            if (hasSupervisor()) {
                writable |= static_cast<T>(MSTATUS_SIE | MSTATUS_SPIE | MSTATUS_SPP | MSTATUS_SUM
                                           | MSTATUS_MXR | MSTATUS_TVM | MSTATUS_TSR);
            }
            value &= writable;
            if constexpr (sizeof(T) == 8) {
                /* RV64: UXL (33:32) and SXL (35:34) are 2 (64-bit) when the mode exists */
                if (hasUser()) {
                    value |= static_cast<T>(2) << 32;
                }
                if (hasSupervisor()) {
                    value |= static_cast<T>(2) << 34;
                }
            }
            if ((value & MSTATUS_FS_MASK) == MSTATUS_FS_DIRTY) {
                value |= static_cast<T>(1) << (sizeof(T) * 8 - 1);
            }
            return value;
        }

        /**
         * bank of registers (32 regs of 32bits each)
         */
        std::array<T, 32> register_bank = {{0}};

        /**
         * Program counter (32 bits width)
         */
        T register_PC;

        /**
         * The current instruction trapped (enterTrap): the PC must not advance past it
         */
        bool trap_taken = false;

        /**
         * mcycle and minstret, and whether the current instruction wrote them
         */
        std::uint64_t cycle_count = 0;
        std::uint64_t instret_count = 0;
        bool cycle_written = false;
        bool instret_written = false;

        /**
         * @brief New value of a 64-bit counter after a CSR write: the whole counter on RV64,
         *        the low half (mcycle, minstret) or the high half (the h CSRs) on RV32
         */
        std::uint64_t writeCounter(std::uint64_t counter, T value, bool high) const {
            if constexpr (sizeof(T) == 8) {
                return value;
            } else {
                auto v = static_cast<std::uint64_t>(static_cast<std::uint32_t>(value));
                return high ? ((counter & 0xFFFFFFFFULL) | (v << 32)) : ((counter & ~0xFFFFFFFFULL) | v);
            }
        }

        /**
         * CSR registers (4096 maximum)
         */
        std::unordered_map<int, T> CSR;

        Performance *perf;

        void initCSR();
    };
}
#endif
