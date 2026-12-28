/* SPDX-License-Identifier: GPL-3.0-only */
/* KO metadata belongs to its sample slots, not to projects. No engine/parameter IDs added.
 * Main-loop edits publish an entire table with one byte; audio never reads a partial edit. */
#define KO_VIEW_COUNT (FELUCCA_SAMPLER_ONLY?38u:33u+FELUCCA_USB_SAMPLE+FELUCCA_KO_MAINT)
#define KO_UNDO_CAPTURE 8u /* restores capture-specific timing with the pattern undo */
#define KO_PADS 27u
#define KO_CHOPS 32u
/* Reserved metadata bits: zero means LOOP on / LATCH off, including old FKO1 records. */
#define KO_NO_LOOP 1u
#define KO_LATCH 2u
#define KO_ATTACK_SHIFT 2u
#define KO_RELEASE_SHIFT 7u
#define KO_ONE 8192u /* explicit one-shot, independent of stored loop preference */
#define KO_GATE 4096u /* nonlooping hold: release follows the key */
#define KO_CHOKE_SHIFT 14u
#define KO_FLAGS_MASK (KO_NO_LOOP|KO_LATCH|(31u<<KO_ATTACK_SHIFT)|(31u<<KO_RELEASE_SHIFT)|KO_GATE|KO_ONE|(3u<<KO_CHOKE_SHIFT))
#define KO_V_FADE (1u << 19)
#define KO_V_SCRATCH (1u << 20)
#define KO_VOICE (1u << 23)
#define KO_V_NO_LOOP (1u << 22)
#define KO_V_LATCH (1u << 21)
typedef struct { uint32_t a, b, st; int16_t pitch; uint16_t rsv; uint32_t play_st; uint16_t play, reverse; int16_t cents; uint16_t gain, xfade; uint8_t pad; int8_t pan; } ko_chop_t;
/* Fraction of the loop span: zero retains the original trigger position. */
static __attribute__((noinline)) uint32_t ko_play_pos(const ko_chop_t *c) { uint32_t span=c->b-c->a;return c->a+(span>>16)*c->play+(((span&65535u)*c->play)>>16); }
/* What knob 1 edits on a song's HOME. The IDs are internal; SELECT and LFO step through KO_TAB_ORDER (UMRA's order). */
enum {KO_TAB_START,KO_TAB_POINT,KO_TAB_REVERSE,KO_TAB_CENTS,KO_TAB_GAIN,KO_TAB_XFADE,KO_TAB_PITCH,KO_TAB_PAN,KO_TABS};
static const uint8_t KO_TAB_ORDER[KO_TABS]={KO_TAB_START,KO_TAB_PITCH,KO_TAB_CENTS,KO_TAB_REVERSE,KO_TAB_GAIN,KO_TAB_XFADE,KO_TAB_PAN,KO_TAB_POINT};
static uint8_t ko_play_edit;
static uint32_t pow2_q16(int32_t d16);
/* Chop gain in whole decibels. 0 is the stored default (0 dB), 1 is silence. */
static uint32_t ko_db_gain(int32_t db) { return db<-30 ? 1u : (pow2_q16(db*32)+128u)>>8; }
static int32_t ko_gain_db(uint32_t gain) { int32_t db=24;if(!gain)return 0;while(db>-31 && ko_db_gain(db)>gain)db--;return db; }
typedef struct { uint32_t n; ko_chop_t chop[KO_CHOPS]; } ko_table_t;
typedef struct { uint8_t threshold, ratio, attack, release, makeup; } ko_comp_t;
typedef struct {
    ko_table_t table[2], undo;
    uint8_t undo_valid, undo_selected;
    volatile uint8_t current, on, bank;
    uint8_t selected, view, dirty, loaded, zoom;
    uint32_t generation, cursor, revision, song_crc, kit_crc;
    ko_comp_t comp[2];
} ko_state_t;
static ko_state_t ko_states[1+FELUCCA_KO_DUAL];
static uint32_t ko_context=~0u;
static uint32_t ko_id(void) { return FELUCCA_KO_DUAL && (ko_context<2 ? ko_context : song.sel==2); }
#define ko (ko_states[ko_id()])
static uint32_t ko_src(void) { return ko_id() ? 3u : 1u; }
static ko_state_t *ko_track_state(const track_t *t) { return &ko_states[FELUCCA_KO_DUAL && t==trk+2]; }
static void (*ko_load_hook)(void);
/* Set only around a local end-audition trigger, never MIDI or sequencer notes. */
/* Existing project steps hold four note IDs; both sequencer views share them. */
static volatile uint8_t ko_chord_full;
static volatile uint8_t ko_fill; /* performance only: hold ARP on a sequencer page */
static uint8_t ko_note_fresh[SAMPLER_PARTS];
static void ko_note_clear(track_t *t,int defaults);
/* Keep chord editing out of the per-audio-block inline path. */
static void ko_note_remove(step_t *s,uint32_t slot);
static __attribute__((noinline)) int ko_step_note(step_t *s,uint32_t note,uint32_t vel,int toggle) {
    if(s->time!=ST_NOTE){for(uint32_t j=4;j;j--)ko_note_remove(s,j-1);memset(s,0,sizeof *s);s->time=ST_NOTE;}
    for(uint32_t i=0;i<s->n;i++)if(s->note[i]==note){
        if(!toggle)return 1;
        ko_note_remove(s,i);
        for(uint32_t j=i+1;j<s->n;j++)s->note[j-1]=s->note[j];
        s->note[--s->n]=0;
        if(!s->n&&!s->hit)s->time=ST_REST;
        return 1;
    }
    if(s->n>=4)return 0;
    s->note[s->n++]=(uint8_t)note;
    if(vel>s->vel)s->vel=(uint8_t)vel;
    return 1;
}
static uint8_t ko_piano_roll[SAMPLER_PARTS];
static uint8_t ko_piano_low[SAMPLER_PARTS] = {60,60,60};
static uint8_t ko_tail_preview; /* 1: ending; 2: edited beginning, both local gated auditions */
static volatile uint32_t ko_tail_button_mask;
static volatile uint8_t ko_tail_used;
static int ko_song(const track_t *t)
{
    return ko_states[0].on && (t == &trk[0] || (FELUCCA_KO_DUAL && t==trk+2)) && t->eng_req == 13u && t->p[P_E0] == (t==trk+2 ? 3 : 1) && t->p[P_E1] == 5;
}
static int ko_kit(const track_t *t)
{
    return ko_states[0].on && t == &trk[1] && t->eng_req == 4u && t->p[P_E7] == 1;
}
/* Preserve old white-pad note IDs; black keys add chops 17..27. */
static int32_t ko_pad(uint32_t key)
{
    static const int8_t pad[27] = {0,16,1,17,2,18,3,4,19,5,20,6,7,21,8,22,9,23,10,11,24,12,25,13,14,26,15};
    return key < 27u ? pad[key] : -1;
}

