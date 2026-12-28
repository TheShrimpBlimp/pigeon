/* SPDX-License-Identifier: GPL-3.0-only */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define KO_TEST_MAIN unused_ko_main
#include "ko_test.c"
static void stop_all(void){seq_stop();transport_req=0;song.rec=0;for(uint32_t k=0;k<3;k++)trk_all_off(&trk[k]);}
static void advance(uint32_t steps){uint32_t p=div_samples(2);while(steps--){chain_tick(p);for(uint32_t k=0;k<3;k++)seq_tick(&trk[k],p);}}
static void start_now(void){transport_req=0;seq_start();for(uint32_t k=0;k<3;k++)seq_tick(&trk[k],0);}
static void capture_keep(void){ko_capture_apply();ko_capture_apply();}
int main(void){
 int bad=0;ui_power_on();memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);
 ko_states[0].on=1;ko_setup();
 memset(&ko_stage,0,sizeof ko_stage);ko_product_boot();
 bad+=check("cold boot explicitly initializes pool-backed queue sentinels",ko_stage.mutes==255 && ko_scene_pending==255 && !ko_capture.write);
 stop_all();song.sel=0;go_home();song.g[G_SWING]=0;
 for(uint32_t k=0;k<3;k++){memset(trk[k].step,0,sizeof trk[k].step);trk[k].p[P_SLEN]=16;trk[k].p[P_SDIV]=2;trk[k].p[P_SSWING]=0;trk[k].p[P_SQNT]=1;trk[k].p[P_MUTE]=0;}
 for(uint32_t k=0;k<NTRK;k++)pf.mg[k]=32768;
 perf_kill=0;perf_solo=1;int punch=perf_begin(CTL);
 bad+=check("sampler keeps smooth GLO solo without retaining master punch DSP",!punch && (pf.mute&6u)==6u && (pf.act&PF_MUTE));
 int32_t muted[CTL];for(uint32_t j=0;j<256u/CTL;j++){for(uint32_t k=0;k<CTL;k++)muted[k]=1000;perf_mute(1,muted,CTL);}
 bad+=check("retained solo actually fades other tracks to silence",!muted[CTL-1]);perf_solo=0;perf_begin(CTL);
 uint32_t p=div_samples(2);ko_capture_tick(0);
 input_on(trk,60,110);ko_capture_tick(p*2);input_off(trk,60);
 ko_capture_tick(p*2);input_on(trk,61,80);ko_capture_tick(p);input_off(trk,61);stop_all();
 step_t before=trk[0].step[0];ko_capture_apply();
 bad+=check("capture first asks and leaves notes untouched",ko_capture.confirm && !memcmp(&before,&trk[0].step[0],sizeof before));
 ko_capture_apply();
 bad+=check("capture restores local pad starts, velocity and held length",trk[0].step[0].note[0]==60 && trk[0].step[0].vel==110 && trk[0].step[4].note[0]==61 && ko_note_length(ko_note_data(&motion,trk,0,0))==2);
 bad+=check("capture produces a 16-step editable unquantized pattern",trk[0].p[P_SLEN]==16 && !trk[0].p[P_SQNT] && !ko_capture.paused);
 undo_swap();bad+=check("capture undo restores previous notes and timing preferences",!memcmp(&before,&trk[0].step[0],sizeof before) && trk[0].p[P_SQNT]==1);
 undo_swap();bad+=check("capture redo restores captured notes and timing",trk[0].step[4].note[0]==61 && !trk[0].p[P_SQNT]);
 ko_capture.bars=4;capture_keep();bad+=check("four-bar capture fits existing 64-step format",trk[0].p[P_SLEN]==64 && trk[0].step[48].note[0]==60);
 ko_capture.write=ko_capture.clock=0;ko_capture.bars=1;
 for(uint32_t j=0;j<5;j++)ko_capture_on(trk,60+j,100);
 step_t saved[NSTEP];memcpy(saved,trk[0].step,sizeof saved);capture_keep();
 bad+=check("overfull capture refuses without partially replacing a track",!memcmp(saved,trk[0].step,sizeof saved) && !ko_capture.paused);
 ko_capture_tick(p+1);ko_capture_tick(0);uint32_t history=ko_capture.write;song.g[G_BPM]++;
 ko_capture_tick(1);bad+=check("tempo change invalidates old timing",history && !ko_capture.write);song.g[G_BPM]--;
 stop_all();ko_capture.write=0;motion_clear(trk);
 for(uint32_t k=0;k<3;k++){memset(trk[k].step,0,sizeof trk[k].step);trk[k].p[P_SLEN]=16;trk[k].p[P_SDIV]=2;trk[k].p[P_SQNT]=1;trk[k].step[0]=(step_t){.note={60},.n=1,.time=ST_NOTE,.vel=100};}
 ko_pattern_sel=0;ko_pattern_save();trk[0].step[0].note[0]=61;trk[0].p[P_SLEN]=32;ko_pattern_sel=1;ko_pattern_save();
 chain_defaults(&chain_config);chain_config.count=1;chain_config.row[0]=chain_row_of(0,1);
 chain_config_t original=chain_config;
 ko_pattern_sel=0;ko_pattern_start(0);start_now();
 ko_stage.mutes=255;ko_live_turn(2,1);bad+=check("mute is staged without affecting current sound",!trk[1].p[P_MUTE] && ko_stage.mutes==2);
 advance(15);bad+=check("mute waits until bar boundary",!trk[1].p[P_MUTE]);advance(1);
 bad+=check("mute applies at bar and pending state clears",trk[1].p[P_MUTE] && ko_stage.mutes==255);
 ko_live_turn(0,2);ko_live_turn(2,-1);advance(3);bad+=check("beat mute waits for next beat",trk[1].p[P_MUTE]);advance(1);bad+=check("beat mute applies together",!trk[1].p[P_MUTE]);
 ko_live_turn(0,1);ko_live_turn(3,1);uint32_t phase=ko_bar_pos;ko_pattern_select(1);chain_tick(1);
 bad+=check("immediate pattern launch preserves global bar phase",ko_bar_pos==phase+1 && ko_pattern_active==1);bad+=check("NOW applies on next audio block",trk[2].p[P_MUTE]);
 ko_live_turn(3,-1);ko_live_button(B_LFO);chain_tick(1);bad+=check("cancel leaves active mutes unchanged",trk[2].p[P_MUTE] && ko_stage.mutes==255);
 stop_all();bad+=check("stop restores pre-performance mutes and cancels requests",!trk[1].p[P_MUTE] && !trk[2].p[P_MUTE] && ko_stage.mutes==255);
 chain_config.rsv[0]=0;ko_pattern_sel=0;ko_pattern_start(0);start_now();
 ko_jam_toggle();advance(16);bad+=check("jam arms on boundary without recording preceding partial bar",ko_stage.record==1 && !ko_stage.draft.count);
 ko_pattern_select(1);advance(16);bad+=check("jam records actual completed A before queued B",ko_stage.draft.count==1 && ko_stage.draft.row[0].slot[0]==0 && ko_pattern_active==1);
 ko_live_turn(2,1);advance(16);advance(16);ko_jam_toggle();stop_all();
 bad+=check("jam retains pattern launches and applied mutes",ko_stage.ready && ko_stage.draft.count==3 && ko_stage.draft.row[1].slot[0]==1 && ko_stage.draft.row[2].slot[3]==2);
 bad+=check("jam draft leaves existing arrangement intact",!memcmp(&chain_config,&original,sizeof original));
 ko_live_button(B_SCL);bad+=check("keeping jam asks before replacing arrangement",ko_stage.confirm==1 && chain_config.count==1);ko_live_button(B_SCL);
 bad+=check("accepted jam uses existing arrangement with marked bar durations",chain_config.count==3 && chain_config.rsv[2]==0x4A && chain_valid(&chain_config));
 project_t exported,imported;project_store_t wire;project_capture(&exported);
 bad+=check("bar-duration and mute markers survive project backup roundtrip",proj_pack(&wire,&exported) && proj_import(&imported,&wire,sizeof wire) && !memcmp(&imported.chain,&chain_config,sizeof chain_config));
 ko_pattern_start(1);start_now();advance(16);bad+=check("captured arrangement switches to B after one bar",chain.row==1 && chain.lane[0]==1);advance(16);
 bad+=check("mute-only captured row preserves long B pattern phase",chain.row==2 && trk[0].seq_idx>=15 && trk[1].p[P_MUTE]);advance(16);
 bad+=check("captured arrangement stops after recorded duration",!song.playing && !chain.running && !trk[1].p[P_MUTE]);
 ko_pattern_sel=0;ko_pattern_start(0);start_now();ko_scene_request(1);ko_scene_request(1);bad+=check("scene selection can cancel pending scene",ko_scene_pending==255);
 ko_scene_request(1);ko_pattern_select(1);bad+=check("new pattern request cancels older queued scene",ko_scene_pending==255 && ko_launch_pending==1);
 ko_scene_request(1);bad+=check("new scene request cancels older queued pattern",ko_launch_pending==255);advance(16);bad+=check("live scene can launch from pattern playback",chain.row==1 && !ko_launch_mode && ko_scene_pending==255);stop_all();
 ko_stage.record=1;ko_stage.draft.count=16;ko_stage.draft.row[15].repeat=16;ko_jam_bar();
 bad+=check("full jam draft stops safely instead of overwriting",ko_stage.full && ko_stage.ready && !ko_stage.record && ko_stage.draft.count==16);
 ko.view=21;page_tap(B_FX);bad+=check("capture is reachable from recording preferences",ko.view==35);page_tap(B_LFO);ko.view=18;page_tap(B_FX);bad+=check("live controls are reachable from arrangement tools",ko.view==36);
 const char *screens=getenv("PIGEON_LIVE_SCREEN_DIR");if(screens){stop_all();go_home();ko.view=35;screen_save(screens,"capture");ko.view=36;screen_save(screens,"live");}
 printf("PIGEON 1.0 live tools: %s\n",bad?"FAILED":"PASSED");return bad!=0;
}
