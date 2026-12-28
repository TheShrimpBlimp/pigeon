/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* SLICE: a sample slicer, played from the keys and the sequencer. Felucca's own design.
 *
 * Material (SRC): the built-in BREAK (tools/gen_samples.py: one bar of 16ths at 120 BPM arranged
 * from Felucca's generated drums, stored after the SAMPLE sets), a user slot USR1..3 (the same
 * slots as SAMPLE's, eng_sample.c), whose zones are played one after the other as one recording
 * (a zone that shares its data with an earlier one is skipped), or PIANO (SRC 4, since 1.0.4: one
 * note, the SAMPLE engine's PIANO zone of middle C, played from its data in SMP_DATA: no copy).
 * A source with no material (an empty or invalid slot; PIANO in a build without the CC0 samples)
 * stays silent; the UI reports the missing source (ui_input.c sample_notice).
 *
 * Slices (DIV): 4 / 8 / 16 / 32 equal ones, AUTO: one per onset, or MAN: set by hand on the EDIT family's SLICES
 * page (ui_slice.c) for a user slot (BREAK and PIANO: MAN plays AUTO). IMA ADPCM can only be entered
 * at a known decoder state, so each source keeps a table (slc_src_t): the states at the 128 grid
 * points k * len / 128 (every equal slice starts on one, and they are the reverse checkpoints) and
 * up to 32 AUTO starts with their states. BREAK's and PIANO's tables are written at build time (BREAK's
 * hits are its AUTO slices; PIANO has one, the attack); a user slot's is computed by slc_scan when the slot becomes valid
 * (smp_user_scan: boot, upload end; main loop, never the audio ISR): two decoding passes; per hop
 * of 32 samples the peak of the first difference (hats, snares, clicks stand out, a kick's tail
 * does not) and the plain peak (low hits); an onset is a hop where either rises 1.75x over its
 * follower (~23 ms / ~93 ms, so a low tone's cycles are no rises), above 1/12 (1/8) of its
 * largest value, at least 50 ms after the last one; the slice starts one hop before the hop that
 * rose (1.5..3 ms of pre-roll, never after the hit). RAM: 3 x 972 B of tables, 3 KiB of reverse
 * windows; a full 7 s slot scans in ~0.3 M decoder steps.
 *
 * Playing: note n plays slice (n - 60 - ROOT + START) mod the slice count (the keys: the lowest
 * key is slice 0, seq.c kb_map). Slices play at the source rate times PITCH (varispeed: faster is
 * higher). MODE: ONE plays the slice to its end (a note-off does not stop it), GATE until the
 * note-off (then the ADSR release) or the slice end, LOOP repeats the slice while the note is held.
 * REV plays a slice backwards: windows of 64 samples are decoded forwards from the nearest
 * checkpoint (grid point or the slice start) into the voice's own buffer and read from the top
 * down; it costs about (len / 128) / 128 extra decodes per source sample (BREAK: ~3; a full
 * 7 s user slot: ~10). DECAY: an exponential fade per slice (127 = none). TONE: a gentle low-pass
 * (SAMPLE's CUT). The last ~1.5 ms of a slice fade out (no click at the cut), a new slice fades in
 * over one block (0.7 ms).
 * Voice state: ph[0] position (reverse: position + 1), ph[1] fraction Q16, ph[2] slice end (reverse:
 * its start), s[0] predictor (reverse: window start), s[1] step index, s[2] / s[3] previous / current
 * sample, s[4] source | segment << 3 | reverse << 7 | slice << 8 | DIV << 16, s[5] DECAY level Q15, s[6] 0 to prime, 1 playing, 3 fading out, 2 ended, s[7] low-pass. */
#define SLC_GRID 128u                /* grid points: decoder states at k * len / SLC_GRID */
#define SLC_GRID_LOG2 7
#define SLC_AUTO 32u                 /* AUTO slices at most */
#define SLC_SEGS 16u                 /* zones of a user slot */
#define SLC_RB 64u                   /* reverse: samples decoded per window */
#define SLC_BASE 60                  /* note of slice 0 (+ the track's ROOT) */
#define SLC_HOP 32u                  /* AUTO detector: samples per hop */

typedef struct {
    uint32_t off, at, n;             /* data (SMP_DATA index), material position of its first sample, samples */
} slc_seg_t;
typedef struct {
    uint32_t len, rate, nseg, nauto; /* material samples (0 = none), rate (as smp_zone_t), segments, AUTO slices */
    slc_seg_t seg[SLC_SEGS];
    uint32_t grid[SLC_GRID];         /* decoder state before sample k * len / SLC_GRID: */
                                     /* (uint16_t)predictor | step index << 16 | segment << 24 */
    uint32_t apos[SLC_AUTO], ast[SLC_AUTO];   /* AUTO slice starts (apos[0] = 0) and their states */
} slc_src_t;

static const slc_src_t SLC_BREAK = SLC_BREAK_INIT;
static const slc_src_t SLC_PIANO = SLC_PIANO_INIT;
static slc_src_t slc_usr[SMP_USER_SLOTS];
#if FELUCCA_KO_STORAGE
#include "ko_pcm.c"
#endif
typedef int16_t slc_rbuf_t[NVOICE][SLC_RB];           /* reverse windows, one per part voice (the part's eng_mem) */
ENG_MEM_FITS("SLICE", sizeof(slc_rbuf_t));
/* append-only: stored sounds keep their SRC numbers (1.0.4 added PIANO) */
static const char *const N_SLC_SRC[] = {"BREAK", "USR1", "USR2", "USR3", "PIANO"};
#define SLC_SRC_PIANO 4u
#define SLC_NSRC 5
static const char *const N_SLC_DIV[] = {"4", "8", "16", "32", "AUTO", "MAN"};
static const char *const N_SLC_MODE[] = {"ONE", "GATE", "LOOP"};
static const char *const N_SLC_REV[] = {"OFF", "ON"};
enum { SLC_ONE, SLC_GATE, SLC_LOOP };
#define SLC_DIV_AUTO 4u
#define SLC_DIV_MAN 5u               /* the slice starts set by hand (the SLICES page); none yet: the AUTO ones */
#define SLC_MIN 64u                  /* MAN: the shortest slice (samples) */

/* MAN slices (based on hugelton/Felucca#27 by andreahaku): per user slot, in RAM; slice_store.c keeps them in flash
 * with the sample. Two copies: the audio side reads slc_man[k][slc_man_cur[k]], the SLICES page (main loop) changes
 * the other one and then flips slc_man_cur (one byte), so a note-on never sees a half-edited table. n = 0: none */
typedef struct {
    uint32_t n;                      /* slices, 0 = none */
    uint32_t end;                    /* where the last slice ends (0 = the material's end) */
    uint32_t pos[SLC_AUTO], st[SLC_AUTO];     /* slice starts and their decoder states (as ast) */
} slc_man_t;
/* Preserve legacy slice migration and lock-free table publication. Main-loop
 * edits and audio reads can also use pool RAM; no need for scarce main RAM. */
static slc_man_t slc_man[SMP_USER_SLOTS][2]
#if FELUCCA_SAMPLER_ONLY
    __attribute__((section(".pool")))
#endif
    ;
static volatile uint8_t slc_man_cur[SMP_USER_SLOTS];
static void (*slc_man_load)(uint32_t k);        /* slice_store.c: a slot was read (smp_user_scan): its stored slices */
static uint8_t slc_man_save;                     /* bit k: slot k's slices changed, to flash (slice_store.c) */

/* the SRC of a part's sound (0..4: a stored value out of range reads as the nearest) */
static uint32_t slc_src_of(const int16_t *p) { return (uint32_t)clamp(p[P_E0], 0, SLC_NSRC - 1); }
/* source 0 = BREAK, 1..3 = USR1..3, 4 = PIANO; 0 = no material (an empty or erased slot, no PIANO in the build) */
static const slc_src_t *slc_get(uint32_t src)
{
    if (!src)
        return SLC_BREAK.len ? &SLC_BREAK : 0;
    if (src == SLC_SRC_PIANO)
        return SLC_PIANO.len ? &SLC_PIANO : 0;
    src--;
    return src < SMP_USER_SLOTS && usr_nz[src] && slc_usr[src].len ? &slc_usr[src] : 0;
}

/* ---- the ADPCM decoder over the material (segments one after the other, each from 0 / 0) */
typedef struct {
    int32_t pred, idx;
    uint32_t pos, seg;
} slc_dec_t;
static inline void slc_dec_at(slc_dec_t *d, uint32_t pos, uint32_t st)
{
    d->pos = pos;
    d->pred = (int16_t)(st & 0xFFFFu);
    d->idx = (int32_t)((st >> 16) & 127u);
    d->seg = st >> 24;
}
static inline uint32_t slc_dec_st(const slc_dec_t *d)
{
    return (uint32_t)(uint16_t)d->pred | (uint32_t)d->idx << 16 | d->seg << 24;
}
/* the sample at d->pos (< len), then the next position */
static inline int32_t slc_dec_next(const slc_src_t *s, slc_dec_t *d)
{
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s)) return ko_pcm_next(d->pos++,d->seg);
#endif
    const slc_seg_t *g = &s->seg[d->seg];
    uint32_t rel = d->pos - g->at, b, code;
    int32_t step, vd;
    if (rel >= g->n && d->seg + 1u < s->nseg) {         /* into the next zone: its data starts from 0 / 0 */
        d->seg++;
        g++;
        rel = d->pos - g->at;
        d->pred = 0;
        d->idx = 0;
    }
    b = smp_byte(g->off + (rel >> 1));
    code = (rel & 1u) ? (b >> 4) : (b & 15u);
    step = IMA_STEP[d->idx];
    vd = step >> 3;
    if (code & 4u)
        vd += step;
    if (code & 2u)
        vd += step >> 1;
    if (code & 1u)
        vd += step >> 2;
    d->pred = clamp(d->pred + ((code & 8u) ? -vd : vd), -32768, 32767);
    d->idx = clamp(d->idx + IMA_IDX[code & 7u], 0, 88);
    d->pos++;
    return d->pred;
}

static inline uint32_t slc_gpos(const slc_src_t *s, uint32_t k) { return (k * s->len) >> SLC_GRID_LOG2; }
/* the user slot of s (0..2), SMP_USER_SLOTS for BREAK / PIANO; its MAN slices in use, 0 = none (BREAK, PIANO: none) */
static uint32_t slc_slot_of(const slc_src_t *s)
{
    return s >= slc_usr && s < slc_usr + SMP_USER_SLOTS ? (uint32_t)(s - slc_usr) : SMP_USER_SLOTS;
}
static const slc_man_t *slc_man_of(const slc_src_t *s)
{
    uint32_t k = slc_slot_of(s);
    const slc_man_t *m;
    if (k >= SMP_USER_SLOTS)
        return 0;
    m = &slc_man[k][slc_man_cur[k] & 1u];
    return m->n ? m : 0;
}
static uint32_t slc_man_end(const slc_src_t *s, const slc_man_t *m) { return m->end && m->end < s->len ? m->end : s->len; }
static uint32_t slc_count(const slc_src_t *s, uint32_t div)
{
#if FELUCCA_KO
    ko_state_t *ks=&ko_states[FELUCCA_KO_DUAL && s==&slc_usr[2]];
    if (ko_states[0].on && (s==&slc_usr[0] || (FELUCCA_KO_DUAL && s==&slc_usr[2])) && div==SLC_DIV_MAN && ks->table[ks->current].n)
        return ks->table[ks->current].n;
#endif
    const slc_man_t *m = div == SLC_DIV_MAN ? slc_man_of(s) : 0;
    return div < SLC_DIV_AUTO ? 4u << div : m ? m->n : s->nauto;
}
/* the slice a note plays (n slices): note - C4 - ROOT + START, mod n */
static uint32_t slc_note_slice(const int16_t *p, uint32_t note, uint32_t n)
{
    int32_t j = ((int32_t)note - SLC_BASE - p[P_ROOT] + p[P_E2]) % (int32_t)n;
    return (uint32_t)(j < 0 ? j + (int32_t)n : j);
}

/* slice j of DIV div: [*a, *b), *st the state at *a */
static void slc_bounds(const slc_src_t *s, uint32_t div, uint32_t j, uint32_t *a, uint32_t *b, uint32_t *st)
{
#if FELUCCA_KO
    ko_state_t *ks=&ko_states[FELUCCA_KO_DUAL && s==&slc_usr[2]];
    const ko_table_t *kt = &ks->table[ks->current];
    if (ko_states[0].on && (s == &slc_usr[0] || (FELUCCA_KO_DUAL && s==&slc_usr[2])) && div == SLC_DIV_MAN && j < kt->n) {
        *a = kt->chop[j].a; *b = kt->chop[j].b; *st = kt->chop[j].st;
        return;
    }
#endif
    const slc_man_t *m = div == SLC_DIV_MAN ? slc_man_of(s) : 0;
    if (div < SLC_DIV_AUTO) {
        uint32_t w = SLC_GRID >> (2u + div);
        *a = slc_gpos(s, j * w);
        *b = slc_gpos(s, (j + 1u) * w);
        *st = s->grid[j * w];
    } else if (m) {
        j = j < m->n ? j : m->n - 1u;
        *a = m->pos[j];
        *b = j + 1u < m->n ? m->pos[j + 1u] : slc_man_end(s, m);
        *st = m->st[j];
    } else {
        j = j < s->nauto ? j : s->nauto - 1u;
        *a = s->apos[j];
        *b = j + 1u < s->nauto ? s->apos[j + 1u] : s->len;
        *st = s->ast[j];
    }
}
static void slc_bounds_v(const slc_src_t *s, const voice_t *v, uint32_t *a, uint32_t *b, uint32_t *st)
{
    uint32_t pk = (uint32_t)v->s[4];
    slc_bounds(s, (pk >> 16) & 7u, (pk >> 8) & 63u, a, b, st);
}

/* ---- the slice table of a user slot (main loop) */
/* the grid states and the AUTO slices of s (len samples; s->len stays 0 meanwhile): see the top */
static void slc_scan(slc_src_t *s, uint32_t len)
{
    slc_dec_t d;
    uint32_t pos = 0, k = 0, gap = ((s->rate >> 4) * 44100u >> 12) / 20u, last = 0, h0 = 0, st0 = 0;
    int32_t prev = 0, pkd = 0, pkr = 0, envd = 0, envr = 0, thd, thr;
    slc_dec_at(&d, 0, 0);
    while (pos++ < len) {                               /* pass 1: the largest step and sample */
        int32_t x = slc_dec_next(s, &d), a = x - prev;
        a = a < 0 ? -a : a;
        pkd = a > pkd ? a : pkd;
        a = x < 0 ? -x : x;
        pkr = a > pkr ? a : pkr;
        prev = x;
    }
    thd = pkd / 12;
    thr = pkr / 8;
    s->nauto = 1;
    s->apos[0] = 0;
    s->ast[0] = 0;
    slc_dec_at(&d, 0, 0);
    prev = 0;
    for (pos = 0; pos < len;) {                         /* pass 2: grid states, onsets */
        uint32_t hs = pos, hst = slc_dec_st(&d), e = len - pos > SLC_HOP ? pos + SLC_HOP : len;
        int32_t hd = 0, hr = 0;
        for (; pos < e; pos++) {
            int32_t x, a;
            while (k < SLC_GRID && ((k * len) >> SLC_GRID_LOG2) == pos)
                s->grid[k++] = slc_dec_st(&d);
            x = slc_dec_next(s, &d);
            a = x - prev;
            a = a < 0 ? -a : a;
            hd = a > hd ? a : hd;
            a = x < 0 ? -x : x;
            hr = a > hr ? a : hr;
            prev = x;
        }
        /* a rise of the high-passed peak (hats, snares, clicks) or of the peak (low hits: a slow
         * follower, so a low tone's cycles do not look like rises) */
        if (hs && ((hd > thd && hd * 4 > envd * 7) || (hr > thr && hr * 4 > envr * 7)) && h0 >= last + gap &&
            s->nauto < SLC_AUTO) {
            s->apos[s->nauto] = h0;                     /* from the hop before: pre-roll */
            s->ast[s->nauto++] = st0;
            last = h0;
        }
        envd = hd > envd ? hd : envd - envd / 16;
        envr = hr > envr ? hr : envr - envr / 64;
        h0 = hs;
        st0 = hst;
    }
}

/* smp_user_scan (eng_sample.c): valid 0 = the slot changes (SLICE voices on it stop), 1 = it is valid.
 * The material is at most what the slot can hold (SLC_USR_MAX samples): zones over different (overlapping) data
 * past that are left out, so a crafted header cannot make the scan (at boot too) run long */
#define SLC_USR_MAX (2u * (SMP_USER_SIZE - SMP_USER_DATA))
static void slc_user_scan_one(uint32_t k, int valid)
{
    slc_src_t *s = &slc_usr[k];
    uint32_t i, j, at = 0;
    s->len = 0;
    RING_PUBLISH();
    slc_man[k][0].n = slc_man[k][1].n = 0;          /* new material: its MAN slices are gone (slc_man_load: the stored) */
    if (!valid)
        return;
#if FELUCCA_KO_STORAGE
    if (ko_bank_active && (!k || (FELUCCA_KO_DUAL && k==2 && ko_bank.version==3))) {
        const ko_bank_hdr_t *bank=k==2 ? &ko_bank_second : &ko_bank;
        ko_pcm_reset();
        s->rate = usr_zone[k][0].rate;
        s->nseg = 1; s->seg[0] = (slc_seg_t){usr_zone[k][0].off,0,bank->samples};
        if (bank->codec == KO_CODEC_IMA) slc_scan(s,bank->samples);
        else {
            memset(s->grid,0,sizeof s->grid); memset(s->ast,0,sizeof s->ast);
            s->nauto = bank->auto_n; memcpy(s->apos,bank->apos,sizeof s->apos);
        }
        RING_PUBLISH(); s->len = bank->samples;
        if (slc_man_load) slc_man_load(k);
        return;
    }
#endif
    s->nseg = 0;
    for (i = 0; i < usr_nz[k] && i < SLC_SEGS; i++) {
        const smp_zone_t *z = &usr_zone[k][i];
        for (j = 0; j < i && usr_zone[k][j].off != z->off; j++)
            ;
        if (j < i || !z->n)
            continue;                                   /* the same data under another key range: once */
        if (z->n > SLC_USR_MAX - at)
            break;
        s->seg[s->nseg].off = z->off;
        s->seg[s->nseg].at = at;
        s->seg[s->nseg++].n = z->n;
        at += z->n;
    }
#if FELUCCA_KO
    if (!k && smp_ko_pair_requested()) {
        if (!smp_ko_pair_valid()) return;
        const smp_zone_t *z = &usr_zone[2][0];
        s->seg[s->nseg++] = (slc_seg_t){z->off, at, z->n};
        at += z->n;
    }
#endif
    if (!s->nseg)
        return;
    s->rate = usr_zone[k][0].rate;
    slc_scan(s, at);
    RING_PUBLISH();
    s->len = at;
    if (slc_man_load)
        slc_man_load(k);
}

/* A second-half upload/invalidation must refresh the song too, including at boot. */
static void slc_user_scan(uint32_t k, int valid)
{
    slc_user_scan_one(k, valid);
#if FELUCCA_KO
    if (k == 2u && smp_ko_pair_requested())
        slc_user_scan_one(0, usr_nz[0] != 0);
#endif
}

/* ---- MAN: editing (main loop, the SLICES page; based on hugelton/Felucca#27 by andreahaku). Begin with
 * slc_man_begin, change the copy it returns with move / split / join, then slc_man_commit puts it in use. */
/* the decoder state before sample pos: decoded from the grid point at or below it */
static uint32_t slc_state_at(const slc_src_t *s, uint32_t pos)
{
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s)) return 0;
#endif
    slc_dec_t d;
    uint32_t k = (pos << SLC_GRID_LOG2) / s->len;            /* (pos < 2^18: a slot holds < 200 K samples) */
    k = k < SLC_GRID ? k : SLC_GRID - 1u;
    while (k && slc_gpos(s, k) > pos)
        k--;
    while (k + 1u < SLC_GRID && slc_gpos(s, k + 1u) <= pos)
        k++;
    slc_dec_at(&d, slc_gpos(s, k), s->grid[k]);
    while (d.pos < pos)
        slc_dec_next(s, &d);
    return slc_dec_st(&d);
}

