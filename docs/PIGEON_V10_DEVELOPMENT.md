# PIGEON 1.0 development: recording and live arrangements

These changes are in the development source. They have not been released or flashed by this change. The 0.5 hardware acceptance record does not validate these additions.

## Hear USB input while sampling

Open the USB sampler: song **EDIT → FX**, or drum **ENV → FX**. **K4 MONITOR** sets the listening level from OFF to 100%, in 5% steps, while idle, waiting for a threshold or recording. It starts OFF after a restart. Monitor volume affects listening only; the take receives the original mono 22.05 kHz USB input. The monitor has a separate buffer reader, so listening never removes samples from the recording buffer. Its gain ramps when enabled, disabled or starved.

Monitoring stops during take review/audition, flash saving and outside the sampler page. During review K4 retains its coarse end-trim function. USB master output includes the monitored input: do not route that output back into the FM1 input in your host application. This is monitoring, not internal resampling.

## Capture recent pad or MIDI playing

From the sequencer, **LFO → LFO** opens Recording preferences; **FX** opens Capture Recent Notes. **K1** chooses 1–4 bars. Stop playback and release keys, then press **ENV twice** to replace the selected track's sequence with the recent performance. The first press freezes the history and asks; **LFO** cancels and returns. **Hold SAVE** undoes/redoes the replacement. SAVE stores it in a pattern normally.

The transient history holds the last 128 note starts across the three tracks, including pad and MIDI input. It keeps starts, velocities and held durations, without recording audio or sequencer playback. Capture selects the last musical bars containing a note on the selected track. It uses the current sixteenth-note grid with per-note nudge and the existing supported note lengths; it is not a sample-accurate event recorder. Changing tempo clears the history, and replacing source audio invalidates its old notes. Stopped step-entry is not captured. FIFO chop-queue triggers are not captured. History disappears at restart.

The existing limits still apply: four distinct notes per step and 128 shared timing/automation records. A take that cannot fit is refused without changing the track. Repeated starts of the same note inside one step are also refused. Capturing replaces the selected track's notes and automation; other tracks and all sample audio remain intact.

## Live mutes and scenes

Open **SEL → SEL → ENV → FX**: Arrangement → Tools → Live.

- **K1 LAUNCH:** NEXT BAR, PATTERN END, NEXT BEAT or NOW. NOW means the next audio block.
- **K2 / K3 / K4:** stage Song 1 / drum kit / Song 2 mutes. Turn right to mute, left to unmute. The pending mix is displayed; changes apply together at the selected boundary.
- **Pads:** queue arrangement sections as scenes during playback, including while looping patterns. Select the pending scene again to cancel it. All referenced patterns must exist.
- **LFO:** cancels pending mutes, scenes and pattern launches. If a recorded jam is waiting, LFO first asks before discarding that draft.
- **PLAY:** starts the selected saved pattern, or stops transport. Stopping cancels pending changes and restores the pre-performance mute mix.
- **ENV:** opens Patterns; while playing, **LFO** on Patterns returns to Live.
- **FX:** returns to arrangement tools.

Existing next-bar and pattern-end pattern launches remain available. Live settings are performance preferences in the arrangement; a jam always uses next-bar boundaries.

## Record pattern changes and mutes into an arrangement

On Live, **REC** starts or arms Jam recording. From stopped, the selected saved pattern starts first. During playback recording begins at the next bar. Perform pattern changes on Patterns and mutes/scenes on Live; REC on Live stops the jam without stopping playback. PLAY stops playback and recording together.

The draft records completed 4/4 bars only. The partial bar before arming and a partial bar when stopped are excluded. It records the patterns and applied mute states that actually played, not requests later cancelled. Adjacent identical bars merge as repeats, up to 16 repeats per row and 16 rows. A full draft stops recording and keeps what fits; it never wraps over earlier rows.

Stop transport, return to Live and press **SEL twice** to replace the arrangement with the draft. Until confirmed, the existing arrangement is unchanged. **LFO twice** discards a waiting draft. After accepting, **SAVE** persists the arrangement with the selected pattern, or export a complete session backup. Unsaved drafts disappear at restart. Sample edits, knob automation and solo gestures are not recorded by Jam.

Captured arrangements retain the existing 84-byte chain layout, using reserved byte 2 = `0x4A` to mark bar durations. Reserved byte 1 = `0x4D` identifies captured mutes as before. Older firmware does not understand bar-duration arrangements; export a backup before downgrading. Pattern lengths continue independently, and a mute-only row keeps the pattern's playback phase. A pattern change restarts that track's sequence.

## HOME, effects, steps and live editing

The controls are in [PIGEON controls](PIGEON_CONTROLS.md). What changes underneath:

- **Projects** keep their format. A high-pass filter is stored as a negative value of the parameter that holds the low-pass, so older projects sound the same. Older firmware reads a high-pass as a closed low-pass.
- **Chop pan** uses the top seven bits of a word that was zero there; older banks read as centred. Older firmware ignores it.
- **A looping pad** is stored as decay 128. Older firmware refuses that kit's pad settings and uses the defaults; the sounds stay.
- **Half-rate takes** store their rate (11,025 Hz) in the bank header, which already had a field for it.
- **BPM LOCK** is gone from Settings: SELECT alone no longer changes the tempo.
- **Stereo samples** are not in 1.0. The web tool mixes stereo files to mono and says so.
- A user reported that recording on the web version did not work, before 0.4. The WAV/MP3 recorder came with 0.5; two takes in a row were recorded and exported in the current emulator, so there was nothing left to fix.

