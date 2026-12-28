/* SPDX-License-Identifier: GPL-3.0-only */
/* Stretching a note from its step to a later one (hold SEL), and drum pads that loop while held. */
#define FELUCCA_SAMPLER_ONLY 1
#define FELUCCA_KO_DUAL 1
#define KO_TEST_MAIN stretch_base_main
#include "ko_test.c"
static const uint8_t wkeys[16]={0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
static void key(uint32_t place,int down){uint32_t b=1u<<wkeys[place];if(down){fm1_in.notes|=b;host_notes|=b;}else fm1_in.notes&=~b;frame();frame();}
static uint32_t length(uint32_t part,uint32_t step,uint32_t slot){return ko_note_length(ko_note_data(&motion,&trk[part],step,slot));}
static voice_t *pad_voice(void){for(uint32_t i=0;i<NVOICE;i++)if(trk[1].v[i].active && trk[1].v[i].note==60)return &trk[1].v[i];return 0;}
int main(void){
 int bad=0;ui_power_on();memset(ko_states,0,sizeof ko_states);memset(ko_flash,255,sizeof ko_flash);slc_store_boot();fixture(0,0);fixture(1,1);fixture(2,0);ko_product_boot();render_blocks(16);go_home();song.master_q12=4096;
 song.sel=0;song.rec=0;stop_transport();ko.view=7;ko_piano_roll[0]=0;ko_seq[0].cursor=0;TSEL->p[P_SLEN]=32;for(uint32_t i=0;i<NSTEP;i++)step_clear(&trk[0].step[i]);motion_clear(trk);frames(200);
 step_t *s=trk[0].step;ko_step_note(&s[2],60,100,1);ko_step_note(&s[2],62,100,1);step_t before=s[2];
 btn_down(B_SCL);frame();frame();
 bad+=check("held SEL lights the steps with notes",ko_key_leds()==((1u<<wkeys[0])|(1u<<wkeys[2])));
 key(2,1);bad+=check("a step key selects its step",ko_seq[0].cursor==2 && !memcmp(&before,&s[2],sizeof before));
 key(9,1);bad+=check("a later key stretches every note of the held step",length(0,2,0)==8 && length(0,2,1)==8 && s[2].n==2);
 bad+=check("the cursor stays on the held step",ko_seq[0].cursor==2);key(9,0);
 key(3,1);bad+=check("pressing a nearer key shortens it again",length(0,2,0)==2);key(3,0);key(2,0);
 key(5,1);key(8,1);bad+=check("an empty step has nothing to stretch",!length(0,5,0) && !s[5].n && !s[8].n);key(8,0);key(5,0);
 key(8,1);key(2,1);bad+=check("an earlier key only selects",ko_seq[0].cursor==2 && length(0,2,0)==2);key(2,0);key(8,0);
 btn_up(B_SCL);frame();frame();bad+=check("SEL used with keys does not leave the page",ko.view==7);
 key(0,1);key(0,0);bad+=check("without SEL the keys still enter chops",s[2].n==1 || s[2].n==3);
 trk[0].p[P_SLEN]=8;btn_down(B_SCL);frame();key(12,1);bad+=check("steps past the pattern end are refused",ko_seq[0].cursor==2);key(12,0);btn_up(B_SCL);frame();frame();
 ko.view=7;press(B_SCL);bad+=check("a SEL tap still opens patterns",ko.view==8);
 static const uint8_t want[17]={0,1,2,3,4,6,6,8,8,8,12,12,12,12,16,16,16};int ok=1;for(uint32_t i=1;i<=16;i++)ok&=ko_note_lengths[ko_note_length_index(i)]==want[i];
 bad+=check("a span takes the nearest stored length, the longer on a tie",ok);
 /* pads */
 go_home();song.sel=1;ko.view=16;ko_kit_pad=0;ko_kit_params[0].decay=1;ko_knob(2,-1);ok=ko_kit_params[0].decay==0;ko_knob(2,-1);ok&=ko_kit_params[0].decay==KO_PAD_LOOP;
 ko_knob(2,-5);ok&=ko_kit_params[0].decay==KO_PAD_LOOP;ko_knob(2,1);ok&=ko_kit_params[0].decay==0;bad+=check("K3 left of FULL is LOOP",ok);
 trk_all_off(&trk[1]);render_blocks(400);trk_note_on(&trk[1],60,110);render_blocks(3000);bad+=check("a normal pad ends by itself",!pad_voice());
 ko_knob(2,-1);trk_note_on(&trk[1],60,110);render_blocks(3000);voice_t *v=pad_voice();bad+=check("a looping pad keeps sounding while held",v && v->gate && !v->s[6]);
 int32_t peak=0,o[CTL*2];for(uint32_t j=0;j<600;j++){mix_block(o,CTL);if(abs(o[0])>peak)peak=abs(o[0]);}bad+=check("and it is audible after many rounds",peak>300);
 trk_note_off(&trk[1],60);render_blocks(3000);bad+=check("letting go ends it",!pad_voice());
 ko_kit_record_t r={0};r.magic=0x3150444bu;memcpy(r.pad,ko_kit_params,sizeof r.pad);r.crc=st_crc32(&r,sizeof r-4);ok=ko_kit_record_ok(&r);r.pad[0].decay=129;r.crc=st_crc32(&r,sizeof r-4);
 bad+=check("the loop setting is stored, anything above is refused",ok && !ko_kit_record_ok(&r));
 ko_draw();puts(bad?"PIGEON STRETCH + LOOP FAILED":"PIGEON STRETCH + LOOP PASSED");return bad!=0;
}