/* the copy to edit for user slot k: the MAN slices in use, or the AUTO ones when there are none (those that keep
 * SLC_MIN apart and from the end); 0 = no material in the slot */
static slc_man_t *slc_man_begin(uint32_t k)
{
    const slc_src_t *s = k < SMP_USER_SLOTS ? slc_get(k + 1u) : 0;
    const slc_man_t *cur;
    slc_man_t *m;
    uint32_t i;
    if (!s)
        return 0;
    cur = &slc_man[k][slc_man_cur[k] & 1u];
    m = &slc_man[k][(slc_man_cur[k] & 1u) ^ 1u];
    if (cur->n) {
        *m = *cur;
        return m;
    }
    m->n = 0;
    m->end = 0;
    for (i = 0; i < s->nauto; i++)
        if (s->apos[i] < s->len && s->len - s->apos[i] >= SLC_MIN &&
            (!m->n || s->apos[i] - m->pos[m->n - 1u] >= SLC_MIN)) {
            m->pos[m->n] = s->apos[i];
            m->st[m->n++] = s->ast[i];
        }
    return m;
}
static void slc_man_commit(uint32_t k)
{
    RING_PUBLISH();
    slc_man_cur[k] ^= 1u;
}

/* move the start of slice j by d samples (slice 0's start trims the material's head); keeps SLC_MIN to both
 * neighbours. Returns the new start. */