/* Solo is a transient performance state; stored mute values remain untouched. */
static volatile int8_t ko_solo = -1;
static int ko_muted(const track_t *t)
{
    return t->p[P_MUTE] || (ko_states[0].on && t < trk+SAMPLER_PARTS &&
                           ko_solo >= 0 && t != trk+ko_solo);
}

/* Pattern notes retain the project ABI; timing preferences use old metadata reserved bytes. */
static struct {
    volatile uint8_t enabled, end_mode, cursor;
    uint8_t pending;
    uint32_t age[NVOICE], baseline[NVOICE];
} ko_seq[SAMPLER_PARTS];
/* PIGEON always uses sampler sequencing. The optional upstream mode still
 * requires SEQ to opt in; that transient UI flag is cleared on project restore. */
static int ko_seq_on(const track_t *t) { return ko_states[0].on && t>=trk && t<trk+SAMPLER_PARTS && (FELUCCA_SAMPLER_ONLY || ko_seq[t-trk].enabled) && (ko_song(t)||ko_kit(t)); }
static int ko_seq_end(const track_t *t) { return ko_seq_on(t) && ko_seq[t-trk].end_mode; }
static volatile uint8_t ko_seq_firing;
#define KO_QUEUE_CAP 64u
/* Performance queues are transient: one FIFO per song, never serialized. */
static struct {
    uint8_t note[KO_QUEUE_CAP],vel[KO_QUEUE_CAP];
    volatile uint8_t on,count,head,active;
    uint8_t voice,current,selected;
    uint32_t age,generation;
} ko_queue[1+FELUCCA_KO_DUAL];
/* Scratch decks are transient and deliberately excluded from bank/project data. */
static struct {
    volatile uint8_t on, motor;
    uint8_t record, sensitivity, controls;
    int16_t rate, cents; /* signed percent and fine motor tuning */
    uint32_t tuning; /* Q16 ratio, calculated outside the audio IRQ */
    uint16_t brake_ms, release_ms;
    int32_t velocity, ramp_target, slew;
    volatile uint8_t level; /* 0..16 crossfader, independent of platter motion */
    int32_t gain;
    uint32_t cue;
    volatile int32_t jog;
    volatile uint32_t touched;
    uint32_t generation;
} ko_scratch[1+FELUCCA_KO_DUAL];
/* Cue positions belong to the current audio/bounds, not a running voice. */
static struct {uint32_t pos[KO_CHOPS],a[KO_CHOPS],b[KO_CHOPS],generation,valid;} ko_cues[1+FELUCCA_KO_DUAL] __attribute__((section(".pool")));
static void ko_scratch_stop(track_t *t) {
#if !FELUCCA_KO_SCRATCH
    (void)t;
#else

    uint32_t id=FELUCCA_KO_DUAL && t==trk+2;
    ko_scratch[id].on=ko_scratch[id].motor=0;ko_scratch[id].jog=0;
    for(uint32_t i=0;i<NVOICE;i++)if((uint32_t)t->v[i].s[4]&KO_V_SCRATCH)t->v[i].active=0;

#endif
}
static int32_t ko_scratch_speed(uint32_t id) {
#if !FELUCCA_KO_SCRATCH
    (void)id;return 0;
#else
    return ko_scratch[id].touched ? ko_scratch[id].jog : ko_scratch[id].motor?(int32_t)ko_scratch[id].rate*(int32_t)ko_scratch[id].tuning/100:0;
#endif
}
static uint8_t ko_queue_firing;
static volatile uint8_t ko_queue_full;

