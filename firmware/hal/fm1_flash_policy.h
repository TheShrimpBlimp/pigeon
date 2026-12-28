/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * PIGEON request preflight and unchanged storage layout. */
#pragma once
#include <stdint.h>
#include "ko_layout.h"
#define FL_DATA_LO      0x00097000u                /* Felucca main store */
#define FL_DATA_HI      0x000E0000u
#define FL_GLOB_LO      0x000FC000u                /* Felucca superblock / globals */
#define FL_GLOB_HI      0x000FF000u
#define FL_OTA_LO       0x000E0000u                /* M-UPGRADE loader staging, ota.c */
#define FL_OTA_HI       0x000E5000u
#define FL_AUTO_LO      0x000E5000u                /* 1.2: the autosave (storage.c OBJ_AUTOSAVE), A/B, just above */
#define FL_AUTO_HI      0x000E7000u                /* the OTA staging */
#define FL_VBANK_LO     0x000E7000u                /* 1.4.1: the FM6 voice bank (fm6_vbank.c), the sector above */
#define FL_VBANK_HI     0x000E8000u                /* (below the stock OTA's VM backup, 0xE8000: never written) */
/* [off, off + n) inside [lo, hi), without wrapping: off + n can overflow, and
 * the 1 MiB part ignores the high address bits, so a wrapped range lands low. */
#define FL_IN(off, n, lo, hi) ((uint32_t)(hi) >= (uint32_t)(lo) && (uint32_t)(off) >= (lo) && (uint32_t)(off) <= (hi) && \
                               (uint32_t)(n) <= (hi) - (uint32_t)(off))
/* Felucca's own store (projects, user samples; settings; the autosave and the FM6 voice bank: one range) */
#define FL_STORE_OK(off, n) (FL_IN(off, n, FL_DATA_LO, FL_DATA_HI) || FL_IN(off, n, FL_GLOB_LO, FL_GLOB_HI) || \
                             FL_IN(off, n, FL_AUTO_LO, FL_VBANK_HI) || \
                             (FELUCCA_KO_STORAGE && (FL_IN(off, n, KO_APP_HI, KO_APP_DATA_HI) || \
                                                    FL_IN(off, n, KO_TOP_LO, KO_TOP_HI) || \
                                                    FL_IN(off, n, KO_GROW_LO, KO_EXTRA_HI))))
/* Where the RAM driver may erase / program. The app build allows only its own
 * data regions; the update loader (firmware/loader) defines its own window. */
#ifndef FL_RANGE_OK
#define FL_RANGE_OK(off, n) (FL_STORE_OK(off, n) || FL_IN(off, n, FL_OTA_LO, FL_OTA_HI))
#endif

#define FL_CAPACITY 0x100000u
#define FL_READ_OK(off,n) FL_IN(off,n,0u,FL_CAPACITY)
#define FL_WRITE_OK(off,n) (FL_READ_OK(off,n) && FL_RANGE_OK(off,n))
#define FL_RAM_OK(p,n) ((uintptr_t)(p)>=0x01C00000u && (uintptr_t)(p)<=0x01C80000u && (uint32_t)(n)<=0x01C80000u-(uintptr_t)(p))