static uint32_t slc_man_move(const slc_src_t *s, slc_man_t *m, uint32_t j, int32_t d)
{
    int32_t lo, hi, p;
    if (j >= m->n)
        return 0u;
    lo = j ? (int32_t)(m->pos[j - 1u] + SLC_MIN) : 0;
    hi = (int32_t)(j + 1u < m->n ? m->pos[j + 1u] : slc_man_end(s, m)) - (int32_t)SLC_MIN;
    if (hi < lo)                                    /* no room (a very short slice pair): it stays */
        return m->pos[j];
    p = clamp((int32_t)m->pos[j] + d, lo, hi);
    if (p != (int32_t)m->pos[j]) {
        m->pos[j] = (uint32_t)p;
        m->st[j] = slc_state_at(s, (uint32_t)p);
    }
    return m->pos[j];
}

/* move the end of all slices (the last slice's end: a tail trim) by d samples, at most the material's end */
static uint32_t slc_man_move_end(const slc_src_t *s, slc_man_t *m, int32_t d)
{
    if (!m->n)
        return 0u;
    if (m->pos[m->n - 1u] + SLC_MIN <= s->len)       /* (else no room: the end stays) */
        m->end = (uint32_t)clamp((int32_t)slc_man_end(s, m) + d, (int32_t)(m->pos[m->n - 1u] + SLC_MIN), (int32_t)s->len);
    return slc_man_end(s, m);
}

