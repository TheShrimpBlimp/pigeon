/* SPDX-License-Identifier: GPL-3.0-only */
#define main inherited_loader_main
#include "ldr_test.c"
#undef main
int main(void)
{
    uint8_t original[4096],record[80];
    uint32_t rng=7;
    for(uint32_t trial=0;trial<2000;trial++) {
        for(uint32_t i=0;i<4096;i++){rng=rng*1664525u+1013904223u;original[i]=(uint8_t)(rng>>24);}
        uint8_t *r=original+0xF00;r[6]='A';r[7]='T';ota_wr16(r,ota_crc16(r+2,78,0));
        if(!ldr_is_record(r))continue;
        memcpy(nor+0xE8000,original,4096);memcpy(record,r,80);
        if(ldr_record_kill(0xE8F00,record))return 1;
        if(ldr_is_record(nor+0xE8F00)||memcmp(nor+0xE8000,original,0xF00)||
           memcmp(nor+0xE8F50,original+0xF50,0xB0))return 1;
    }
    /* Clearing every nonzero field would leave CRC 0: callers must fall back
     * to erasing this record's sector, never report successful invalidation. */
    memset(record,0,80);record[6]='A';record[7]='T';ota_wr16(record,ota_crc16(record+2,78,0));
    memcpy(nor+0xE8F00,record,80);
    if(!ldr_record_kill(0xE8F00,record))return 1;
    if(bad_range)return 1;
    puts("Update records PASS: randomized neighbors preserved; zero-CRC fallback required");return 0;
}
