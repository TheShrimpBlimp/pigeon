/* SPDX-License-Identifier: GPL-3.0-only
 * Adapted from MIDI clock contributions by ChanceTheMaker and keremimo (2026).
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Audio ISR state. Input timestamps keep USB/TRS jitter outside the render loop. */
static struct {
    uint32_t pos, rendered, last_ms, start_ms, rem, interval_ms;
    uint32_t pulse_samples, interp_q8, tempo_ms;
    uint8_t mode, have_pulse, tempo_valid, tempo_n, tempo_quick;
    int8_t tempo_turn;                             /* the last beat was off: 1 longer, -1 shorter, 2 just changed */
} midi_clock;

static __attribute__((noinline)) void midi_clock_transport(uint32_t status, uint32_t ms)
{
    if (status == 0xFAu) {                         /* Start: step zero */
        midi_clock.pos = midi_clock.rendered = midi_clock.rem = 0;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = 0;
        midi_clock.start_ms = ms;
        seq_start();
    } else if (status == 0xFBu) {                  /* Continue: preserve the step */
        midi_clock.pos = midi_clock.rendered;
        midi_clock.rem = 0;
        midi_clock.have_pulse = midi_clock.tempo_valid = 0;
        midi_clock.interval_ms = 0;
        midi_clock.start_ms = ms;
        if (!song.playing)
            motion_begin();
        song.playing = 1;
    } else if (status == 0xFCu) {
        seq_stop();
    }
}

/* Song Position Pointer: move the stopped sequencer to a sixteenth of the song, for the Continue that follows. Each
 * track is placed by its own DIV, so slow and triplet tracks join in the middle of a step without retriggering it. The
 * current pattern is placed as if it had looped from the start; an arrangement always starts from its first section. */
static __attribute__((noinline)) void midi_clock_locate(uint32_t sixteenth)
{
    uint32_t i, quarter = beat_samples();
    if (song.playing)
        return;                                    /* the MIDI spec: only while stopped */
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        uint32_t d = (uint32_t)t->p[P_SDIV], len = (uint32_t)t->p[P_SLEN], step, rest, started;
        len = len ? len : 1u;
        if (d >= 6u && d < 10u) {                  /* steps of 2 .. 16 quarters */
            uint32_t unit = 4u << (d - 5u);
            step = sixteenth / unit;
            rest = sixteenth % unit * (quarter / 4u);
        } else {
            uint32_t n = sixteenth * DIV_DEN[d < 6u ? d : d % 6u];
            step = n / 4u;
            rest = n % 4u * (div_samples(d) / 4u);
        }
        started = rest || step;
        if (!rest) {                               /* the step itself plays first, as step 0 does after Start */
            t->seq_pos = 0x7FFFFFFFu;
            t->seq_idx = (uint16_t)((step + len - 1u) % len);
            step = step ? step - 1u : 0u;
        } else {
            t->seq_pos = rest;
            t->seq_idx = (uint16_t)(step % len);
        }
#if FELUCCA_KO
        if (i < SAMPLER_PARTS) {                   /* a:b conditions count the loops already passed */
            ko_pass[i] = step / len;
            ko_pass_started[i] = (uint8_t)started;
        }
#endif
    }
    sixteenth &= 15u;
#if FELUCCA_KO
    ko_bar_pos = sixteenth * div_samples(2);       /* queued launches stay on the master's bars */
#endif
    clk_step = sixteenth ? sixteenth - 1u : 0u;
    clk_pos = sixteenth ? div_samples(2) : CLK_START;
}