/* split slice j in two at its middle; returns the new slice (j + 1), or j if it cannot (32 slices, too short) */
static uint32_t slc_man_split(const slc_src_t *s, slc_man_t *m, uint32_t j)
{
    uint32_t a, b, i;
    if (j >= m->n || m->n >= SLC_AUTO)
        return j;
    a = m->pos[j];
    b = j + 1u < m->n ? m->pos[j + 1u] : slc_man_end(s, m);
    if (b - a < 2u * SLC_MIN)
        return j;
    for (i = m->n; i > j + 1u; i--) {
        m->pos[i] = m->pos[i - 1u];
        m->st[i] = m->st[i - 1u];
    }
    m->pos[j + 1u] = a + (b - a) / 2u;
    m->st[j + 1u] = slc_state_at(s, m->pos[j + 1u]);
    m->n++;
    return j + 1u;
}

/* join slice j (1 .. n - 1) to the one before (its start goes); returns that one */
static uint32_t slc_man_join(slc_man_t *m, uint32_t j)
{
    uint32_t i;
    if (!j || j >= m->n)
        return j < m->n ? j : 0u;
    for (i = j; i + 1u < m->n; i++) {
        m->pos[i] = m->pos[i + 1u];
        m->st[i] = m->st[i + 1u];
    }
    m->n--;
    return j - 1u;
}

/* put stored slices in use for user slot k (n starts pos[], end; 0 = the material's end); 0 = done, -1 = they do
 * not fit its material (nothing changes). Junk is refused: no sums that can wrap */
static int slc_man_restore(uint32_t k, uint32_t n, uint32_t end, const uint32_t *pos)
{
    const slc_src_t *s = k < SMP_USER_SLOTS ? slc_get(k + 1u) : 0;
    slc_man_t *m;
    uint32_t i, e;
    if (!s || !n || n > SLC_AUTO || end > s->len)
        return -1;
    e = end ? end : s->len;
    for (i = 0; i < n; i++)
        if (pos[i] >= e || e - pos[i] < SLC_MIN || (i && pos[i] < pos[i - 1u]) || (i && pos[i] - pos[i - 1u] < SLC_MIN))
            return -1;
    m = slc_man_begin(k);
    m->n = n;
    m->end = end;
    for (i = 0; i < n; i++) {
        m->pos[i] = pos[i];
        m->st[i] = slc_state_at(s, pos[i]);
    }
    slc_man_commit(k);
    return 0;
}

/* ---- voices */
static int16_t *slc_rb(track_t *t, voice_t *v)
{
    uint32_t p = (uint32_t)(t - trk), i = (uint32_t)(v - t->v);
    return p < ENG_MEM_PARTS && ENG_MEM(p) && i < NVOICE ? (*(slc_rbuf_t *)ENG_MEM(p))[i] : 0;
}

