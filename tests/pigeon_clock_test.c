/* SPDX-License-Identifier: GPL-3.0-only */
/* External clock: steady tempo under jitter, quick real changes, and Song Position. */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define KO_TEST_MAIN clock_base_main
#include "ko_test.c"
static double ms_at;
static void send(uint32_t st,uint32_t d1,uint32_t d2){midi_enqueue((st>=0xF8u?0xFu:3u)|st<<8|d1<<16|d2<<24,1);events_block(CTL);}
static void clocks(uint32_t n,double bpm,int jitter){static uint32_t r=7;
 while(n--){r=r*1103515245u+12345u;fm1_ms=(uint32_t)(ms_at+(jitter?(double)((r>>16)%3u)-1.0:0)+0.5);send(0xF8,0,0);ms_at+=60000.0/bpm/24;}}
static void setup(void){seq_stop();song.g[G_CLOCK]=0;events_block(CTL);song.g[G_BPM]=120;song.g[G_CLOCK]=1;events_block(CTL);
 for(uint32_t k=0;k<3;k++){memset(trk[k].step,0,sizeof trk[k].step);trk[k].p[P_SLEN]=16;trk[k].p[P_SDIV]=2;trk[k].p[P_SQNT]=1;trk[k].p[P_SSWING]=0;}}
int main(void){
 int bad=0;ui_power_on();memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);ko_product_boot();render_blocks(8);go_home();
 setup();ms_at=1000;fm1_ms=1000;send(0xFA,0,0);clocks(200,120,1);
 uint32_t lo=~0u,hi=0;for(uint32_t i=0;i<960;i++){clocks(1,120,1);if(midi_beat_samples<lo)lo=midi_beat_samples;if(midi_beat_samples>hi)hi=midi_beat_samples;}
 bad+=check("1 ms of clock jitter moves the tempo by less than 0.5 %",(hi-lo)*200u<=lo && song.g[G_BPM]==120);
 clocks(49,150,0);bad+=check("a real tempo change is followed within two beats",song.g[G_BPM]==150);
 clocks(24*3+1,151,0);bad+=check("a one BPM change is followed too",song.g[G_BPM]==151);
 /* Song Position */
 setup();uint32_t p=div_samples(2);
 send(0xF2,5,0);bad+=check("Song Position is ignored for a playing sequencer only",!song.playing);
 send(0xFB,0,0);seq_tick(&trk[0],0);
 bad+=check("Continue after Song Position 5 plays step 6 first",song.playing && trk[0].seq_idx==5 && !trk[0].seq_pos);
 send(0xF2,9,0);bad+=check("Song Position does not move a running sequencer",trk[0].seq_idx==5);
 send(0xFC,0,0);send(0xF2,0,1);send(0xFB,0,0);seq_tick(&trk[0],0);
 bad+=check("both data bytes count: 128 sixteenths is step 1 of loop 9",trk[0].seq_idx==0 && ko_pass[0]==8);
 send(0xFC,0,0);trk[0].p[P_SDIV]=1;trk[1].p[P_SDIV]=6;trk[2].p[P_SDIV]=3;send(0xF2,3,0);
 bad+=check("an eighth-note track joins half way through its step",trk[0].seq_idx==1 && trk[0].seq_pos==div_samples(1)/2);
 bad+=check("a slow track joins at its fraction of a step",trk[1].seq_idx==0 && trk[1].seq_pos>div_samples(6)*3/8-8 && trk[1].seq_pos<=div_samples(6)*3/8);
 send(0xFB,0,0);seq_tick(&trk[2],0);bad+=check("a 1/32 track starts exactly on its step",trk[2].seq_idx==6);
 bad+=check("queued launches keep the master's bar",ko_bar_pos>=3*p && ko_bar_pos<3*p+CTL*4);
 seq_stop();song.g[G_CLOCK]=0;events_block(CTL);uint16_t was=trk[0].seq_idx;send(0xF2,1,0);
 bad+=check("Song Position is ignored on the internal clock",trk[0].seq_idx==was);
 puts(bad?"PIGEON CLOCK FAILED":"PIGEON CLOCK PASSED");return bad!=0;
}
