/*!
 \file QuantumKeeper.cpp
 \brief Quantum keeper of the CPU: counts instructions in an integer
 \author Màrius Montón
 \date December 2026
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "QuantumKeeper.h"

namespace riscv_tlm {

    void InstructionQuantumKeeper::inc(const sc_core::sc_time &t) {
        m_local_time += t;
        flush();
    }

    void InstructionQuantumKeeper::set(const sc_core::sc_time &t) {
        pending = 0;
        m_local_time = t;
        flush();
    }

    bool InstructionQuantumKeeper::need_sync() const {
        return sc_core::sc_time_stamp() + localTime() >= m_next_sync_point;
    }

    void InstructionQuantumKeeper::sync() {
        flush();
        tlm_utils::tlm_quantumkeeper::sync();
    }

    void InstructionQuantumKeeper::reset() {
        pending = 0;
        tlm_utils::tlm_quantumkeeper::reset();
        flush();
    }

    sc_core::sc_time InstructionQuantumKeeper::get_current_time() const {
        return sc_core::sc_time_stamp() + localTime();
    }

    sc_core::sc_time InstructionQuantumKeeper::get_local_time() const {
        return localTime();
    }

    sc_core::sc_time InstructionQuantumKeeper::compute_local_quantum() {
        sc_core::sc_time quantum = tlm_utils::tlm_quantumkeeper::compute_local_quantum();
        sc_core::sc_time next_activity = sc_core::sc_time_to_pending_activity();
        return next_activity < quantum ? next_activity : quantum;
    }

    sc_core::sc_time InstructionQuantumKeeper::localTime() const {
        return m_local_time + sc_core::sc_time::from_value(instruction_value * pending);
    }

    void InstructionQuantumKeeper::flush() {
        m_local_time += sc_core::sc_time::from_value(instruction_value * pending);
        pending = 0;
        sc_core::sc_time now = sc_core::sc_time_stamp() + m_local_time;
        if (now >= m_next_sync_point) {
            budget = 1;
        } else {
            std::uint64_t left = (m_next_sync_point - now).value();
            budget = std::max<std::uint64_t>(1, (left + instruction_value - 1) / instruction_value);
        }
    }
}