static void slice_note_on(track_t *t, voice_t *v)
{
#if FELUCCA_SAMPLER_ONLY
    if(t==trk+1 || t>=trk+SAMPLER_PARTS){v->active=0;return;}
#endif
    const int16_t *p = t->p;
    uint32_t src = slc_src_of(p), div = (uint32_t)clamp(p[P_E1], 0, SLC_DIV_MAN), rev = p[P_E5] != 0;
    uint32_t a, b, st, j;
    const slc_src_t *s = slc_get(src);
#if FELUCCA_KO_STORAGE
    if (s && ko_compressed(s)) {
        if (!ko_song(t)) { v->active = 0; return; }
        rev = 0; /* PIGEON sets per-chop direction below. */
        uint32_t vi = (uint32_t)(v-t->v)+(FELUCCA_KO_DUAL && t==trk+2 ? NVOICE : 0);
        ko_pcm[vi].epoch++;
        ko_pcm[vi].want = ~0u;
    }
#endif
    v->ph[1] = 0;
    v->s[2] = v->s[3] = 0;
    v->s[5] = 32767;
    v->s[6] = 2;
    v->s[7] = 0;
    v->env_out = 0;                                     /* a new slice fades in over one block */
    if (!s) { v->active = 0; return; }
    j = slc_note_slice(p, v->note, slc_count(s, div));
    slc_bounds(s, div, j, &a, &b, &st);
#if FELUCCA_KO
    if(ko_song(t) && ko_tail_preview!=1)rev=ko_track_state(t)->table[ko_track_state(t)->current].chop[j].reverse;
    /* Only the first pass starts here; render-loop bounds remain [a,b). */
    if(ko_song(t) && ko_tail_preview!=1 && (!FELUCCA_KO_SCRATCH || !ko_scratch[FELUCCA_KO_DUAL && t==trk+2].on)) {
        const ko_state_t *ks=ko_track_state(t);
        const ko_chop_t *c=&ks->table[ks->current].chop[j];
        if(c->play){if(rev)b=ko_play_pos(c)+1u;else {a=ko_play_pos(c);st=c->play_st;}}
    }
#endif
    if (b <= a || (rev && !slc_rb(t, v)
#if FELUCCA_KO_STORAGE
        && !ko_compressed(s)
#endif
    ))
        return;
#if FELUCCA_KO
    if (ko_tail_preview==1 && ko_song(t)) {
        uint32_t tail = ((s->rate * 44100u + 32768u) >> 16) * 2u;
        if (b - a > tail) {
            uint32_t target = b - tail;
#if FELUCCA_KO_STORAGE
            if (ko_compressed(s)) { a = target; st = 0; }
            else
#endif
            {
                /* Use an exact ADPCM checkpoint: no long decode in the audio ISR. */
                uint32_t k = 0;
                while (k + 1u < SLC_GRID && slc_gpos(s, k) < target) k++;
                if (slc_gpos(s, k) >= a && slc_gpos(s, k) < b) {
                    a = slc_gpos(s, k); st = s->grid[k];
                }
            }
        }
    }
#endif
    v->s[4] = (int32_t)(src | (st >> 24) << 3 | rev << 7 | j << 8 | div << 16);
#if FELUCCA_KO
    if (ko_song(t)) {
        ko_state_t *ks=ko_track_state(t);
        const ko_chop_t *c = &ks->table[ks->current].chop[j];
        uint32_t id=FELUCCA_KO_DUAL && t==trk+2,vi=(uint32_t)(v-t->v);
        uint32_t attack=((c->rsv>>KO_ATTACK_SHIFT)&31u)*5u,release=((c->rsv>>KO_RELEASE_SHIFT)&31u)*10u;
        int32_t fine=c->cents*16,q=fine/100,rem=fine-q*100;if(rem<0){q--;rem+=100;}
        ko_voice_fine[id][vi]=(uint16_t)(((uint64_t)(pow2_q16(q)+(pow2_q16(q+1)-pow2_q16(q))*(uint32_t)rem/100u)*32768u)/pow2_q16(0));
        ko_voice_gain[id][vi]=c->gain?c->gain==1?0:c->gain:256;
        ko_voice_pan[id][vi]=c->pan;
        if(c->xfade && ko_tail_preview!=1)v->s[4]|=KO_V_FADE;
        ko_voice_transpose[id][vi]=(int8_t)clamp(t->p[P_TRANS],-24,24);ko_env_flags[id][vi]=c->rsv;ko_env_gain[id][vi]=attack?0:32767;
        ko_env_attack[id][vi]=(uint16_t)(attack?32767u*CTL/(FS*attack/1000u):32767u);
        ko_env_release[id][vi]=(uint16_t)(release?32767u*CTL/(FS*release/1000u):0u);

        v->s[4] |= (int32_t)(KO_VOICE | (uint32_t)(c->pitch + 24) << 24 |
            (c->rsv & (KO_NO_LOOP|KO_ONE) ? KO_V_NO_LOOP : 0u) | (c->rsv & KO_LATCH ? KO_V_LATCH : 0u));
    }
#endif
#if FELUCCA_KO
    if ((ko_tail_preview || (ko_queue_firing & (1u<<(t-trk)))) && ko_song(t)) {
        uint32_t id=FELUCCA_KO_DUAL && t==trk+2, vi=(uint32_t)(v-t->v);
        if(ko_tail_preview) {
            /* Audition the loop boundary, then the full chop until note release. */
            v->s[4] &= ~(KO_V_LATCH | (ko_tail_preview==1?KO_V_NO_LOOP:0u));
            ko_env_flags[id][vi] = (ko_env_flags[id][vi] & ~(KO_LATCH | KO_ONE | (ko_tail_preview==1?KO_NO_LOOP:0u))) | KO_GATE;
            ko_env_gain[id][vi] = 32767; ko_env_attack[id][vi] = 32767;
        } else {
            v->s[4] = (v->s[4] & ~KO_V_LATCH) | KO_V_NO_LOOP;
            ko_env_flags[id][vi] = (ko_env_flags[id][vi] & ~(KO_LATCH | KO_GATE)) | KO_ONE;
        }
    }
#endif
#if FELUCCA_KO
    if(FELUCCA_KO_SCRATCH && ko_song(t) && ko_scratch[FELUCCA_KO_DUAL && t==trk+2].on) {
        uint32_t id=FELUCCA_KO_DUAL && t==trk+2,vi=(uint32_t)(v-t->v);
        uint32_t chop=((uint32_t)v->s[4]>>8)&63u;
        if(ko_cues[id].generation!=smp_user_gen){ko_cues[id].valid=0;ko_cues[id].generation=smp_user_gen;}
        ko_scratch[id].cue=a;
        if(chop<KO_CHOPS && (ko_cues[id].valid&(1u<<chop)) && ko_cues[id].a[chop]==a && ko_cues[id].b[chop]==b && ko_cues[id].pos[chop]>=a && ko_cues[id].pos[chop]<b)ko_scratch[id].cue=ko_cues[id].pos[chop];
        else if(chop<KO_CHOPS)ko_cues[id].valid&=~(1u<<chop);
        rev=0;v->s[4]=(v->s[4]&~(KO_V_NO_LOOP|KO_V_LATCH|KO_V_FADE|(1u<<7)))|KO_V_SCRATCH;
        ko_env_flags[id][vi]=KO_ONE;ko_env_gain[id][vi]=32767;
    }
#endif
    v->s[6] = 0;
    if (rev) {
        v->ph[0] = b;
        v->ph[2] = a;
        v->s[0] = 0x7FFFFFFF;                           /* no window yet */
    } else {
        v->ph[0] = a;
        v->ph[2] = b;
        v->s[0] = (int16_t)(st & 0xFFFFu);
        v->s[1] = (int32_t)((st >> 16) & 127u);
    }
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s)) {
        uint32_t vi = (uint32_t)(v-t->v)+(FELUCCA_KO_DUAL && t==trk+2 ? NVOICE : 0);
        v->s[4] = (v->s[4] & ~(15u<<3)) | (vi<<3);
        ko_pcm[vi].want = ((rev?b-1u:a)+ko_pcm_bank(vi)->skip)/KO_PCM_N;
        ko_diag_attack_tick[vi]=KO_DIAG_NOW();
    }
#endif
}

/* the reverse window [ws, ws + n): decoded from the nearest checkpoint at or below ws (a grid point,
 * or a = the slice start with its state sa) */
static void slc_fill(const slc_src_t *s, int16_t *rb, uint32_t ws, uint32_t n, uint32_t a, uint32_t sa)
{
    slc_dec_t d;
    uint32_t k = (ws << SLC_GRID_LOG2) / s->len, i;
    while (k + 1u < SLC_GRID && slc_gpos(s, k + 1u) <= ws)
        k++;
    if (a <= ws && a > slc_gpos(s, k))
        slc_dec_at(&d, a, sa);
    else
        slc_dec_at(&d, slc_gpos(s, k), s->grid[k]);
    while (d.pos < ws)
        slc_dec_next(s, &d);
    for (i = 0; i < n; i++)
        rb[i] = (int16_t)slc_dec_next(s, &d);
}

/* LOOP: back to the slice's start; its end again too (MAN: a JOIN / move meanwhile changed it). Out of line: once
 * per loop, it keeps slc_fwd inlined in slice_render */
