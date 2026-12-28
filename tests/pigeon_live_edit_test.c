/* SPDX-License-Identifier: GPL-3.0-only */
/* Playing and editing together: the kick keeps its voice, cutting a chop where it plays, undoing the last overdub,
 * entering steps while the pattern plays, and PANIC. */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define KO_TEST_MAIN live_edit_base_main
#include "ko_test.c"
static voice_t *sounding(uint32_t part,uint32_t note){for(uint32_t i=0;i<NVOICE;i++)if(trk[part].v[i].active && trk[part].v[i].note==note && trk[part].v[i].stage!=4)return &trk[part].v[i];return 0;}
static void quiet(void){for(uint32_t k=0;k<3;k++){trk_all_off(&trk[k]);for(uint32_t i=0;i<NVOICE;i++)trk[k].v[i].active=0;}render_blocks(8);}
static void key(uint32_t k,int down){uint32_t b=1u<<k;if(down){fm1_in.notes|=b;host_notes|=b;}else fm1_in.notes&=~b;frame();frame();}
static int undo_check(track_t *t,const void *want){undo_swap();return !memcmp(t->step,want,sizeof t->step);}
int main(void){
 int bad=0,ok;ui_power_on();memset(ko_states,0,sizeof ko_states);memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);fixture(2,0);ko_product_boot();render_blocks(16);go_home();song.master_q12=4096;
 song.rec=0;stop_transport();render_blocks(8);
 /* kick */
 trk_note_on(&trk[1],60,110);render_blocks(1);for(uint32_t n=61;n<64;n++){trk_note_on(&trk[1],n,110);render_blocks(1);}
 voice_t *kick=sounding(1,60);uint32_t age=kick?kick->age:0;for(uint32_t n=64;n<72;n++)trk_note_on(&trk[1],n,110);
 bad+=check("eight more hits never take the kick's voice",kick && kick->active && kick->note==60 && kick->age==age && sounding(1,71));
 trk_note_on(&trk[1],60,110);uint32_t kicks=0;for(uint32_t i=0;i<NVOICE;i++)kicks+=trk[1].v[i].active && trk[1].v[i].note==60;
 bad+=check("a second kick restarts the first",kicks==1);quiet();
 for(uint32_t i=0;i<4;i++)ko_kit_params[i].decay=KO_PAD_LOOP;trk_note_on(&trk[1],60,110);render_blocks(1);for(uint32_t n=61;n<64;n++)trk_note_on(&trk[1],n,110);
 trk_note_on(&trk[1],70,110);bad+=check("held loops give way before the kick",sounding(1,60) && sounding(1,70));for(uint32_t i=0;i<4;i++)ko_kit_params[i].decay=0;quiet();
 /* cut */
 song.sel=0;ko_table_t tab={0};tab.n=2;tab.chop[0]=(ko_chop_t){.a=0,.b=8192,.pitch=-12,.rsv=KO_NO_LOOP|KO_ONE};tab.chop[1]=(ko_chop_t){.a=8192,.b=16384,.pitch=-12,.rsv=KO_NO_LOOP|KO_ONE};
 ok=ko_restore(&tab);ko.view=20;press(B_EDIT);bad+=check("EDIT without a sounding chop still leaves the page",ok && ko_table()->n==2 && ko.view==0);
 ko.view=20;trk_note_on(&trk[0],60,110);render_blocks(200);voice_t *v=sounding(0,60);uint32_t at=v?v->ph[0]:0;
 trk_note_on(&trk[0],61,110);render_blocks(1);voice_t *w=sounding(0,61);at=v?v->ph[0]:0;
 w->active=0;ko_select(1);fm1_in.buttons=0;ok=v && ko_tap_cut();
 bad+=check("EDIT cuts at the sample being played",ok && ko_table()->n==3 && ko_table()->chop[0].b==at && ko_table()->chop[1].a==at && ko_table()->chop[1].b==8192 && ko_table()->chop[2].a==8192);
 bad+=check("the voice plays on into the new chop",v->active && (((uint32_t)v->s[4]>>8)&63u)==1 && ko.selected==1);
 render_blocks(150);uint32_t second=v->ph[0];ok=v->active && second>at && ko_tap_cut();
 bad+=check("a second tap cuts the rest of it",ok && ko_table()->n==4 && ko_table()->chop[1].b==second && ko_table()->chop[2].b==8192);
 bad+=check("a tap right after a cut is refused",ko_tap_cut() && ko_table()->n==4);
 render_blocks(3000);bad+=check("the voice ends at the end of the sound",!sounding(0,60));
 bad+=check("the last cut can be undone",ko_undo() && ko_table()->n==3);quiet();
 /* overdub */
 track_t *t=&trk[0];for(uint32_t i=0;i<NSTEP;i++)step_clear(&t->step[i]);t->p[P_SLEN]=16;ko_step_note(&t->step[1],60,100,1);step_t start[NSTEP],one[NSTEP];memcpy(start,t->step,sizeof start);
 ko.view=7;ko_seq[0].end_mode=0;song.rec=1;song.playing=1;chain.running=0;t->seq_idx=0;ko_overdub_poll();
 t->seq_idx=4;ko_step_note(&t->step[4],61,100,1);ko_overdub_poll();t->seq_idx=0;ko_overdub_poll();memcpy(one,t->step,sizeof one);
 t->seq_idx=8;ko_step_note(&t->step[8],62,100,1);ko_overdub_poll();bad+=check("undo takes away the last pass only",undo_check(t,one));
 undo_swap();bad+=check("undo again brings it back",t->step[8].n==1);t->seq_idx=0;ko_overdub_poll();t->seq_idx=9;ko_overdub_poll();t->seq_idx=0;ko_overdub_poll();
 ko_step_note(&t->step[9],63,100,1);t->seq_idx=10;ko_overdub_poll();ok=undo_check(t,t->step) && !t->step[9].n && t->step[8].n;bad+=check("empty passes do not lose the undo",ok);
 song.playing=0;song.rec=0;ko_overdub_poll();
 /* step entry while playing */
 for(uint32_t i=0;i<NSTEP;i++)step_clear(&t->step[i]);song.rec=0;stop_transport();quiet();frames(400);ko.view=7;ko_piano_roll[0]=0;ko_seq[0].cursor=3;
 btn_down(B_SCL);frame();press(B_REC);btn_up(B_SCL);frame();frame();bad+=check("SEL + REC turns step entry in playback on, without arming",ko_step_play && !(song.rec&1) && ko.view==7);
 press(B_PLAY);render_blocks(40);frame();ok=song.playing;key(2,1);key(2,0);bad+=check("a key writes the cursor step while the pattern plays",ok && song.playing && t->step[3].n==1);
 bad+=check("the key itself stays silent",!sounding(0,t->step[3].note[0]) || ko_seq[0].cursor==3);
 btn_down(B_SCL);frame();key(9,1);key(9,0);btn_up(B_SCL);frame();frame();bad+=check("SEL + a key moves the cursor in playback",ko_seq[0].cursor==5 && song.playing && ko.view==7);
 btn_down(B_SCL);frame();press(B_REC);btn_up(B_SCL);frame();frame();step_t was=t->step[5];key(2,1);key(2,0);bad+=check("off again, the keys only play",!ko_step_play && !memcmp(&was,&t->step[5],sizeof was));
 /* panic */
 trk[0].p[P_DLY]=127;trk[0].p[P_REV]=127;trk_note_on(&trk[0],60,120);render_blocks(600);btn_down(B_PLAY);for(uint32_t i=0;i<46;i++){frame();render_blocks(24);}ok=!song.playing;btn_up(B_PLAY);for(uint32_t i=0;i<60;i++){frame();render_blocks(24);}
 int32_t loud=0;int64_t tail=0;for(uint32_t i=0;i<DLY_LEN;i++)tail+=dly_buf[i]!=0;for(uint32_t j=0;j<200;j++){render_blocks(1);for(uint32_t i=0;i<CTL;i++)if(abs(mix_l[i])>loud)loud=abs(mix_l[i]);}
 printf("panic: playing %d busy %d loud %d tail %lld\n",song.playing,voices_busy(),loud,(long long)tail);
 bad+=check("PLAY held is PANIC: stopped, silent, the tails gone",ok && !song.playing && !voices_busy() && loud<64 && tail<4096);
 bad+=check("PANIC leaves the delay feedback setting",song.g[G_DFDBK]==60);
 printf("%s\n",bad?"PIGEON LIVE EDIT FAILED":"PIGEON LIVE EDIT PASSED");return bad!=0;
}
