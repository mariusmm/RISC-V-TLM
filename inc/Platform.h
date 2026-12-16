/*!
 \file Platform.h
 \brief Memory map and constants of the simulated platforms
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __PLATFORM_H__
#define __PLATFORM_H__

#include <cstdint>

#include "systemc"

namespace riscv_tlm::platform {

    /* linux profile: SiFive-compatible CLINT (msip, mtimecmp, mtime) */
    constexpr std::uint64_t CLINT_BASE = 0x02000000;
    constexpr std::uint64_t CLINT_SIZE = 0x10000;

    /*
     * linux profile: test/power-off device (SiFive test, as on QEMU virt), used through
     * syscon-poweroff and syscon-reboot: a 32-bit write of TEST_PASS powers off,
     * TEST_FAIL | (code << 16) powers off with a failure code, TEST_RESET asks for a reboot.
     * Any of them ends the simulation.
     */
    constexpr std::uint64_t TEST_BASE = 0x100000;
    constexpr std::uint64_t TEST_SIZE = 0x1000;
    constexpr std::uint32_t TEST_FAIL = 0x3333;
    constexpr std::uint32_t TEST_PASS = 0x5555;
    constexpr std::uint32_t TEST_RESET = 0x7777;

    /* linux profile: PLIC, sources 1 to PLIC_SOURCES - 1 */
    constexpr std::uint64_t PLIC_BASE = 0x0C000000;
    constexpr std::uint64_t PLIC_SIZE = 0x4000000;
    constexpr unsigned int PLIC_SOURCES = 32;

    /* PLIC source of each device */
    constexpr unsigned int UART_IRQ = 10;

    /* linux profile: NS16550A UART, 8-bit registers */
    constexpr std::uint64_t UART_BASE = 0x10000000;
    constexpr std::uint64_t UART_SIZE = 0x100;

    /* embedded profile: the same NS16550A UART, next to the legacy Timer (0x40004000) and Trace
       (0x40000000). There is no PLIC: its interrupt is the machine external interrupt (MEIP) */
    constexpr std::uint64_t EMBEDDED_UART_BASE = 0x40008000;
    constexpr unsigned int EMBEDDED_UART_CAUSE = 11;

    /* mtime and the time CSR count at this frequency (device tree timebase-frequency) */
    constexpr std::uint64_t TIMEBASE_HZ = 10000000;
    constexpr std::uint64_t MTIME_PERIOD_NS = 1000000000 / TIMEBASE_HZ;

    /* mtime = simulated time in ticks + this offset (modulo 2^64). A write to the CLINT mtime
       register sets it; the time CSR reads the same counter. One hart, one CLINT. */
    inline std::uint64_t mtime_offset = 0;

    inline std::uint64_t mtime() {
        return sc_core::sc_time_stamp().value() / MTIME_PERIOD_NS + mtime_offset;
    }

    /*
     * Interrupt lines to the CPU (CPU::irq_line_socket): a write whose data is the
     * 32-bit mcause value of the interrupt; the address says what the line does.
     */
    enum IrqOperation : std::uint64_t {
        IRQ_EDGE = 0,        /* pulse: latched until the CPU takes the interrupt (legacy Timer) */
        IRQ_LEVEL_HIGH = 1,  /* level: the mip bit is set until the device lowers the line */
        IRQ_LEVEL_LOW = 2,
    };
}

#endif /* __PLATFORM_H__ */
