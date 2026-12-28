/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Adapted from hugelton/felucca-bsp chip/fm1_flash_access.h (014add8 and review).
 * PIGEON has no CPU1 worker: a running, unheld CPU1 cannot grant flash access. */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
#ifndef FM1_FLASH_ICFG_READ
FM1_INLINE uint32_t fm1_flash_icfg_read(void)
{
    uint32_t v;
    __asm__ volatile("%0 = icfg" : "=r"(v) :: "memory");
    return v;
}
#define FM1_FLASH_ICFG_READ() fm1_flash_icfg_read()
#endif
#ifndef FM1_FLASH_ICFG_WRITE
FM1_INLINE void fm1_flash_icfg_write(uint32_t v)
{
    __asm__ volatile("icfg = %0" :: "r"(v) : "memory");
}
#define FM1_FLASH_ICFG_WRITE(v) fm1_flash_icfg_write(v)
#endif
#ifndef FM1_FLASH_SYNC
#define FM1_FLASH_SYNC() __asm__ volatile("csync" ::: "memory")
#endif
#ifndef FM1_FLASH_CORE
FM1_INLINE uint32_t fm1_flash_core(void)
{
    uint32_t v;
    __asm__ volatile("%0 = cnum" : "=r"(v));
    return v;
}
#define FM1_FLASH_CORE() fm1_flash_core()
#endif
#ifndef FM1_FLASH_C1_CON
#define FM1_FLASH_C1_CON (*(volatile uint32_t *)0x1EEE004u)
#endif
FM1_INLINE uint32_t irq_save(void)
{
    uint32_t f = FM1_FLASH_ICFG_READ();
    FM1_FLASH_ICFG_WRITE(f & ~0x300u); /* hold priority 7 as well; retain context */
    FM1_FLASH_SYNC();
    return f;
}
FM1_INLINE void irq_restore(uint32_t f)
{
    FM1_FLASH_SYNC();
    FM1_FLASH_ICFG_WRITE(f);
}
FM1_INLINE int fm1_flash_access_ok(void)
{
    uint32_t c = FM1_FLASH_C1_CON;
    return FM1_FLASH_CORE() == 0 && (FM1_FLASH_ICFG_READ() & 0x300u) != 0x300u &&
           (!(c & 8u) || (c & 2u));
}