#if FELUCCA_KO
#include "ko_blend.c"
#endif
static __attribute__((noinline)) void slc_loop_fwd(const slc_src_t *s, voice_t *v, slc_dec_t *d)
{
    uint32_t a, b, st;
    slc_bounds_v(s, v, &a, &b, &st);
#if FELUCCA_KO
    uint32_t fade=ko_blend_length(v,s);
    if(fade){uint32_t id=ko_blend_id(v);a+=fade;st=ko_blend_data(id)[ko_blend_vi(v,id)].after;}
#endif
    slc_dec_at(d, a, st);
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s)) d->seg = ((uint32_t)v->s[4]>>3)&15u;
#endif
    v->ph[2] = b;
}
/* the next source sample into *x; 0 = the slice ended */
static inline int slc_fwd(const slc_src_t *s, voice_t *v, slc_dec_t *d, int loop, int32_t *x)
{
    if (d->pos >= v->ph[2]) {
        if (!loop)
            return 0;
        slc_loop_fwd(s, v, d);
    }
    uint32_t pos=d->pos;*x = slc_dec_next(s, d);
#if FELUCCA_KO
    if((uint32_t)v->s[4]&KO_V_FADE)*x=ko_blend_sample(s,v,pos,*x,loop);
#endif
    return 1;
}
static __attribute__((noinline)) int slc_rev(const slc_src_t *s, voice_t *v, int16_t *rb, int loop, int32_t *x)
{
    uint32_t q = v->ph[0], ws = (uint32_t)v->s[0], a, b, st;
    if (q <= v->ph[2]) {
        if (!loop)
            return 0;
        slc_bounds_v(s, v, &a, &b, &st);
        q = b;
#if FELUCCA_KO
        q-=ko_blend_length(v,s);
#endif
        v->ph[2] = a;                                   /* (MAN: a JOIN / move meanwhile changed the start too) */
    }
    q--;
#if FELUCCA_KO_STORAGE
    if(ko_compressed(s)) {*x=ko_pcm_next(q,((uint32_t)v->s[4]>>3)&15u);if((uint32_t)v->s[4]&KO_V_FADE)*x=ko_blend_sample(s,v,q,*x,loop);v->ph[0]=q;return 1;}
#endif
    if (q < ws || q >= ws + SLC_RB) {
        slc_bounds_v(s, v, &a, &b, &st);
        if (q < a)                                      /* MAN: the start moved past this voice: it ends */
            return 0;
        ws = q + 1u >= a + SLC_RB ? q + 1u - SLC_RB : a;
        slc_fill(s, rb, ws, q + 1u - ws, a, st);
        v->s[0] = (int32_t)ws;
    }
    *x = rb[q - ws];
#if FELUCCA_KO
    if((uint32_t)v->s[4]&KO_V_FADE)*x=ko_blend_sample(s,v,q,*x,loop);
#endif
    v->ph[0] = q;
    return 1;
}

#if FELUCCA_KO && FELUCCA_KO_SCRATCH
/* Two published ADPCM windows per deck. Only the cooperative main loop decodes
 * and writes PCM; the IRQ requests windows and stalls the deck on cache misses.
 * MP3 uses its existing per-voice double buffer. No full-song PCM allocation. */
#define KO_SCRATCH_N 1024u
static int16_t ko_scratch_pcm[1+FELUCCA_KO_DUAL][2][KO_SCRATCH_N] __attribute__((section(".pool")));
static struct { volatile uint32_t frame[2],want; uint32_t age, generation; uint8_t valid; } ko_scratch_cache[1+FELUCCA_KO_DUAL];
static void ko_scratch_poll(void) {
    for(uint32_t id=0;id<1u+FELUCCA_KO_DUAL;id++) {
        track_t *t=&trk[id?2:0];
        if(!ko_scratch[id].on)continue;
        if(ko_scratch[id].generation!=smp_user_gen){ko_scratch_stop(t);continue;}
        voice_t *v=0;
        for(uint32_t i=0;i<NVOICE;i++)if(t->v[i].active && ((uint32_t)t->v[i].s[4]&KO_V_SCRATCH))v=&t->v[i];
        if(!v)continue;
        const slc_src_t *src=slc_get((uint32_t)v->s[4]&7u);if(!src)continue;
#if FELUCCA_KO_STORAGE
        if(ko_compressed(src))continue;
#endif
        if(!ko_scratch_cache[id].valid || ko_scratch_cache[id].age!=v->age || ko_scratch_cache[id].generation!=smp_user_gen) {
            ko_scratch_cache[id].frame[0]=ko_scratch_cache[id].frame[1]=~0u;
            ko_scratch_cache[id].want=~0u;
            ko_scratch_cache[id].age=v->age;ko_scratch_cache[id].generation=smp_user_gen;ko_scratch_cache[id].valid=1;
        }
        uint32_t current=v->ph[0]/KO_SCRATCH_N;
        uint32_t frame=ko_scratch_cache[id].want==~0u?current:ko_scratch_cache[id].want,slot=ko_scratch_cache[id].frame[0]==current?1:0;
        if(ko_scratch_cache[id].frame[0]==frame || ko_scratch_cache[id].frame[1]==frame) {
            slot=ko_scratch_cache[id].frame[0]==frame?1:0;
            if(ko_scratch_speed(id)<0) {if(!frame)continue;frame--;}
            else frame++;
            if(ko_scratch_cache[id].frame[0]==frame || ko_scratch_cache[id].frame[1]==frame)continue;
        }
        uint32_t pos=frame*KO_SCRATCH_N;if(pos>=src->len)continue;
        ko_scratch_cache[id].frame[slot]=~0u;RING_PUBLISH();
        uint32_t age=v->age,gen=smp_user_gen;
        slc_fill(src,ko_scratch_pcm[id][slot],pos,(src->len-pos<KO_SCRATCH_N?src->len-pos:KO_SCRATCH_N),0,src->grid[0]);
        RING_PUBLISH();
        if(v->age==age && smp_user_gen==gen && ko_scratch[id].on){ko_scratch_cache[id].frame[slot]=frame;if(ko_scratch_cache[id].want==frame)ko_scratch_cache[id].want=~0u;}
        return;
    }
}
static int ko_scratch_read(const slc_src_t *s,uint32_t id,voice_t *v,uint32_t pos,int32_t *x) {
#if FELUCCA_KO_STORAGE
    if(ko_compressed(s)) {
        uint32_t vi=(uint32_t)(v-trk[id?2:0].v)+id*NVOICE;
        uint32_t frame=(pos+ko_pcm_bank(vi)->skip)/KO_PCM_N;
        ko_pcm[vi].want=frame;
        if(ko_pcm[vi].frame[0]!=frame && ko_pcm[vi].frame[1]!=frame)return 0;
        *x=ko_pcm_next(pos,vi);return 1;
    }
#endif
    if(!ko_scratch_cache[id].valid || ko_scratch_cache[id].age!=v->age || ko_scratch_cache[id].generation!=smp_user_gen)return 0;
    for(uint32_t j=0;j<2;j++)if(ko_scratch_cache[id].frame[j]==pos/KO_SCRATCH_N){*x=ko_scratch_pcm[id][j][pos%KO_SCRATCH_N];return 1;}
    ko_scratch_cache[id].want=pos/KO_SCRATCH_N;return 0;
}
static __attribute__((noinline)) void ko_scratch_render(track_t *t,voice_t *v,const slc_src_t *s,int32_t *out,uint32_t n,const vmod_t *m) {
    uint32_t id=FELUCCA_KO_DUAL && t==trk+2;
    if(!ko_scratch[id].on || ko_scratch[id].generation!=smp_user_gen){v->active=0;return;}
    uint32_t a,b,st;slc_bounds_v(s,v,&a,&b,&st);if(b<=a){v->active=0;return;}

    uint32_t pos=v->ph[0];int32_t frac=(int32_t)v->ph[1];
    if(pos<a || pos>=b)pos=a;
    v->s[6]=1;
    /* UI controls are stable during an audio block; only touch expiry changes the target. */
    int32_t target_speed=ko_scratch_speed(id),target=(int32_t)ko_scratch[id].level*32767/16;
    uint32_t touched=ko_scratch[id].touched;
    for(uint32_t i=0;i<n;i++) {
        int32_t x,y;uint32_t next=pos+1u<b?pos+1u:a;
        int ready=ko_scratch_read(s,id,v,pos,&x);
        if(!ready)x=0;
        if(!ready || !ko_scratch_read(s,id,v,next,&y))y=x;
        if(touched && !ko_scratch[id].touched){target_speed=ko_scratch_speed(id);touched=0;}
        uint32_t ms=ko_scratch[id].touched?2u:!ko_scratch[id].motor?ko_scratch[id].brake_ms:ko_scratch[id].release_ms;
        if(target_speed!=ko_scratch[id].ramp_target) {
            int32_t delta=target_speed-ko_scratch[id].velocity;
            uint32_t distance=(uint32_t)(delta<0?-delta:delta);
            ko_scratch[id].slew=ms?(int32_t)(distance/((FS/1000u)*ms)+1u):524288;
            ko_scratch[id].ramp_target=target_speed;
        }
        int32_t slew=ko_scratch[id].slew;
        ko_scratch[id].velocity+=clamp(target_speed-ko_scratch[id].velocity,-slew,slew);
        int32_t speed=ko_scratch[id].velocity;
        int32_t step=(int32_t)(((int64_t)speed*s->rate)>>16);
        int32_t sample=x+(int32_t)(((int64_t)(y-x)*frac)>>16);
        /* A stopped platter is silent, rather than a held DC voltage. */
        v->s[7]+=mulq15((speed?sample:0)-v->s[7],24000);
        ko_scratch[id].gain+=clamp(target-ko_scratch[id].gain,-256,256);
        out[i]+=voice_amp(mulq15(clamp((v->s[7]*(int32_t)ko_voice_gain[id][v-t->v])>>8,-32768,32767),ko_scratch[id].gain),m,i)<<1;
        int32_t f=frac+(ready?step:0),hop=f/65536;frac=f%65536;
        if(frac<0){frac+=65536;hop--;}
        int32_t p=(int32_t)pos+hop;
        while(p<(int32_t)a)p+=(int32_t)(b-a);
        while(p>=(int32_t)b)p-=(int32_t)(b-a);
        pos=(uint32_t)p;
        if(ko_scratch[id].touched)ko_scratch[id].touched--;
    }
    v->ph[0]=pos;v->ph[1]=(uint32_t)frac;
}
#elif FELUCCA_KO
static void ko_scratch_poll(void) {}

