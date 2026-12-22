/*!
 \file IsaOptions.h
 \brief Optional ISA extensions of the simulated hart (-X)
 \author Màrius Montón
 \date December 2026
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INC_ISAOPTIONS_H_
#define INC_ISAOPTIONS_H_

namespace riscv_tlm {

/**
 * @brief Optional extensions besides F and D (-X): bit manipulation (Zba, Zbb, Zbs: together
 *        B) and integer conditional operations (Zicond). All off by default: their encodings
 *        are then illegal instructions, as on an RV32IMAC/RV64IMAC hart.
 */
    struct IsaOptions {
        bool zba = false;
        bool zbb = false;
        bool zbs = false;
        bool zicond = false;

        /** B: Zba, Zbb and Zbs together */
        [[nodiscard]] bool b() const { return zba && zbb && zbs; }
    };
}

#endif /* INC_ISAOPTIONS_H_ */
