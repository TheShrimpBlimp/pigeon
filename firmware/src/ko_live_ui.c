/* SPDX-License-Identifier: GPL-3.0-only */
static void ko_live_turn(uint32_t k,int32_t steps){
 if(!steps)return;
 ko_stage.confirm=0;
 if(!k){
  if(ko_stage.record){ui_message("JAM USES NEXT BAR");return;}
  chain_config.rsv[0]=(uint8_t)clamp(chain_config.rsv[0]+steps,0,3);
 }else if(k<=3){
  fm1_irq_off();uint32_t mask=ko_stage.mutes<8?ko_stage.mutes:ko_live_mute_mask();
  if(steps>0)mask|=1u<<(k-1);else mask&=~(1u<<(k-1));
  if(song.playing){
   if(!ko_stage.restore){for(uint32_t j=0;j<3;j++)ko_stage.saved[j]=(uint8_t)trk[j].p[P_MUTE];ko_stage.restore=1;}
   ko_stage.mutes=(uint8_t)mask;
  }
  else trk[k-1].p[P_MUTE]=steps>0;
  fm1_irq_on();
 }
 ui.force=1;
}
static void ko_jam_toggle(void){
 ko_stage.confirm=0;
 if(ko_stage.record){fm1_irq_off();ko_stage.record=0;ko_stage.ready=ko_stage.draft.count!=0;fm1_irq_on();ui_message("JAM STOPPED / SEL KEEP");}
 else if(ko_stage.ready){ui_message("KEEP OR DISCARD JAM");}
 else {
  if(transport_busy() && (!chain.running || !ko_launch_mode)){ui_message("PLAY PATTERNS TO JAM");return;}
  if(!transport_busy() && !ko_pattern_start(0))return;
  fm1_irq_off();memset(&ko_stage.draft,0,sizeof ko_stage.draft);
  ko_stage.draft.rsv[1]=0x4D;ko_stage.draft.rsv[2]=0x4A;
  ko_stage.full=0;ko_stage.record=2;fm1_irq_on();
  ui_message("JAM ARMED / NEXT BAR");
 }
 ui.force=1;
}
static __attribute__((noinline)) int ko_live_button(uint32_t b){
 if(b==B_REC)ko_jam_toggle();
 else if(b==B_SCL){
  if(transport_busy() || ko_stage.record)ui_message("STOP BEFORE KEEPING JAM");
  else if(!ko_stage.ready)ui_message("NO RECORDED JAM");
  else if(ko_stage.confirm!=1){ko_stage.confirm=1;ui_message("SEL AGAIN: REPLACE SONG");}
  else {chain_config=ko_stage.draft;ko_section=0;ko_stage.ready=ko_stage.confirm=0;ui_message("JAM KEPT / SAVE TO STORE");}
 }else if(b==B_LFO){
  if(ko_stage.record)ui_message("REC STOPS JAM FIRST");
  else if(ko_stage.ready && ko_stage.confirm!=2){ko_stage.confirm=2;ui_message("LFO AGAIN: DISCARD JAM");}
  else {ko_stage.ready=ko_stage.confirm=0;ko_stage.mutes=ko_scene_pending=ko_launch_pending=255;ui_message("PENDING CHANGES CANCELLED");}
 }else if(b==B_ENV)ko.view=8;
 else if(b==B_FX || b==B_EDIT || b==B_HOME)ko.view=18;
 else if(b==B_PLAY){if(transport_busy())transport_req=2;else ko_pattern_start(0);}
 else if(b==B_SEQ || b==B_ARP || b==B_GLO)return 0;
 ui.force=1;return 1;
}
static void ko_scene_request(uint32_t row){
 if(row>=chain_config.count){ui_message("EMPTY SCENE");return;}
 if(!song.playing || (!chain.running && !ko_launch_ready)){ui_message("PLAY PATTERNS FIRST");return;}
 const chain_row_t *r=&chain_config.row[row];
 for(uint32_t k=0;k<3;k++)if((!chain.running || ko_launch_mode) && r->slot[k]<4 && !(ko_pattern_mask&(1u<<r->slot[k]))){ui_message("SCENE PATTERN MISSING");return;}
 fm1_irq_off();ko_launch_pending=255;ko_scene_pending=ko_scene_pending==row?255:(uint8_t)row;fm1_irq_on();ui.force=1;
}
