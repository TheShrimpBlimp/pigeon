/* SPDX-License-Identifier: GPL-3.0-only */
/* Known FM1 1 MiB SPI NOR parts. Unknown parts remain read-only. */
#pragma once
#include <stdint.h>
static uint32_t fm1_flash_id; /* boot snapshot, also used by update identities */
static inline __attribute__((always_inline)) int fm1_flash_known(uint32_t id)
{
    return id == 0x856014u || id == 0xB36014u;
}