## Validation still required on the FM1

1. Monitor a steady signal and speech/music while idle, threshold-armed and recording; verify the saved take is complete at OFF, 50% and 100% monitoring. Check cable removal, monitor fade, review audition and page exit.
2. Capture pads and MIDI on each track, chords and held notes, one and four bars; verify replacement confirmation, cancellation and undo. Confirm tempo/source changes cannot restore unrelated notes.
3. Stage multiple mutes and scenes at BAR, BEAT, PATTERN END and NOW, including unequal pattern lengths. Confirm pending indicators, cancellation and restored mutes after STOP.
4. Record an A/B/mute performance, discard one draft and accept another. Save, restart and replay it; test a 32/64-step pattern crossing mute-only rows and a full draft. Verify backup/restore retains bar durations and mute data.

5. SELECT on HOME and FX, GLO + SELECT for the tempo, and every FX page reset. Listen to the filter through OFF in both directions, and to a chop panned hard left and right, in headphones.
6. Eight song voices, all panned, with four drums, chorus, delay and reverb: listen for dropouts. This is the heaviest new load.
7. Stretch notes, write steps while playing, undo an overdub, cut a chop by tapping, hold a looping pad, and PANIC with a long delay.
8. Record a song take at 11K, audition it, keep it, restart and play it.
9. The screen at power-on on both screen types, USB audio and MIDI together on macOS and Windows, and the tempo following an external clock.

No public release should inherit the earlier hardware sign-off for these paths.

## Local verification on 2026-11-01

- Focused live-tools tests pass, including capture capacity/confirmation/undo/redo, cold-boot initialization, bar/beat/immediate changes, cancellation ordering, bar-phase preservation, jam limits and arrangement export/import.
- USB recording persistence tests pass with monitoring enabled and disabled; monitoring leaves the recorder's reader untouched and the take retains every input sample. Both focused suites pass AddressSanitizer/UBSan with the project's existing sanitizer exclusions.
- The existing arrangement suite passes. Screen lint reports zero clipping failures or canvas overflows; both new pages were rendered and inspected. Their screen-reader scenario passes.
- The broader native regression run completed its product UI/sequence checks, project/storage/backup/robustness checks and 92 unchanged audio renders. Its broader sanitizer sweep was stopped after Docker failed and the host reported about 2 GiB free; the complete product script did not finish.
- Intermediate target builds passed the memory, growth-reserve and profile checks with the 500 KiB sample bank intact (about 364 KiB application image). The final source rebuild failed when Docker's filesystem became read-only; restarting Docker did not complete during verification. Those intermediate binaries are not candidates for the final source. Rebuild and rerun the target budget checks after repairing Docker, before flashing.

## Retired code cleanup

PIGEON no longer executes arpeggiator, scale-snapping or chord-generation algorithms. Direct pad/MIDI input still works when a legacy project contains those old parameter values. The optional upstream test profile retains its original behavior.

The drum track no longer reserves the old 1 KiB SLICE reverse workspace. It uses SAMPLE, and a retired SLICE kit is silenced before it can access a song cache. Both song workspaces remain intact.

PIGEON preserves legacy packed FM patches directly through project restore/capture instead of unpacking, sanitizing and repacking synth state. The retired DIGITAL-to-FM6 conversion is disabled for PIGEON. Legacy backup bank validation and round trips remain supported; format IDs and wire layouts are unchanged.

With Scratch disabled, its input branches, tuning, runtime initialization, settings activation and announcements are excluded. Existing Scratch metadata is preserved as opaque bytes when the shared metadata sector is rewritten. Active sample reverse is unaffected.

The target profile audit now rejects retired synth/arp algorithms and obsolete kit/synth/Scratch workspace symbols, including compiler-split globals. Current target flash/RAM measurements are recorded in the non-musical upgrade report below. Baseline source used by compatibility and golden regression tests is retained; it is excluded from the PIGEON product image.

## Docker recovery and target rebuild, 2026-11-01

Docker's orphaned backend was terminated after the VM had stopped, and Desktop restarted on its existing data disk. Its engine, amd64 container write/sync test and firmware compilation/package writes succeeded; existing images, volumes and the devkit container were not deleted.

The latest source now builds successfully: application 352,376 B; interrupt-side RAM 50,856 / 65,536 B; pool 355,492 / 376,832 B. The growth reserve, 500 KiB usable sample bank and strict legacy-code audit pass. The final static target budget check flags `slice_render` at cost 1,998 against baseline 453 (+10% allowed). That failure has not been waived or rebaselined and needs review before treating this as a flash-ready candidate. Hardware tests remain pending. The broader product suite was not rerun in full during Docker recovery.

## Flash/startup improvements and current validation

See [the non-musical upgrade report](PIGEON_V10_NONMUSICAL_UPGRADES.md) for the
new-chip support, busy-safe writes, startup guards, diagnostics and installer
changes. It supersedes the earlier Docker/budget blocker above: the current
target builds and passes the unchanged budget gate. Both physical chip variants
still need the [current candidate's hardware checks](PIGEON_V10_HARDWARE_TEST.md).
