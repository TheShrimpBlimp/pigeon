/* SPDX-License-Identifier: GPL-3.0-only */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define FELUCCA_KO_SCRATCH 0
#define KO_TEST_MAIN unused_ko_main
#include "ko_test.c"
int main(void){
 int bad=0;ui_power_on();memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);
 ko_states[0].on=1;ko_setup();render_blocks(32);song.sel=0;go_home();
 trk[0].p[P_CHRD]=CH_MAJ;trk[0].p[P_AMODE]=AM_CHORD;
 uint8_t notes[4]={0};int32_t root=0;uint16_t mask=99;
 bad+=check("retired chord settings cannot expand a sampler pad",chord_make(trk,60,notes,&root,&mask)==1 && notes[0]==60 && root==60 && !mask);
 input_on(trk,60,100);int playing=0;for(uint32_t i=0;i<NVOICE;i++)playing|=trk[0].v[i].active;
 bad+=check("retired arp setting cannot silence live sampler input",playing);trk_all_off(trk);song.playing=0;
 ko_scratch_record_t saved;memset(&saved,0,sizeof saved);saved.magic=KO_SCRATCH_MAGIC;
 saved.song_crc[0]=ko.song_crc;saved.pref[0].rate=-123;saved.pref[0].cents=17;saved.pref[0].brake_ms=250;
 saved.crc=st_crc32(&saved,sizeof saved-4);
 uint32_t off=SLC_REC_OFF+KO_SCRATCH_REC_OFF;
 memcpy((uint8_t *)ko_flash+off,&saved,sizeof saved);memset(ko_scratch,0,sizeof ko_scratch);ko_store_load();
 bad+=check("retired scratch preferences are not activated",!ko_scratch[0].rate && !ko_scratch[0].cents);
 int rc=ko_store_sector(1);
 bad+=check("saving active metadata preserves retired scratch bytes",(rc==0 || rc==3) && !memcmp((uint8_t *)ko_flash+off,&saved,sizeof saved));
 int32_t mixed[CTL],before[CTL];vmod_t mod={0};
 for(uint32_t k=0;k<CTL;k++)mixed[k]=(int32_t)(100+k);
 memcpy(before,mixed,sizeof before);
 const uint32_t retired[]={1,3};
 for(uint32_t k=0;k<2;k++){
  track_t *t=trk+retired[k];t->v[0].active=1;
  slice_render(t,&t->v[0],mixed,CTL,&mod);
  bad+=check("unsupported SLICE track preserves audio already mixed",!t->v[0].active&&!memcmp(before,mixed,sizeof mixed));
 }
 printf("PIGEON legacy pruning: %s\n",bad?"FAILED":"PASSED");return !!bad;
}
