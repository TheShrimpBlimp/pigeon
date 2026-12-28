/* SPDX-License-Identifier: GPL-3.0-only */
/* UMRA's HOME and FX workflow: SELECT steps the controls, GLO + SELECT is the tempo, per-chop pan, gain in dB,
 * three FX pages with a low-pass / high-pass filter, a page reset and a stereo chorus. */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define KO_TEST_MAIN home_fx_base_main
#include "ko_test.c"
static double left,right,edge;/* edge: sample-to-sample movement, the treble */static int32_t mix_right;
static void listen(uint32_t blocks){int32_t out[CTL*2];left=right=edge=mix_right=0;int32_t was=0;for(uint32_t j=0;j<blocks;j++){mix_block(out,CTL);for(uint32_t i=0;i<CTL;i++){mix_right|=mix_r[i];edge+=fabs((double)out[2*i]-was);was=out[2*i];left+=fabs((double)out[2*i]);right+=fabs((double)out[2*i+1]);}}}
static void silence(void){for(uint32_t k=0;k<3;k++){trk_all_off(&trk[k]);for(uint32_t i=0;i<NVOICE;i++)trk[k].v[i].active=0;}render_blocks(64);}
static void hit(uint32_t part,uint32_t note){silence();trk_note_on(&trk[part],note,110);for(uint32_t i=0;i<8;i++){ko_blend_poll();render_blocks(1);}listen(400);}
static ko_table_t chops(void){ko_table_t t={0};t.n=2;for(uint32_t i=0;i<2;i++)t.chop[i]=(ko_chop_t){.a=2048,.b=16384};return t;}
int main(void){
 int bad=0;ui_power_on();memset(ko_states,0,sizeof ko_states);memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);fixture(2,0);ko_product_boot();render_blocks(16);go_home();song.sel=0;song.master_q12=4096;for(uint32_t k=0;k<3;k++)trk[k].p[P_REV]=trk[k].p[P_DLY]=trk[k].p[P_CHOR]=trk[k].p[P_DIST]=0;ko.view=0;
 ko_table_t tab=chops();ko_restore(&tab);
 /* SELECT */
 static const uint8_t order[]={KO_TAB_PITCH,KO_TAB_CENTS,KO_TAB_REVERSE,KO_TAB_GAIN,KO_TAB_XFADE,KO_TAB_PAN,KO_TAB_POINT,KO_TAB_START};
 int ok=1;int16_t bpm=song.g[G_BPM];ko_play_edit=0;for(uint32_t i=0;i<8;i++){turn(EN_SELECT,1);ok&=ko_play_edit==order[i];}
 bad+=check("SELECT steps start, semitones, cents, direction, gain, crossfade, pan",ok);
 turn(EN_SELECT,-1);bad+=check("SELECT steps backwards and never moves the tempo",ko_play_edit==KO_TAB_POINT && song.g[G_BPM]==bpm);
 btn_down(B_GLO);frame();turn(EN_SELECT,3);btn_up(B_GLO);frames(1200);
 bad+=check("GLO + SELECT sets the tempo",song.g[G_BPM]>bpm && ko_play_edit==KO_TAB_POINT);
 ko.view=0;ko_play_edit=KO_TAB_PITCH;turn(EN_K1,2);bad+=check("semitones on knob 1",ko_table()->chop[0].pitch==2);turn(EN_K1,-2);
 /* gain */
 ko_play_edit=KO_TAB_GAIN;ko_chop_turn(0,100);bad+=check("gain stops at +6 dB",ko_gain_db(ko_table()->chop[0].gain)==6 && ko_table()->chop[0].gain<=512);
 ok=1;for(int32_t d=5;d>=-31;d--){ko_chop_turn(0,-1);ok&=ko_gain_db(ko_table()->chop[0].gain)==d;}
 bad+=check("every dB down to silence is one detent",ok);hit(0,60);bad+=check("-INF is silent",left+right==0);
 ko_edit()->chop[0].gain=2048;ko_publish(1);ko_chop_turn(0,1);bad+=check("a louder saved chop cannot go up",ko_gain_db(ko_table()->chop[0].gain)==18);
 ko_chop_turn(0,-1);bad+=check("a louder saved chop turns down by one dB",ko_gain_db(ko_table()->chop[0].gain)==17);
 /* pan */
 tab=chops();ko_restore(&tab);hit(0,60);double centre=left;ok=fabs(left-right)<centre*0.001;
 ko_play_edit=KO_TAB_PAN;ko_chop_turn(0,-100);bad+=check("pan clamps",ko_table()->chop[0].pan==-64);hit(0,60);
 bad+=check("a chop panned left leaves the right side silent",ok && !mix_right && fabs(left-centre)<centre*0.02);
 ko_chop_turn(0,96);hit(0,60);bad+=check("half right keeps the right side and halves the left",ko_table()->chop[0].pan==32 && fabs(right-centre)<centre*0.02 && fabs(left-centre/2)<centre*0.02);
 hit(0,61);bad+=check("the other chop stays centred",fabs(left-right)<left*0.001);
 trk_all_off(trk);silence();ko_chop_turn(0,-3);ko_store_sector(1);int8_t pan=ko_table()->chop[0].pan;ko_auto();ko_store_load();
 bad+=check("pan survives a save",pan==29 && ko_table()->chop[0].pan==29 && !ko_table()->chop[1].pan);
 ko_select(1);ko_copy_settings(0);bad+=check("copying chop settings copies pan",ko_table()->chop[1].pan==29);ko_select(0);
 ok=1;for(int32_t p=-64;p<64;p++){ko_table_t a={0},b;ko_disk_table_t d;a.n=1;a.chop[0]=(ko_chop_t){.b=9,.cents=-100,.gain=4095,.xfade=8,.pad=1,.pan=(int8_t)p};ko_disk_encode(&d,&a);ko_disk_decode(&b,&d);ko_chop_t *y=b.chop;if(y->pan!=p || y->cents!=-100 || y->gain!=4095 || y->xfade!=8 || y->pad!=1)ok=0;}
 bad+=check("every pan value packs beside the other settings",ok);
 /* FX pages */
 tab=chops();ko_restore(&tab);press(B_FX);ok=ko.view==1;press(B_FX);ok&=ko.view==2;press(B_FX);ok&=ko.view==KO_FX3;press(B_FX);bad+=check("FX steps through three pages",ok && ko.view==1);
 turn(EN_SELECT,-1);bad+=check("SELECT steps the FX pages too",ko.view==KO_FX3);
 for(uint32_t part=0;part<2;part++){song.sel=(uint8_t)part;int16_t *f=&trk[part].p[ko_filter_id()];*f=127;uint32_t note=60;
  hit(part,note);double open=left,bright=edge;ui.enc_t[EN_K1]=0;turn(EN_K1,-60);ok=*f==67 && ko_filter_percent(*f)<0;ko_knob(0,-1000);ok&=*f==0 && ko_filter_percent(*f)==-100;hit(part,note);double low=edge;
  ko_knob(0,1000);ok&=*f==-64 && ko_filter_percent(*f)==100;hit(part,note);double high=left;ko_knob(0,-64);ok&=*f==127;
  bad+=check(part?"drums: one knob from low-pass through OFF to high-pass":"song: one knob from low-pass through OFF to high-pass",ok && low<bright*0.95 && high<open*0.9 && high>0 && low>0);
  *f=-1;hit(part,note);bad+=check("the first high-pass step is close to OFF",fabs(left-open)<open*0.15);*f=127;}
 song.sel=0;trk[0].p[P_E7]=-37;project_t q,q2;project_store_t packed;project_capture(&q);
 bad+=check("a high-pass setting survives the unchanged project format",proj_pack(&packed,&q) && proj_unpack(&q2,packed.raw,sizeof packed) && q2.t[0].p[P_E7]==-37);
 ko.view=KO_FX3;trk[0].p[P_LEVEL]=20;press(B_EDIT);bad+=check("EDIT resets filter and volume",trk[0].p[P_E7]==127 && trk[0].p[P_LEVEL]==104);
 ko.view=2;song.g[G_DTIME]=5;song.g[G_DFDBK]=3;song.g[G_RSIZE]=4;song.g[G_RDAMP]=5;trk[0].p[P_REV]=40;press(B_EDIT);
 bad+=check("EDIT resets the shared page only",song.g[G_DTIME]==GP[G_DTIME].def && song.g[G_DFDBK]==60 && song.g[G_RSIZE]==90 && song.g[G_RDAMP]==60 && trk[0].p[P_REV]==40);
 ko.view=1;press(B_EDIT);bad+=check("EDIT resets the sends",!trk[0].p[P_REV] && ko.view==1);
 /* chorus */
 hit(0,60);ok=fabs(left-right)<left*0.001;trk[0].p[P_CHOR]=127;hit(0,60);
 int32_t out[CTL*2];double diff=0,all=0;trk_note_on(trk,60,110);for(uint32_t j=0;j<300;j++){mix_block(out,CTL);for(uint32_t i=0;i<CTL;i++){diff+=fabs((double)out[2*i]-out[2*i+1]);all+=fabs((double)out[2*i]);}}
 bad+=check("the chorus is stereo, everything else stays centred",ok && diff>all*0.05 && fabs(left-right)<left*0.25);
 for(uint32_t v=0;v<3;v++){ko.view=v==2?KO_FX3:v+1;ko_ui_invalidate();ko_draw();}ko.view=0;for(uint32_t i=0;i<KO_TABS;i++){ko_play_edit=(uint8_t)i;ko_ui_invalidate();ko_draw();}
 puts(bad?"PIGEON HOME + FX FAILED":"PIGEON HOME + FX PASSED");return bad!=0;
}
