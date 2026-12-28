/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Julius Vitkauskas
 * Adapted from hugelton/felucca-bsp chip/fm1_flash_wait.h (2d37ec8).
 * A late operation that completed is successful, and counted. Never return
 * while BUSY: callers would turn XIP on over a NOR part that cannot read.
 * The includer supplies RAMINL, T4_CNT, fl_rdsr, fl_cs/fl_tx and
 * FL_PROGRAM_POLL (PIGEON's RAM-only USB recording service). */
#pragma once
#ifndef FL_RESET_BUSY
/* A stuck NOR is reset before a chip reset. No XIP, libc or P33 calls here.
 * After felucca-bsp 2d37ec8 (Julius Vitkauskas, MPL-2.0). */
RAMINL void fl_reset_busy(void)
{
    uint32_t t0;
    volatile uint8_t cmd = 0x66;
    for (;;) {
        fl_cs(0); fl_tx(cmd); fl_cs(1);
        if (cmd == 0x99) break;
        cmd = 0x99;
    }
    t0 = T4_CNT;
    while (T4_CNT - t0 < 24u * 20000u) ;
    REG32(0x10000u) |= 1u << 4;
    for (;;) ;
}
#define FL_RESET_BUSY() fl_reset_busy()
#endif
static volatile uint32_t fl_late_erase, fl_late_program;
RAMINL int fl_wait_issued(uint32_t issued, uint32_t normal, uint32_t extended,
                          uint32_t *took_us, int program)
{
    for (;;) {
        uint32_t status, dt;
        if (program) FL_PROGRAM_POLL();
        status = fl_rdsr(0x05);
        dt = (T4_CNT - issued) / 24u;
        if (!(status & 1u)) {
            *took_us = dt;
            if (dt > normal) {
                if (program) fl_late_program++; else fl_late_erase++;
            }
            return 0;
        }
        if (dt >= extended) FL_RESET_BUSY();
    }
}
