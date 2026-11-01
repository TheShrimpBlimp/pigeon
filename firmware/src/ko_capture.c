/* SPDX-License-Identifier: GPL-3.0-only */
/* Retrospective MIDI/pad events, never audio. Audio IRQ is the sole writer.
 * Bounded history is transient; applying a take is a stopped, undoable UI edit. */
#define KO_CAPTURE_N 128u
typedef struct {uint32_t at,duration;uint8_t track,note,velocity,held;} ko_capture_note_t;
static struct {
 ko_capture_note_t note[KO_CAPTURE_N];
 uint32_t clock,write,period,crc[3],fingerprint;
 uint8_t bars,confirm,paused,target,undo_end;
} ko_capture __attribute__((section(".pool")));
static uint32_t ko_capture_crc(uint32_t k){return k==1?ko_states[0].kit_crc:ko_states[k==2].song_crc;}
static void ko_capture_tick(uint32_t n){
 uint32_t period=div_samples(2);
 /* A tempo change starts a new timing epoch; old events cannot be mis-scaled. */
 if(ko_capture.period!=period){ko_capture.write=ko_capture.clock=0;ko_capture.period=period;}
 ko_capture.clock+=n;
}
static void ko_capture_on(track_t *t,uint32_t note,uint32_t velocity){
 if(ko_capture.paused || !ko_states[0].on || t<trk || t>=trk+SAMPLER_PARTS || note>127 || !velocity ||
    (!song.playing && song.rec))return;
 uint32_t k=(uint32_t)(t-trk),crc=ko_capture_crc(k);
 if(ko_capture.crc[k]!=crc){
  for(uint32_t i=0;i<KO_CAPTURE_N;i++)if(ko_capture.note[i].track==k)ko_capture.note[i].velocity=0;
  ko_capture.crc[k]=crc;
 }
 ko_capture_note_t *e=&ko_capture.note[ko_capture.write++%KO_CAPTURE_N];
 *e=(ko_capture_note_t){.at=ko_capture.clock,.track=(uint8_t)k,.note=(uint8_t)note,.velocity=(uint8_t)velocity,.held=1};
}
static void ko_capture_off(track_t *t,uint32_t note){
 if(ko_capture.paused || t<trk || t>=trk+SAMPLER_PARTS)return;
 uint32_t count=ko_capture.write<KO_CAPTURE_N?ko_capture.write:KO_CAPTURE_N;
 for(uint32_t i=0;i<count;i++){
  ko_capture_note_t *e=&ko_capture.note[(ko_capture.write-1u-i)%KO_CAPTURE_N];
  if(e->held && e->velocity && e->track==(uint32_t)(t-trk) && e->note==note){
   e->duration=ko_capture.clock-e->at;e->held=0;break;
  }
 }
}
