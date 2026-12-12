/*!
 \file Platform.h
 \brief Memory map and constants of the simulated platforms
*/
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __PLATFORM_H__
#define __PLATFORM_H__

#include <cstdint>

namespace riscv_tlm::platform {

    /* linux profile: SiFive-compatible CLINT (msip, mtimecmp, mtime) */
    constexpr std::uint64_t CLINT_BASE = 0x02000000;
    constexpr std::uint64_t CLINT_SIZE = 0x10000;

    /* linux profile: PLIC, sources 1 to PLIC_SOURCES - 1 */
    constexpr std::uint64_t PLIC_BASE = 0x0C000000;
    constexpr std::uint64_t PLIC_SIZE = 0x4000000;
    constexpr unsigned int PLIC_SOURCES = 32;

    /* PLIC source of each device */
    constexpr unsigned int UART_IRQ = 10;

    /* linux profile: NS16550A UART, 8-bit registers */
    constexpr std::uint64_t UART_BASE = 0x10000000;
    constexpr std::uint64_t UART_SIZE = 0x100;

    /* mtime and the time CSR count at this frequency (device tree timebase-frequency) */
    constexpr std::uint64_t TIMEBASE_HZ = 10000000;
    constexpr std::uint64_t MTIME_PERIOD_NS = 1000000000 / TIMEBASE_HZ;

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
