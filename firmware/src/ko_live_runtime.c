/* SPDX-License-Identifier: GPL-3.0-only */
/* Audio-owned performance state. UI publishes requests under its IRQ guard.
 * Jam records completed 4/4 bars, using rsv[2] to distinguish bar durations
 * from legacy pattern-repeat arrangements. No flash access in this path. */
static struct {
 volatile uint8_t mutes,record,ready,full;
 uint8_t saved[3],restore,continuous,confirm;
 chain_config_t draft;
} ko_stage __attribute__((section(".pool"))) = {.mutes=255};
static uint32_t ko_live_mute_mask(void){
 uint32_t mask=0;for(uint32_t k=0;k<3;k++)mask|=(trk[k].p[P_MUTE]!=0)<<k;return mask;
}
static void ko_jam_bar(void){
 if(ko_stage.record==2){ko_stage.record=1;return;}
 if(ko_stage.record!=1)return;
 chain_row_t row;for(uint32_t k=0;k<3;k++)row.slot[k]=chain.running?chain.lane[k]:ko_pattern_active;
 row.slot[3]=(uint8_t)ko_live_mute_mask();row.repeat=1;
 uint32_t count=ko_stage.draft.count;
 if(count && !memcmp(ko_stage.draft.row[count-1].slot,row.slot,4) && ko_stage.draft.row[count-1].repeat<16){ko_stage.draft.row[count-1].repeat++;return;}
 if(count==CHAIN_ROWS){ko_stage.full=1;ko_stage.record=0;ko_stage.ready=1;return;}
 ko_stage.draft.row[count]=row;ko_stage.draft.count=(uint8_t)(count+1);
}
static int ko_live_boundary(const track_t *t,uint32_t n){
 uint32_t bar=16u*div_samples(2),beat=4u*div_samples(2),before=ko_bar_pos;
 ko_bar_pos=(before+n)%bar;
 if(before+n>=bar)ko_jam_bar();
 uint32_t grid=ko_stage.record?0:chain_config.rsv[0];
 if(grid==3)return 1;
 if(grid==2)return before/beat!=(before+n)/beat;
 if(grid==1)return t->seq_pos<0x7FFFFFFFu && t->seq_idx+1u==(uint32_t)t->p[P_SLEN] &&
   (ko_seq_end(t) && !chain.running?ko_end_boundary(t,n):t->seq_pos+n>=step_samples(t,div_samples(t->p[P_SDIV]),t->seq_idx));
 return before+n>=bar;
}
static void ko_live_apply_mutes(void){
 uint32_t mask=ko_stage.mutes;if(mask>7)return;
 ko_stage.mutes=255;for(uint32_t k=0;k<3;k++)trk[k].p[P_MUTE]=(mask>>k)&1u;
}
