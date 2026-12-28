/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Copyright (C) 2026 Charles Vestal
 * Contributions by henri / hdavid
 * From hugelton/felucca-bsp 249f81d (update-record preservation). */
#pragma once
/* an update record as the loader takes one: "AT" at bytes 6..7, a nonzero CRC-16 at 0 over the 78 bytes from 2 */
static int ldr_is_record(const uint8_t *r)
{
    return ota_rd16(r + 6) == 0x5441u && ota_rd16(r) && ota_rd16(r) == ota_crc16(r + 2, 78, 0);
}

/* a record outside the loader's own staging, at at (r: its 80 bytes as read): made invalid where it is, nothing else
 * of its sector changed. Its first k bytes are programmed to 0 (NOR: bits only go to 0, no erase): the CRC field 0,
 * the layout's magic and "AT" gone, and k grows from 8 until the CRC over bytes 2..79 is nonzero, so neither a CRC
 * check nor "AT" can take it any more. 0 = read back, no record there now */
static int ldr_record_kill(uint32_t at, uint8_t *r)
{
    static uint8_t zero[80];                         /* (in RAM, as the driver wants its sources) */
    uint32_t k, i;
    for (k = 0; k < 8u; k++)
        r[k] = 0;
    while (k < 80u && !ota_crc16(r + 2, 78, 0))
        r[k++] = 0;
    if (!ota_crc16(r + 2, 78, 0) || ldr_prog(at, zero, k) || ldr_fread(at, r, 80))
        return -1;
    for (i = 0; i < k; i++)
        if (r[i])
            return -1;
    return ota_crc16(r + 2, 78, 0) ? 0 : -1;
}