#endif

/* the ADSR (ONE: no release), DECAY, the fade at the slice end */
static int32_t slice_amp(track_t *t, voice_t *v, int32_t adsr)
{
    const int16_t *p = t->p;
    int ko_voice = 0;
#if FELUCCA_KO
    ko_voice = ((uint32_t)v->s[4] & KO_VOICE) != 0;
    if(ko_voice && ((uint32_t)v->s[4]&KO_V_SCRATCH) && v->stage!=4u){v->stage=2;v->env=1<<24;adsr=32767;}
    if (ko_voice && v->active && v->stage != 4u && ((uint32_t)v->s[4] & KO_V_NO_LOOP) &&
        !(ko_env_flags[FELUCCA_KO_DUAL && t==trk+2][v-t->v]&KO_GATE)) {
        v->stage = 2; v->env = 1 << 24; adsr = 32767; /* ONE: complete the chop after release */
    }
    if(ko_voice) {
        uint32_t id=FELUCCA_KO_DUAL && t==trk+2,vi=(uint32_t)(v-t->v);
        int32_t gain=ko_env_gain[id][vi];
        if(v->stage==3u && ko_env_release[id][vi]) {gain-=ko_env_release[id][vi];if(gain<=0){gain=0;v->active=0;}}
        else if(v->stage!=4u) gain=clamp(gain+ko_env_attack[id][vi],0,32767);
        ko_env_gain[id][vi]=(uint16_t)gain;adsr=mulq15(adsr,gain);

    }
#endif
    if (!ko_voice && p[P_E4] == SLC_ONE && v->stage == 3u)
        v->stage = 2;                                   /* ONE: the slice plays to its end */
    if (p[P_E6] < 127
#if FELUCCA_KO
        && !((uint32_t)v->s[4]&KO_V_SCRATCH)
#endif
    ) {
        v->s[5] -= mulq16(v->s[5], ENV_EXP[p[P_E6] & 127]);
        if (v->s[5] < 8)
            v->s[6] = 2;                                /* faded out: the voice ends */
    }
    return v->s[6] == 3 ? 0 : mulq15(adsr, v->s[5]);
}

static void slice_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
#if FELUCCA_SAMPLER_ONLY
    /* Renderers add to a shared mix: an unsupported track contributes nothing.
     * Clearing out here would erase audio already rendered by other voices. */
    if(t==trk+1 || t>=trk+SAMPLER_PARTS){v->active=0;return;}
#endif

    const int16_t *p = t->p;
    uint32_t pk = (uint32_t)v->s[4], i, frac = v->ph[1], rev = (pk >> 7) & 1u, stepq, rem;
    int32_t lp = 4000 + ((clamp((p[P_E7] << 8) + m->cutoff, 0, 127 << 8) * 28767) >> 15), x;
#if FELUCCA_SAMPLER_ONLY
    int32_t hp = p[P_E7] >> 15;                            /* FILTER right of OFF: the same pole, subtracted */
    if (hp) lp = ko_highpass(p[P_E7]);
#endif
    int loop = p[P_E4] == SLC_LOOP && v->gate;
#if FELUCCA_KO
    if (pk & KO_VOICE) loop = !(pk & KO_V_NO_LOOP) && v->gate;
#endif
    const slc_src_t *s = v->s[6] == 2 ? 0 : slc_get(pk & 7u);
    int16_t *rb = slc_rb(t, v);
    slc_dec_t d;
    if (!s) {                                           /* ended, or its slot was erased */
        v->active = 0;
        return;
    }
#if FELUCCA_KO
    #if FELUCCA_KO_SCRATCH
    if(pk&KO_V_SCRATCH){ko_scratch_render(t,v,s,out,n,m);return;}
#endif
#endif
    int32_t pitch = p[P_E3];
#if FELUCCA_KO
    if (pk & KO_VOICE)
        pitch += (int32_t)((pk >> 24) & 63u) - 24 + ko_voice_transpose[FELUCCA_KO_DUAL && t==trk+2][v-t->v];
#endif
    stepq = (pow2_q16(clamp(m->pitch16 - v->pitch_cur + pitch * 16, -1536, 576)) >> 8) * (s->rate >> 8);
