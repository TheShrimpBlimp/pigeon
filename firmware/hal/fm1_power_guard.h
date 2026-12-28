/* SPDX-License-Identifier: GPL-3.0-only */
/* A failed supply startup is skipped until a cold power-on. The paired words
 * distinguish our warm-reset breadcrumb from uninitialised SRAM. No flash writes.
 * Inspired by JIANT 8684ab3's safe start; the power sequence is Melodee's. */
#pragma once
#ifndef FM1_POWER_NOINIT
#define FM1_POWER_NOINIT __attribute__((section(".noinit")))
#endif
enum { FM1_POWER_UNKNOWN, FM1_POWER_READY, FM1_POWER_FAILED, FM1_POWER_SKIPPED };
#define FM1_POWER_PENDING 0x50575231u
#define FM1_POWER_SKIP 0x50575232u
static volatile struct { uint32_t state, inverse; } fm1_power_guard FM1_POWER_NOINIT;
static uint32_t fm1_power_status;
static void fm1_power_boot(uint32_t cold)
{
    uint32_t state = fm1_power_guard.state;
    if (!cold && fm1_power_guard.inverse == ~state &&
        (state == FM1_POWER_PENDING || state == FM1_POWER_SKIP)) {
        fm1_power_guard.state = FM1_POWER_SKIP;
        fm1_power_guard.inverse = ~FM1_POWER_SKIP;
        fm1_power_ready = 0;
        fm1_power_status = FM1_POWER_SKIPPED;
        return;
    }
    fm1_power_guard.state = FM1_POWER_PENDING;
    fm1_power_guard.inverse = ~FM1_POWER_PENDING;
    fm1_power_ready = (uint8_t)fm1_power_init();
    fm1_power_status = fm1_power_ready ? FM1_POWER_READY : FM1_POWER_FAILED;
}
static void fm1_power_boot_complete(void)
{
    if (fm1_power_status == FM1_POWER_READY) {
        fm1_power_guard.state = 0;
        fm1_power_guard.inverse = 0;
    }
}
