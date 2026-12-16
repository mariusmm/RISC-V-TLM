/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * RISC-V-TLM, embedded profile: power off and reboot end the simulation, which the simulator
 * does on any access at 0x90000000 or above.
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/poweroff.h>

#define RISCV_TLM_END_OF_SIMULATION 0x90000000UL

static FUNC_NORETURN void end_simulation(void)
{
	*(volatile uint32_t *)RISCV_TLM_END_OF_SIMULATION = 0;
	CODE_UNREACHABLE;
}

void sys_arch_reboot(int type)
{
	ARG_UNUSED(type);
	end_simulation();
}

void z_sys_poweroff(void)
{
	end_simulation();
}
