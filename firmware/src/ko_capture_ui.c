/* SPDX-License-Identifier: GPL-3.0-only */
static struct {step_t step[NSTEP];uint8_t timing[NSTEP][4];} ko_capture_draft __attribute__((section(".pool")));
static __attribute__((noinline)) void ko_capture_apply(void){
 if(transport_busy() || song.rec || voices_busy()){ui_message("STOP / RELEASE KEYS");return;}
 if(!ko_capture.confirm || ko_capture.target!=song.sel || ko_capture.fingerprint!=ko_phrase_fingerprint()){
 ko_capture.target=song.sel;ko_capture.fingerprint=ko_phrase_fingerprint();ko_capture.paused=1;RING_PUBLISH();ko_capture.confirm=1;ui.force=1;ui_message("ENV AGAIN: REPLACE TRACK");return;}
 uint32_t track=song.sel,period=ko_capture.period,count=ko_capture.write<KO_CAPTURE_N?ko_capture.write:KO_CAPTURE_N;
 uint32_t latest=0,found=0,bars=ko_capture.bars?ko_capture.bars:1;
 if(ko_capture.crc[track]!=ko_capture_crc(track))count=0;
 for(uint32_t j=0;j<count;j++){
  const ko_capture_note_t *e=&ko_capture.note[(ko_capture.write-count+j)%KO_CAPTURE_N];
  if(e->track==track && e->velocity){latest=e->at;found=1;}
 }
 if(!found || !period){ui_message("NO RECENT NOTES");goto done;}
 uint32_t length=bars*16u,end=(latest/(period*16u)+1u)*(period*16u),begin=end-length*period,needed=0;
 memset(&ko_capture_draft,0,sizeof ko_capture_draft);
 for(uint32_t j=0;j<count;j++){
  const ko_capture_note_t *e=&ko_capture.note[(ko_capture.write-count+j)%KO_CAPTURE_N];
  uint32_t rel=e->at-begin;
  if(e->track!=track || !e->velocity || rel>=length*period)continue;
  uint32_t step=(rel+period/2u)/period;int32_t nudge=rec_nudge((int32_t)rel-(int32_t)(step*period),period);
  step%=length;step_t *s=&ko_capture_draft.step[step];
  for(uint32_t n=0;n<s->n;n++)if(s->note[n]==e->note){ui_message("CAPTURE TOO DENSE");goto done;}
  if(s->n==4){ui_message("CAPTURE TOO DENSE");goto done;}
  uint32_t duration=e->held?ko_capture.clock-e->at:e->duration,li=0;
  if(track!=1 && duration){
   uint32_t steps=(duration+period/2u)/period;if(!steps)steps=1;
   li=1;for(uint32_t q=2;q<12;q++)if((int32_t)ko_note_lengths[q]-(int32_t)steps<=
       (int32_t)steps-(int32_t)ko_note_lengths[li])li=q;
  }
  uint32_t data=(li<<4)|((uint32_t)clamp(nudge,-8,7)&15u);
  ko_capture_draft.timing[step][s->n]=(uint8_t)data;needed+=data!=0;
  s->note[s->n++]=e->note;s->time=ST_NOTE;if(e->velocity>s->vel)s->vel=e->velocity;
 }
 for(uint32_t j=0;j<motion.count;j++)needed+=(motion.event[j].place>>6)!=track;
 if(needed>MOTION_MAX){ui_message("NOTE TIMING STORE FULL");goto done;}
 step_undo_take(TSEL,0x7F00u|track);undo.what|=KO_UNDO_CAPTURE;ko_capture.undo_end=ko_seq[track].end_mode;motion_clear(TSEL);
 memcpy(TSEL->step,ko_capture_draft.step,sizeof TSEL->step);
 TSEL->p[P_SLEN]=(int16_t)length;TSEL->p[P_SDIV]=2;TSEL->p[P_SSWING]=0;TSEL->p[P_SQNT]=0;
 for(uint32_t i=0;i<length;i++)for(uint32_t j=0;j<TSEL->step[i].n;j++)
  (void)ko_note_put(TSEL,i,j,ko_capture_draft.timing[i][j]);
 ko_seq[track].enabled=1;ko_seq[track].end_mode=0;ko_seq[track].cursor=0;
 motion_undo_done(TSEL);ui_message("CAPTURED / HOLD SAVE UNDO");
 done:ko_capture.confirm=ko_capture.paused=0;ui.force=1;
}