#if FELUCCA_KO
    if(pk & KO_VOICE)stepq=(uint32_t)(((uint64_t)stepq*ko_voice_fine[FELUCCA_KO_DUAL && t==trk+2][v-t->v])>>15);
    if(pk & KO_VOICE) {
        uint32_t id=FELUCCA_KO_DUAL && t==trk+2;
        if(ko_sync[id].on)stepq=ko_sync_step(stepq,(s->rate*44100u+32768u)>>16,ko_sync[id].samples,ko_sync[id].beats,(uint32_t)song.g[G_BPM]);
    }
#endif
    d.pos = v->ph[0];
    d.pred = v->s[0];
    d.idx = v->s[1];
    d.seg = (pk >> 3) & 15u;
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s) && !v->s[6]) {
        const ko_bank_hdr_t *bank=ko_pcm_bank(d.seg);
        uint32_t frame=((rev?d.pos-1u:d.pos)+bank->skip)/KO_PCM_N;
        uint32_t next=frame+1u;
        if(rev){uint32_t a,b,st;slc_bounds_v(s,v,&a,&b,&st);next=!frame || frame*KO_PCM_N<=a+bank->skip?(loop?(b-1u+bank->skip)/KO_PCM_N:frame):frame-1u;}
        if (!rev && loop && next*KO_PCM_N >= v->ph[2]+bank->skip)
            next=((*ko_pcm_table(d.seg)).chop[(pk>>8)&63u].a+bank->skip)/KO_PCM_N;
        int ready=(ko_pcm[d.seg].frame[0]==frame || ko_pcm[d.seg].frame[1]==frame);
        /* A pitched attack near a frame boundary can consume the next cache
         * in its first audio block. Keep its clock at the chop start until
         * both current and prefetched PCM are available. */
        if (next<bank->frames && (rev || loop || next*KO_PCM_N<v->ph[2]+bank->skip))
            ready &= ko_pcm[d.seg].frame[0]==next || ko_pcm[d.seg].frame[1]==next;
        if (!ready) {
            ko_pcm[d.seg].want=frame; v->env_out=0; return;
        }
    }
#endif
#if FELUCCA_KO_STORAGE
    if (ko_compressed(s) && !v->s[6]) {
        ko_diag.attacks++;
        ko_diag_max(&ko_diag.attack_max_us,KO_DIAG_US(KO_DIAG_NOW()-ko_diag_attack_tick[d.seg]));
    }
#endif
    if (!v->s[6]) {                                     /* prime the interpolator */
        if (!(rev ? slc_rev(s, v, rb, 0, &x) : slc_fwd(s, v, &d, 0, &x))) {
            v->active = 0;
            return;
        }
        v->s[3] = x;
        v->s[6] = 1;
    }
    rem = rev ? v->ph[0] - v->ph[2] : v->ph[2] - d.pos;
    if (v->s[6] == 1 && !loop && rem < ((stepq * 3u * n) >> 16))
        v->s[6] = 3;                                    /* the next block fades to 0 (slice_amp) */
    for (i = 0; i < n; i++) {
        int32_t y;
        frac += stepq;
        while (frac >= 65536u) {
            frac -= 65536u;
            v->s[2] = v->s[3];
            if (!(rev ? slc_rev(s, v, rb, loop, &x) : slc_fwd(s, v, &d, loop, &x))) {
                v->s[6] = 2;                            /* the slice ended */
                v->s[3] = 0;
                break;
            }
            v->s[3] = x;
        }
        y = v->s[2] + (((v->s[3] - v->s[2]) * (int32_t)(frac >> 1)) >> 15);
        v->s[7] += mulq15(y - v->s[7], lp);             /* TONE */
        int32_t sample=v->s[7];
#if FELUCCA_SAMPLER_ONLY
        sample = (y & hp) + (sample ^ hp);              /* input - low-pass, or the low-pass: no branch */
#endif
#if FELUCCA_KO
        if(pk&KO_VOICE)sample=clamp((sample*(int32_t)ko_voice_gain[FELUCCA_KO_DUAL && t==trk+2][v-t->v])>>8,-32768,32767);
#endif
        out[i] += voice_amp(sample, m, i) << 1;
        if (v->s[6] == 2)
            break;
    }
    v->ph[1] = frac;
    if (!rev) {
        v->ph[0] = d.pos;
        v->s[0] = d.pred;
        v->s[1] = d.idx;
        v->s[4] = (int32_t)((pk & ~(15u << 3)) | d.seg << 3);
    }
}

/* two factory sounds, both on BREAK (always there). PATTERNS (engines.c): CHOP suggests
 * 9 CHOP (16 slices re-ordered), STUTTER 10 STUTTER (8 slices, repeats); 11 SLICES plays 0..15 in order */
static const preset_t SLICE_PRESETS[] = {
    {"CHOP", {0, 2, 0, 0, SLC_ONE, 0, 127, 127}, {0, 127, 127, 30}, 0, 0, FX(0, 0, 0, 12), PAT(9)},
    {"STUTTER", {0, 1, 0, 0, SLC_GATE, 0, 90, 110}, {0, 127, 127, 12}, 0, 0, FX(10, 0, 20, 10), PAT(10)},
};

/* the lowest key is slice 0 (C4 + ROOT), no scale */
static int32_t slice_keys(const track_t *t, uint32_t k)
{
#if FELUCCA_KO
    if (ko_song(t)) {
        ko_state_t *ks=ko_track_state(t);
        int32_t pad = ko_pad(k);
        return pad < 0 || (uint32_t)pad + ks->bank * KO_PADS >= ks->table[ks->current].n ?
            255 : SLC_BASE + t->p[P_ROOT] + pad + ks->bank * KO_PADS;
    }
#endif
    return clamp(SLC_BASE + t->p[P_ROOT] + 12 * song.octave + (int32_t)k, 0, 127);
}

static const engine_t ENG_SLICE = {
    .name = "SLICE",
    .page_title = {"SLCE", "PLAY"},
    .edit = {
        {"SRC", F_ENUM, 0, SLC_NSRC - 1, 0, N_SLC_SRC, 0},
        {"DIV", F_ENUM, 0, 5, 2, N_SLC_DIV, 0},
        {"START", F_INT, 0, 31, 0, 0, 0},
        {"PTCH", F_SEMI, -24, 24, 0, 0, 0},
        {"MODE", F_ENUM, 0, 2, 0, N_SLC_MODE, 0},
        {"REV", F_ENUM, 0, 1, 0, N_SLC_REV, 0},
        {"DCAY", F_TIME, 0, 127, 127, 0, 0},
        {"TONE", F_INT, FELUCCA_SAMPLER_ONLY ? -64 : 0, 127, 127, 0, 0},
    },
    .presets = SLICE_PRESETS,
    .npresets = NELEM(SLICE_PRESETS),
    .note_on = slice_note_on,
    .render = slice_render,
    .knob = {P_E0, P_E1, P_E3, P_E6},
    .sampled = 1,
    .keys = slice_keys,
    .amp = slice_amp,
    .mem = FELUCCA_KO ? ENG_MEM_PART : sizeof(slc_rbuf_t),
};
