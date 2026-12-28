/* SPDX-License-Identifier: GPL-3.0-only */
/* Main-loop edits; audio reads immutable decoder checkpoints. */
static const ko_comp_t KO_COMP_DEFAULT = {12, 1, 10, 10, 0}; /* dB, ratio, ms, 10ms, dB */
static const ko_table_t *ko_table(void) { return &ko.table[ko.current]; }
static ko_table_t *ko_edit(void)
{
    ko_table_t *d = &ko.table[ko.current ^ 1u];
    *d = *ko_table(); return d;
}
/* A split puts a chop in after ko_split_j, from sample ko_split_at: voices sounding past it move along with it. */
static uint32_t ko_split_j=KO_CHOPS,ko_split_at;
static uint32_t motion_guard(void);
static void motion_unguard(uint32_t flags);
static void ko_publish(int dirty)
{
    if (dirty && memcmp(ko_table(), &ko.table[ko.current ^ 1u], sizeof(ko_table_t))) {
        ko.undo = *ko_table(); ko.undo_selected = ko.selected; ko.undo_valid = 1;
    }
    /* Decoder work belongs to the main loop, never the note-on ISR. */
    const slc_src_t *src=slc_get(ko_src());
    ko_table_t *next=&ko.table[ko.current^1u];
    if(src)for(uint32_t j=0;j<next->n;j++) {
        ko_chop_t *c=&next->chop[j];const ko_chop_t *old=&ko_table()->chop[j];
        if(!c->play)c->play_st=c->st;
        else if(dirty && j<ko_table()->n && c->a==old->a && c->b==old->b && c->st==old->st && c->play==old->play)c->play_st=old->play_st;
        else c->play_st=slc_state_at(src,ko_play_pos(c));
    }
    __asm__ volatile("" ::: "memory");
    uint32_t guard=motion_guard();
    ko.current ^= 1u; ko.revision++;
    if(ko_split_j<KO_CHOPS)for(uint32_t vi=0;vi<NVOICE;vi++) {
        voice_t *v=&trk[ko_id()?2:0].v[vi];uint32_t j=((uint32_t)v->s[4]>>8)&63u;
        if(v->active && ((uint32_t)v->s[4]&KO_VOICE) && (j>ko_split_j || (j==ko_split_j && v->ph[0]>=ko_split_at)))v->s[4]+=1<<8;
    }
    ko_split_j=KO_CHOPS;
    motion_unguard(guard);
    if(dirty)for(uint32_t vi=0;vi<NVOICE;vi++)ko_blend_data(ko_id())[vi].ready=0;
    if (dirty) ko.dirty = 1;
}
static void ko_default_table(ko_table_t *d)
{
    const slc_src_t *s = slc_get(ko_src());
    memset(d, 0, sizeof *d);
    if (s) {
        d->n = s->nauto < KO_CHOPS ? s->nauto : KO_CHOPS;
        for (uint32_t j = 0; j < d->n; j++) {
            d->chop[j].a = s->apos[j];
            d->chop[j].b = j + 1u < d->n ? s->apos[j + 1u] : s->len;
            d->chop[j].st = d->chop[j].play_st = s->ast[j];
        }
    }

}
static void ko_auto(void)
{
    ko_default_table(ko_edit());
    ko.selected = ko.bank = 0; ko.cursor = 0; ko.undo_valid = 0; ko_publish(0);
}
/* Restore the source bank's original assignments without touching encoded audio. */
static int ko_reset_chops(void)
{
    if(!ko_table()->n)return 0;
    ko_default_table(ko_edit());
    ko_publish(1);ko.selected=ko.bank=0;ko.cursor=0;return 1;
}
static int ko_restore(const ko_table_t *in)
{
    const slc_src_t *s = slc_get(ko_src());
    if (!s || !in->n || in->n > KO_CHOPS) return 0;
    for (uint32_t j = 0; j < in->n; j++) {
        const ko_chop_t *c = &in->chop[j];
        if (c->a >= c->b || c->b > s->len || c->b - c->a < SLC_MIN || c->pitch < -24 || c->pitch > 24 ||
            (c->rsv & ~KO_FLAGS_MASK) || c->reverse>1 || c->cents<-100 || c->cents>100 || c->gain>4095 || c->xfade>8 || c->pan<-64 || c->pan>63) return 0;
    }
    ko_table_t *d = ko_edit(); *d = *in;
    for (uint32_t j = 0; j < d->n; j++) d->chop[j].st = slc_state_at(s, d->chop[j].a);
    ko_publish(0); return 1;
}
static void ko_scratch_tune(uint32_t id,int32_t cents) {
#if !FELUCCA_KO_SCRATCH
    (void)id;(void)cents;
#else

    int32_t ct=clamp(cents,-100,100),q=ct*16/100,rem=ct*16-q*100;
    if(rem<0){q--;rem+=100;}
    uint32_t a=pow2_q16(q),b=pow2_q16(q+1);
    ko_scratch[id].cents=(int16_t)ct;
    ko_scratch[id].tuning=(uint32_t)(((uint64_t)(a+(b-a)*(uint32_t)rem/100u)<<16)/pow2_q16(0));

#endif
}
static void ko_scratch_defaults(uint32_t id) {
#if FELUCCA_KO_SCRATCH
    ko_scratch[id].sensitivity=4;ko_scratch[id].record=0;ko_scratch[id].rate=100;
    ko_scratch[id].brake_ms=250;ko_scratch[id].release_ms=60;ko_scratch_tune(id,0);
#endif
}
static void ko_prepare_one(void)
{
    uint32_t sc = usr_nz[ko_id()?2:0] ? ((const smp_user_hdr_t *)smp_user_xip(ko_id()?2:0))->crc : 0;
    if (!ko_id() && smp_ko_pair_requested()) {
        const smp_user_hdr_t *b = (const smp_user_hdr_t *)smp_user_xip(2);
        sc ^= smp_ko_pair_valid() ? b->crc * 16777619u ^ b->rsv2[1] : 0xFFFFFFFFu;
    }
    uint32_t kc = usr_nz[1] ? ((const smp_user_hdr_t *)smp_user_xip(1))->crc : 0;
#if FELUCCA_KO_STORAGE
    if (ko_bank_active) {
        sc = ko_id() ? ko_bank_second_crc : ko_bank_song_crc; kc = ko_bank_kit_crc;
    }
#endif
    if (ko.loaded && ko.generation == smp_user_gen) return;
    if (!ko.loaded || ko.song_crc != sc || (!usr_nz[ko_id()?2:0] && ko_table()->n)) {
        ko_scratch_defaults(ko_id());
        memset(&ko_alternate[ko_id()],0,sizeof ko_alternate[0]);ko_layout[ko_id()]=0;ko_sync[ko_id()]=(ko_sync_t){.beats=4};ko_choke[ko_id()]=0;ko_quantize[ko_id()?2:0]=0;ko_auto(); ko.comp[0] = KO_COMP_DEFAULT; ko.dirty = 0;
        memset(&ko_seq[ko_id()?2:0],0,sizeof ko_seq[0]);
    }
    if (!ko.loaded || ko.kit_crc != kc) {if(!ko_id()) {ko_kit_defaults();ko_quantize[1]=0;}ko.comp[1] = KO_COMP_DEFAULT;if(!ko_id()) memset(&ko_seq[1],0,sizeof ko_seq[1]);}
    ko.song_crc = sc; ko.kit_crc = kc; ko.generation = smp_user_gen; ko.loaded = 1;
    if (ko_load_hook && !ko.dirty) ko_load_hook();
}
static void ko_prepare(void)
{
    for (uint32_t i=0;i<1u+FELUCCA_KO_DUAL;i++) {
        ko_context=i;ko.on=ko_states[0].on;ko_prepare_one();
    }
    ko_context=~0u;
}
static void ko_select(uint32_t j)
{
    uint32_t n = ko_table()->n;
    uint32_t selected=n ? (j<n ? j : n-1u) : 0;
    uint32_t cursor=n ? (ko_play_edit?ko_play_pos(&ko_table()->chop[selected]):ko_table()->chop[selected].a) : 0;
    if (ko.selected==selected && ko.cursor==cursor && ko.bank==selected/KO_PADS) return;
    ko.selected = (uint8_t)selected;
    ko.bank = ko.selected / KO_PADS; ko.cursor = cursor;
    ko.revision++;
}
/* Keep movement proportional to the waveform window, including unzoomed songs. */
#define KO_WAVE_COLS 216u
static uint32_t ko_wave_span_for(const slc_src_t *s)
{
    uint32_t span=s->len>>ko.zoom;
    if(span<KO_WAVE_COLS) span=KO_WAVE_COLS;
    return span>s->len?s->len:span;
}
static uint32_t ko_wave_quantum(const slc_src_t *s,uint32_t divisions)
{
    uint32_t step=ko_wave_span_for(s)/divisions;
    return step?step:1u;
}
static void ko_move_cursor(int32_t clicks)
{
    const slc_src_t *s = slc_get(ko_src());
    if (!s || !ko_table()->n) return;
    uint32_t quantum = ko_wave_quantum(s,24);
    ko.cursor = (uint32_t)clamp((int32_t)ko.cursor + clamp(clicks, -1000, 1000) * (int32_t)(quantum ? quantum : 1),
                              0, (int32_t)s->len);
    ko.revision++;                                  /* scrolling never selects a different chop */
}
static void ko_pitch_turn(int32_t steps);
static void ko_tab_turn(int32_t direction)
{
    uint32_t i=0;while(KO_TAB_ORDER[i]!=ko_play_edit)i++;
    ko_play_edit=KO_TAB_ORDER[(i+(direction<0?KO_TABS-1u:1u))%KO_TABS];ko_select(ko.selected);
}
static void ko_chop_turn(uint32_t knob, int32_t clicks)
{
    const slc_src_t *s = slc_get(ko_src());
    if (!s || !ko_table()->n) return;
    if (knob == 2) { ko_move_cursor(clicks); return; }
    if (knob == 3) {
        ko.zoom = (uint8_t)clamp((int32_t)ko.zoom + clamp(clicks, -6, 6), 0, 6);
        ko.revision++; return;
    }
    ko_table_t *d = ko_edit(); uint32_t j = ko.selected; ko_chop_t *c = &d->chop[j];
    int32_t quantum = (int32_t)ko_wave_quantum(s,256);
    int32_t delta = clamp(clicks, -1000, 1000) * (quantum ? quantum : 1);
    if(knob==0 && ko_play_edit==3) {c->cents=(int16_t)clamp(c->cents+clicks,-100,100);}
    else if(knob==0 && ko_play_edit==4) {
        /* Up to +6 dB; a louder chop saved earlier keeps its level and only turns down. */
        int32_t db=ko_gain_db(c->gain);c->gain=(uint16_t)ko_db_gain(clamp(db+clicks,-31,db>6?db:6));
    }
    else if(knob==0 && ko_play_edit==KO_TAB_PITCH) {ko_pitch_turn(clicks);return;}
    else if(knob==0 && ko_play_edit==KO_TAB_PAN) {c->pan=(int8_t)clamp(c->pan+clicks,-64,63);}
    else if(knob==0 && ko_play_edit==5) {c->xfade=(uint16_t)clamp(c->xfade+clicks,0,8);}
    else if (knob == 0 && ko_play_edit==2) {
        c->reverse=(uint16_t)(clicks>0);
    } else if (knob == 0 && ko_play_edit==1) {
        c->play=(uint16_t)clamp((int32_t)c->play+clamp(clicks,-1000,1000)*(256>>ko.zoom?256>>ko.zoom:1),0,65535);
        ko.cursor=ko_play_pos(c);
    } else if (knob == 0) {
        int32_t lo = 0, hi = (int32_t)c->b - SLC_MIN;
        uint32_t next=(uint32_t)clamp((int32_t)c->a + delta * 2, lo, hi);
        if(next!=c->a) {c->a=next; c->st=slc_state_at(s,c->a); }
        ko.cursor=c->a;
    } else if (knob == 1) {
        c->b = (uint32_t)clamp((int32_t)c->b + delta, (int32_t)c->a + SLC_MIN, (int32_t)s->len);
        ko.cursor=c->b;
    }
    ko_publish(1);
}
static void ko_pitch_turn(int32_t steps)
{
    if (!ko_table()->n) return;
    ko_table_t *d = ko_edit();
    ko_chop_t *c = &d->chop[ko.selected];
    c->pitch = (int16_t)clamp(c->pitch + clamp(steps, -48, 48), -24, 24);
    ko_publish(1);
}
static void ko_flag_turn(uint32_t flag, int32_t steps)
{
    if (!ko_table()->n || !steps) return;
    ko_table_t *d = ko_edit();
    ko_chop_t *c = &d->chop[ko.selected];
    int enabled = steps > 0;
    if (flag == KO_NO_LOOP) enabled = !enabled;
    c->rsv = enabled ? c->rsv | flag : c->rsv & ~flag;
    ko_publish(1);
}
static int ko_split(void)
{
    if (!ko_table()->n || ko_table()->n == KO_CHOPS) return 0;
    ko_table_t *d = ko_edit(); uint32_t j = ko.selected; ko_chop_t *c = &d->chop[j]; uint32_t at = ko.cursor;
    if (c->b - c->a < 2u * SLC_MIN) return 0;
    if (at < c->a + SLC_MIN || at > c->b - SLC_MIN) at = c->a + (c->b - c->a) / 2u;
    for (uint32_t k = d->n; k > j + 1u; k--) d->chop[k] = d->chop[k - 1u];
    d->chop[j + 1u] = *c; d->chop[j + 1u].a = at;
    d->chop[j + 1u].st = slc_state_at(slc_get(ko_src()), at); c->b = at; d->n++;
    ko_split_j=j;ko_split_at=at;
    ko_publish(1); ko_select(j + 1u); return 1;
}
static int ko_join(void)
{
    uint32_t j = ko.selected;
    if (!j || !ko_table()->n) return 0;
    ko_table_t *d = ko_edit();
    /* Join adjacent pad assignments, taking the complete range of both. */
    if (d->chop[j].a < d->chop[j - 1u].a) {
        d->chop[j - 1u].a=d->chop[j].a;
        d->chop[j - 1u].st=slc_state_at(slc_get(ko_src()),d->chop[j - 1u].a);
    }
    if (d->chop[j - 1u].b < d->chop[j].b) d->chop[j - 1u].b = d->chop[j].b;
    for (uint32_t k = j; k + 1u < d->n; k++) d->chop[k] = d->chop[k + 1u];
    d->n--; ko_publish(1); ko_select(j - 1u); return 1;
}
static int ko_duplicate(void)
{
    if(!ko_table()->n || ko_table()->n>=KO_CHOPS)return 0;
    ko_table_t *d=ko_edit();uint32_t j=ko.selected;
    for(uint32_t k=d->n;k>j+1;k--)d->chop[k]=d->chop[k-1];
    d->chop[j+1]=d->chop[j];d->n++;ko_publish(1);ko_select(j+1);return 1;
}
/* Overwrite an existing destination without inserting or renumbering keys. */
static int ko_copy_full(uint32_t source)
{
    if(source>=ko_table()->n || ko.selected>=ko_table()->n)return 0;
    if(source==ko.selected)return 1;
    ko_table_t *d=ko_edit();d->chop[ko.selected]=d->chop[source];
    ko_publish(1);ko_select(ko.selected);return 1;
}
/* Rearrange assignments, retaining decoder seek state and every chop. */
static int ko_reassign(uint32_t target, int move)
{
    uint32_t source=ko.selected,n=ko_table()->n;
    if(source>=n || target>=n)return 0;
    if(source==target)return 1;
    ko_table_t *d=ko_edit();ko_chop_t saved=d->chop[source];
    if(!move)d->chop[source]=d->chop[target];
    else if(source<target)for(uint32_t i=source;i<target;i++)d->chop[i]=d->chop[i+1];
    else for(uint32_t i=source;i>target;i--)d->chop[i]=d->chop[i-1];
    d->chop[target]=saved;ko_publish(1);ko_select(target);return 1;
}
static int ko_copy_settings(uint32_t source)
{
    if(source>=ko_table()->n || !ko_table()->n)return 0;
    ko_table_t *d=ko_edit();d->chop[ko.selected].pitch=d->chop[source].pitch;
    d->chop[ko.selected].rsv=d->chop[source].rsv;d->chop[ko.selected].play=d->chop[source].play;d->chop[ko.selected].reverse=d->chop[source].reverse;d->chop[ko.selected].cents=d->chop[source].cents;d->chop[ko.selected].gain=d->chop[source].gain;d->chop[ko.selected].xfade=d->chop[source].xfade;d->chop[ko.selected].pan=d->chop[source].pan;ko_publish(1);return 1;
}
static void ko_envelope_turn(uint32_t knob,int32_t clicks)
{
    if(!ko_table()->n)return;
    ko_table_t *d=ko_edit();ko_chop_t *c=&d->chop[ko.selected];
    if(knob<2) {uint32_t shift=knob?KO_RELEASE_SHIFT:KO_ATTACK_SHIFT;
        uint32_t value=(uint32_t)clamp((int32_t)((c->rsv>>shift)&31u)+clicks,0,31);
        c->rsv=(uint16_t)((c->rsv&~(31u<<shift))|(value<<shift));}
    else if(knob==2) {int mode=c->rsv&KO_LATCH?2:((c->rsv&KO_ONE)||((c->rsv&KO_NO_LOOP)&&!(c->rsv&KO_GATE)))?1:0;
        mode=clamp(mode+clicks,0,2);c->rsv&=~(KO_LATCH|KO_GATE|KO_ONE);
        if(mode==1)c->rsv|=KO_ONE;else if(mode==2)c->rsv|=KO_LATCH;else c->rsv|=KO_GATE;}
    else {if(clicks>0)c->rsv&=~KO_NO_LOOP;else c->rsv|=KO_NO_LOOP;}
    ko_publish(1);
}
/* One independent undo/redo slot per song, published like every other edit. */
static int ko_undo(void)
{
    if (!ko.undo_valid) return 0;
    ko_table_t *d = ko_edit(); *d = ko.undo;
    ko.undo = *ko_table();
    uint32_t selected = ko.undo_selected; ko.undo_selected = ko.selected;
    ko_publish(0); ko.dirty = 1; ko_select(selected); return 1;
}
static int ko_comp_valid(const ko_comp_t *c)
{
    return c->threshold <= 48 && c->ratio >= 1 && c->ratio <= 8 && c->attack >= 1 && c->attack <= 100 &&
           c->release >= 1 && c->release <= 50 && c->makeup <= 12;
}
static struct { int32_t envelope, gain; } ko_cr[2+FELUCCA_KO_DUAL];
/* log2(x), Q8, x is a positive Q8 ratio >= 1. Interpolate sixteen mantissa intervals. */
static uint32_t ko_log2(uint32_t x)
{
    static const uint16_t log[17] = {0,22,44,63,82,100,118,134,150,165,179,193,207,219,232,244,256};
    uint32_t oct = 0;
    while (x >= 512u) { x >>= 1; oct++; }
    uint32_t i = (x - 256u) >> 4, f = x & 15u;
    return oct * 256u + log[i] + ((log[i + 1u] - log[i]) * f >> 4);
}
/* Linked mid/side peak compression before pan/sends. Smooth gain and exact bypass. */
static __attribute__((noinline)) void ko_compress(track_t *t, int32_t *b, int32_t *side, uint32_t n)
{
    if (!n) return;
    uint32_t part = (uint32_t)(t-trk);
    if (!ko_song(t) && !ko_kit(t)) return;
    ko_comp_t c = ko_track_state(t)->comp[part==1];
    if (!ko_comp_valid(&c) || (c.ratio == 1 && !c.makeup)) {
        ko_cr[part].gain = 32768; ko_cr[part].envelope = 0; return;
    }
    int32_t peak = 0;
    for (uint32_t i = 0; i < n; i++) {
        int32_t x = clamp(b[i], -1048575, 1048575); x = x < 0 ? -x : x;
        if (x > peak) peak = x;
        if (side) {
            x = clamp(side[i], -1048575, 1048575); x = x < 0 ? -x : x;
            if (x > peak) peak = x;
        }
    }
    int32_t env = ko_cr[part].envelope; uint32_t rel = FS * c.release / 100u;
    if (peak > env) env = peak;
    else env -= (env - peak) * (int32_t)n / (int32_t)(rel > n ? rel : n);
    int32_t threshold = (int32_t)pow2_q16(-(int32_t)c.threshold * 32) >> 1, target = 32768;
    if (env > threshold) {
        uint32_t above = ko_log2((uint32_t)env * 256u / (uint32_t)threshold);
        int32_t attenuation = (int32_t)(above * 192u * (c.ratio - 1u) / (256u * c.ratio));
        target = (int32_t)(pow2_q16(-attenuation) >> 1); /* conventional ratio in dB */
    }
    int32_t gain = ko_cr[part].gain ? ko_cr[part].gain : 32768;
    uint32_t tau = target < gain ? FS * c.attack / 1000u : rel;
    int32_t next = gain + (target - gain) * (int32_t)n / (int32_t)(tau > n ? tau : n);
    int32_t makeup = (int32_t)(pow2_q16(c.makeup * 32) >> 4), gq = gain * 1024;
    int32_t slope = (next - gain) * 1024 / (int32_t)n; /* one divide per block */
    for (uint32_t i = 0; i < n; i++) {
        gq += slope;
        int32_t q12 = (gq >> 13) * makeup >> 12;
        b[i] = ((clamp(b[i], -1048575, 1048575) >> 4) * q12) >> 8;
        if (side) side[i] = ((clamp(side[i], -1048575, 1048575) >> 4) * q12) >> 8;
    }
    ko_cr[part].envelope = env; ko_cr[part].gain = next;
}

static int ko_layout_switch(void) {
    if(!ko_table()->n)return 0;
    ko_table_t old=*ko_table();
    if(ko_alternate[ko_id()].n && !ko_restore(&ko_alternate[ko_id()]))return 0;
    ko_alternate[ko_id()]=old;ko_layout[ko_id()]^=1;ko.undo_valid=0;ko.dirty=1;ko.revision++;ko_select(0);return 1;
}
static void ko_choke_group_turn(int32_t steps) {
    if(!ko_table()->n)return;
    ko_table_t *d=ko_edit();ko_chop_t *c=&d->chop[ko.selected];
    uint32_t group=(uint32_t)clamp((int32_t)(c->rsv>>KO_CHOKE_SHIFT)+steps,0,3);
    c->rsv=(uint16_t)((c->rsv&~(3u<<KO_CHOKE_SHIFT))|(group<<KO_CHOKE_SHIFT));ko_publish(1);
}
