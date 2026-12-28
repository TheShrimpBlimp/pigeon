/* SPDX-License-Identifier: GPL-3.0-only */
/* Startup snapshots only: an editor query never changes clocks or supplies. */
#pragma once
#include "fm1_power.h"
#include "fm1_power_guard.h"
static struct {
    uint32_t rails_before, rails_after, clock_source, pll, dividers;
} pigeon_hw;
static uint32_t pigeon_hw_rails(void)
{
    uint32_t before = fm1_p33_timeouts;
    uint32_t io = fm1_p33_read(0x05u), vdc = fm1_p33_read(0x06u), sys = fm1_p33_read(0x09u);
    return before == fm1_p33_timeouts ? io | vdc << 8 | sys << 16 : 0xFFFFFFFFu;
}
static void pigeon_hardware_boot(void)
{
    pigeon_hw.rails_before = pigeon_hw_rails();
    fm1_power_boot(fm1_boot.p3_rst & 1u);
    pigeon_hw.rails_after = pigeon_hw_rails();
    pigeon_hw.clock_source = REG32(0x10014u);
    pigeon_hw.pll = REG32(0x119ACu);
    pigeon_hw.dividers = REG32(0x10008u);
}
/* Version 1: 15 little-endian 32-bit words, each transported in five 7-bit
 * chunks. Raw clock registers are included: unknown modes aren't guessed. */
static void pigeon_hardware_values(uint32_t v[15])
{
    v[0] = fm1_flash_id;
    v[1] = fm1_power_status;
    v[2] = pigeon_hw.clock_source;
    v[3] = pigeon_hw.pll;
    v[4] = pigeon_hw.dividers;
    v[5] = pigeon_hw.rails_before;
    v[6] = pigeon_hw.rails_after;
    v[7] = fm1_boot.p3_rst;
    v[8] = fm1_boot.rst_src;
    v[9] = fm1_p33_timeouts;
    v[10] = fl_late_erase;
    v[11] = fl_late_program;
    v[12] = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.pc : 0;
    v[13] = fm1_crash.magic == FM1_CRASH_MAGIC ? fm1_crash.dbg : 0;
    v[14] = FM1_FLASH_C1_CON;
}