/* Pad settings are bound to the kit CRC in a separate optional metadata record. */
typedef struct { int8_t pitch;uint8_t level,decay,choke; } ko_pad_params_t;
static ko_pad_params_t ko_kit_params[16];
#define KO_PAD_LOOP 128u /* a pad's decay: the sample repeats while its key or step is held */
static uint8_t ko_pad_loop[NVOICE];
static uint8_t ko_kit_pad;
static uint32_t ko_kit_drop[NVOICE];
static void ko_kit_defaults(void) {memset(ko_kit_params,0,sizeof ko_kit_params);for(uint32_t i=0;i<16;i++)ko_kit_params[i].level=127;}

/* Small optional performance preferences, bound to the corresponding audio CRC. */
static uint8_t ko_quantize[SAMPLER_PARTS],ko_choke[1+FELUCCA_KO_DUAL];
static uint16_t ko_env_gain[1+FELUCCA_KO_DUAL][NVOICE],ko_env_flags[1+FELUCCA_KO_DUAL][NVOICE];
static uint16_t ko_env_attack[1+FELUCCA_KO_DUAL][NVOICE],ko_env_release[1+FELUCCA_KO_DUAL][NVOICE];

/* One alternate layout per song shares the encoded audio and decoder index. */
static ko_table_t ko_alternate[1+FELUCCA_KO_DUAL];
static uint8_t ko_layout[1+FELUCCA_KO_DUAL],ko_roll_enabled,ko_roll_div=2;
static int8_t ko_kit_transpose[NVOICE];
static uint16_t ko_voice_fine[1+FELUCCA_KO_DUAL][NVOICE] __attribute__((section(".pool")));
static uint16_t ko_voice_gain[1+FELUCCA_KO_DUAL][NVOICE] __attribute__((section(".pool")));
static int8_t ko_voice_transpose[1+FELUCCA_KO_DUAL][NVOICE];
static int8_t ko_voice_pan[1+FELUCCA_KO_DUAL][NVOICE];

