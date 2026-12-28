/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise the real persist_boot -> save -> cleared RAM -> load path with
 * each JEDEC ID. This is a NOR model, not a physical cold-power-cycle test. */
#define BACKUP_TEST_MAIN inherited_backup_main
#include "backup_test.c"
int main(void)
{
    int bad=0;
    const uint32_t ids[]={0x856014u,0xB36014u};
    for(uint32_t k=0;k<2;k++) {
        reset();host_flash_id=ids[k];flash_ok=0;persist_boot();
        bad+=check("known JEDEC enables persistent storage",flash_ok&&fm1_flash_id==ids[k]);
        trk[0].step[0]=(step_t){{60},1,ST_NOTE,0,96,0,0};
        project_save(0);
        project_store_t stored=proj_slot[0];
        bad+=check("project reaches NOR",st_load(OBJ_PROJECT0,&proj_wire,sizeof proj_wire)==sizeof stored &&
                   !memcmp(&stored,&proj_wire,sizeof stored));
        memset(proj_slot,0,sizeof proj_slot);memset(trk,0,sizeof trk);
        memset(&persist_saved,0,sizeof persist_saved);flash_ok=0;
        persist_boot();
        bad+=check("after RAM loss boot reloads the saved project",flash_ok&&!memcmp(&stored,&proj_slot[0],sizeof stored));
        project_load(0);
        bad+=check("loaded note survives simulated restart",trk[0].step[0].note[0]==60&&trk[0].step[0].vel==96);
    }
    reset();host_flash_id=0x123456u;flash_ok=1;persist_boot();
    bad+=check("unknown chip stays RAM-only without erasing",!flash_ok&&!erases&&fm1_flash_id==host_flash_id);
    puts(bad?"CHIP PERSISTENCE FAILED":"Both-chip persistence model PASS");return !!bad;
}
