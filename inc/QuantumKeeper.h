/*!
 \file QuantumKeeper.h
 \brief Quantum keeper of the CPU: counts instructions in an integer
 \author Màrius Montón
 \date December 2026
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_QUANTUMKEEPER_H_
#define INC_QUANTUMKEEPER_H_

#include <cstdint>

#include "systemc"
#include "tlm_utils/tlm_quantumkeeper.h"

namespace riscv_tlm {

    /**
     * @brief Quantum keeper of the CPU: counts instructions in an integer
     *
     * The sync points are those of a tlm_quantumkeeper given inc(instruction time) and asked
     * need_sync() after every instruction, without the sc_time arithmetic and the
     * sc_time_stamp() call per instruction: the number of instructions to the next sync point
     * is computed when the local quantum starts.
     *
     * The local quantum also ends at the next scheduled activity (a timer deadline, a device
     * poll): with a plain quantum an interrupt from a timer is taken up to one quantum late,
     * while this way the event runs at its time and the CPU takes the interrupt at the same
     * instruction as without temporal decoupling.
     */
    class InstructionQuantumKeeper : public tlm_utils::tlm_quantumkeeper {
    public:
        explicit InstructionQuantumKeeper(const sc_core::sc_time &instruction_time) :
                instruction_value(instruction_time.value()) {}

        /**
         * @brief One instruction ran (inline: called after every instruction)
         * @return true when the CPU must synchronise (call sync())
         */
        bool tick() { return ++pending >= budget; }

        /**
         * @brief Simulated time went on outside the quantum (a WFI): count again from now
         */
        void restart() { flush(); }

        void inc(const sc_core::sc_time &t) override;

        void set(const sc_core::sc_time &t) override;

        bool need_sync() const override;

        void sync() override;

        void reset() override;

        sc_core::sc_time get_current_time() const override;

        sc_core::sc_time get_local_time() const override;

    protected:
        sc_core::sc_time compute_local_quantum() override;

    private:
        std::uint64_t instruction_value;   /* time of one instruction, in time-resolution units */
        std::uint64_t pending = 0;         /* instructions not yet added to m_local_time */
        std::uint64_t budget = 1;          /* instructions from the last flush to the sync point */

        [[nodiscard]] sc_core::sc_time localTime() const;

        /**
         * @brief Add the pending instructions to the local time, and count the instructions
         *        to the sync point: the first n >= 1 with now + n * instruction >= sync point
         */
        void flush();
    };
}

#endif /* INC_QUANTUMKEEPER_H_ */