/* Tempo sync uses a captured loop length; chopping never changes the reference. */
typedef struct { uint32_t samples; uint8_t beats,on,whole,rsv; } ko_sync_t;
static ko_sync_t ko_sync[1+FELUCCA_KO_DUAL];
static uint32_t ko_sync_step(uint32_t base,uint32_t native,uint32_t samples,uint32_t beats,uint32_t bpm) {
    if(!native || !samples || !beats)return base;
    uint32_t hz=(samples*bpm+30u*beats)/(60u*beats);
    /* Bound decoder work to half/double speed; pitch controls remain additive. */
    hz=hz<native/2?native/2:hz>native*2?native*2:hz;
    uint32_t ratio=((hz/native)<<16)+((hz%native)<<16)/native;
    return (uint32_t)(((uint64_t)base*ratio)>>16);
}

#if FELUCCA_USB_SAMPLE
/* State in the pool: leave interrupt-side RAM headroom intact. */
static struct {
 uint32_t state,error,start,capacity,written,fill,samples,ui_second,trim_a,trim_b,limit;
 int32_t predictor,index;
 volatile uint32_t preview;int32_t preview_pred,preview_index;
 uint16_t level;uint8_t clipped;
 uint8_t half,target,triggered,pad,slow,phase;int16_t past[2];uint8_t page[256];int8_t wave[1024];
} ko_usb __attribute__((section(".pool")));
static struct {uint8_t threshold,seconds,bars,reclaim,monitor,slow;} ko_rec_options __attribute__((section(".pool")));
static void ko_usb_option(uint32_t k,int32_t delta);
static uint32_t ko_usb_slow(void),ko_usb_seconds(uint32_t samples),ko_usb_ms(uint32_t samples);
static uint32_t ko_usb_remaining(void);
static void ko_usb_audio(uint32_t n);
static void ko_usb_meter(void);
static void ko_usb_audition(void);
static void ko_usb_trim_turn(uint32_t k,int32_t delta);
static void ko_usb_start(void),ko_usb_stop(void),ko_usb_save(void),ko_usb_discard(void),ko_usb_poll(void);
#endif

#if FELUCCA_KO_MAINT
typedef struct {uint32_t magic,song_crc,slot;ko_table_t table;uint32_t crc;} ko_keep_record_t;
#define KO_KEEP_OFFSET 2048u
#define KO_KEEP_MAGIC 0x3150434bu
_Static_assert(KO_KEEP_OFFSET+sizeof(ko_keep_record_t)<=3840,"collection fallback fits header");
static ko_table_t ko_keep_table __attribute__((section(".pool")));
static uint32_t ko_keep_crc[2] __attribute__((section(".pool")));
static uint32_t ko_keep_mask[2] __attribute__((section(".pool")));
static uint8_t ko_keep_target __attribute__((section(".pool")));
static uint8_t ko_keep_pending __attribute__((section(".pool")));
static uint8_t ko_keep_confirm __attribute__((section(".pool")));
static int ko_keep_apply(void);
static int ko_reclaim_commit(const uint8_t *header,uint32_t used);
static int ko_reclaim_boot(void),ko_reclaim_locked(void),ko_reclaim(void);
static uint8_t ko_reclaim_byte(uint32_t off);
#endif
