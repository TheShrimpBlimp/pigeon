/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
static unsigned test_flash_id;
#define FELUCCA_ID "FM-1_9010203"
#define OTA_FLASH_ID test_flash_id
#define main inherited_ota_main
#include "ota_test.c"
#undef main
int main(void)
{
    const uint32_t ids[]={0x856014u,0xB36014u,0x123456u};
    for(uint32_t k=0;k<3;k++) {
        test_flash_id=ids[k];
        uint8_t shortq[]={0,89,17,0,0,0,255};
        host_reply(shortq,sizeof shortq);ota_service();
        assert(!memcmp(ota_msg+6,"FM-1_901",8)&&ota_msg[14]==0);
        assert(ota_msg[30]==(ids[k]>>16)&&ota_msg[31]==((ids[k]>>8)&255)&&ota_msg[32]==(ids[k]&255));
        uint8_t fullq[]={0,89,17,1,0,0,1,254};
        host_reply(fullq,sizeof fullq);ota_service();
        assert(!memcmp(ota_msg+6,FELUCCA_ID,sizeof FELUCCA_ID));
        assert(ota_msg[3]==27);
        uint32_t count=ident_replies;
        fullq[6]=2;fullq[7]=253;host_reply(fullq,sizeof fullq);ota_service();
        assert(count==ident_replies); /* unknown extension is ignored */
    }
    puts("OTA identities PASS: M-UPGRADE short name, full version and both flash IDs");
}