static __attribute__((noinline)) void midi_clock_pulse(uint32_t ms)
{
    uint32_t q;
    if (!midi_clock.tempo_valid) {
        midi_clock.tempo_valid = 1;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
        midi_clock.tempo_quick = 1;
    } else if (++midi_clock.tempo_n == (midi_clock.tempo_quick ? 6u : 24u)) {
        uint32_t dt = ms - midi_clock.tempo_ms, known = midi_beat_samples, quick = midi_clock.tempo_quick;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
        midi_clock.tempo_quick = 0;
        /* The first tempo after a start comes from six clocks, then a whole beat is measured. Reject gaps and corrupt
         * bursts. A beat within 0.5 % is clock jitter, one further off must be confirmed by the next, and a real tempo
         * change (over 4 %) is taken at once. The beat-long window and 0.5 % are Felucca 74b9140's (#345); its 7:1
         * glide is not used, as it stops short of small changes. */
        if (quick)
            dt *= 4u;
        if (dt >= 248u && dt <= 1500u) {
            uint32_t old_beat = beat_samples(), new_beat = (uint32_t)FS * dt / 1000u;
            if (known) {
                uint32_t diff = new_beat > known ? new_beat - known : known - new_beat;
                int32_t turn = new_beat > known ? 1 : -1;
                if (diff * 200u < known || (quick && diff * 25u < known)) {
                    new_beat = known;              /* (six clocks are too few to trust a small change) */
                    midi_clock.tempo_turn = 0;
                } else if (diff * 25u >= known) {
                    midi_clock.tempo_turn = 2;     /* (this beat may hold both tempos: take the next as it is) */
                } else if (midi_clock.tempo_turn == turn || midi_clock.tempo_turn == 2) {
                    midi_clock.tempo_turn = 0;
                } else {
                    midi_clock.tempo_turn = (int8_t)turn;
                    new_beat = known;
                }
            }
            if (song.playing && new_beat != old_beat) {
                uint32_t i, ratio = (new_beat << 12) / old_beat;
                /* Preserve each track's fractional step phase when the master
                 * changes tempo. The next pulse then lands on its new boundary. */
                for (i = 0; i < NTRK; i++) {
                    if (trk[i].seq_pos < (uint32_t)FS * 2u)
                        trk[i].seq_pos = (uint32_t)(((uint64_t)trk[i].seq_pos * ratio + 2048u) >> 12);
                    if (trk[i].seq_off)
                        trk[i].seq_off = (uint32_t)(((uint64_t)trk[i].seq_off * ratio + 2048u) >> 12);
                    if (trk[i].nd_late)            /* (NUDGE: the latched plays, seq_pos + 1, with the step) */
                        trk[i].nd_late = (uint32_t)(((uint64_t)(trk[i].nd_late - 1u) * ratio + 2048u) >> 12) + 1u;
                    if (trk[i].nd_early)
                        trk[i].nd_early = (uint32_t)(((uint64_t)(trk[i].nd_early - 1u) * ratio + 2048u) >> 12) + 1u;
                }
                if (clk_pos < (uint32_t)FS * 2u)   /* (the metronome's beat as the steps) */
                    clk_pos = (uint32_t)(((uint64_t)clk_pos * ratio + 2048u) >> 12);
            }
            midi_beat_samples = new_beat;
            song.g[G_BPM] = (int16_t)clamp((int32_t)(((uint32_t)FS * 60u + new_beat / 2u) / new_beat), 40, 240);
        }
    }
    if (song.playing) {
        if (midi_clock.have_pulse) {
            uint32_t interval = ms - midi_clock.last_ms;
            if (interval >= 8u && interval <= 80u)
                midi_clock.interval_ms = interval;
            q = beat_samples() + midi_clock.rem;
            midi_clock.pos += q / 24u;
            midi_clock.rem = q % 24u;
        }
        midi_clock.have_pulse = 1;
    }
    midi_clock.pulse_samples = beat_samples() / 24u;
    if (!midi_clock.interval_ms)
        midi_clock.interval_ms = beat_samples() * 1000u / ((uint32_t)FS * 24u);
    midi_clock.interp_q8 = midi_clock.pulse_samples * 256u / midi_clock.interval_ms;
    midi_clock.last_ms = ms;
}

static uint32_t midi_clock_advance(uint32_t now)
{
    uint32_t target, elapsed, offset, n;
    if (!midi_clock.have_pulse)
        return 0;
    elapsed = now - midi_clock.last_ms;
    /* Interpolate to the next pulse, never across it before it arrives. */
    if (elapsed > midi_clock.interval_ms)
        elapsed = midi_clock.interval_ms;
    offset = elapsed * midi_clock.interp_q8 >> 8;
    if (offset >= midi_clock.pulse_samples)
        offset = midi_clock.pulse_samples - 1u;
    target = midi_clock.pos + offset;
    n = (int32_t)(target - midi_clock.rendered) > 0 ? target - midi_clock.rendered : 0u;
    if (n > (uint32_t)FS / 8u)
        n = (uint32_t)FS / 8u;
    midi_clock.rendered += n;
    return n;
}

