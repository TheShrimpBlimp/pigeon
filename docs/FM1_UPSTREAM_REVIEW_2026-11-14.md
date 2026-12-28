# FM1 upstream review for PIGEON 1.0

Reviewed 14 November 2026. Baseline: PIGEON `v0.5.0-beta.1`, published
21 October 2026 at 18:40:27 UTC. Local comparison: `11dd6eb`.
This is research; no firmware, installer, bootloader or device was changed.

## Coverage and limits

Collected the complete paginated default-branch commit histories returned by
GitHub for the review interval, plus Melodee's nightly history and the source
history identified by JIANT's public release manifest (`841f7dd90c`, V10.7.23).
JIANT's default branch publishes releases but does not contain all their source
commits, so inspecting that branch alone would miss substantial work.

There are 3,715 commit entries across 16 repositories. Commit subjects/messages,
release notes and relevant source were screened; selected flashing, power,
clock and USB changes were inspected at source/diff level. This is not a
line-by-line audit of every patch, every experimental branch, or every FM1
firmware. Release status matters: a commit on a development branch is not proof
that a downloadable firmware contains it, and host tests are not hardware proof.

| Repository | Commit entries | Coverage/result |
|---|---:|---|
| hugelton/Felucca | 42 | Through 1.8.2 and subsequent main fixes |
| keremimo/melodee | 202 | 159 default + 43 additional nightly commits; stable 1.6.1 |
| juanjiant-bit/JIANT | 890 | 371 default + 519 additional released-source commits; public V10.7.23 manifest |
| Quixotic7/ChoralRootFM1 | 156 | Through 0.41 |
| charlesvestal/fm1-x0x | 50 | Through 1.2.2 |
| isod89/sloop-fm1 | 6 | Through 2.8.5; commits often contain a whole release |
| illuminus5/skiff | 20 | Through 2.6 |
| w0ts/optimist | 1,944 | Default history, including 0.3 and later development |
| zvenson/zp12 | 8 | FM1 sampling changes; separate VIBE target distinguished |
| Erbubar23/bubba-machine | 3 | 0.10.0 beta |
| zednaked/jangada | 0 | No default-history commits returned in this interval |
| Quixotic7/TransitFM1 | 4 | 0.1.4 |
| shan-sherif/fm-1-midi-mania | 24 | New-chip compatibility and backup improvements |
| hugelton/felucca-bsp | 95 | Shared hardware/update code; not an instrument release |
| jvitkauskas/m-bootloader | 127 | Through 2.4 |
| jvitkauskas/m-flasher | 144 | Through 0.12.0 |

The full linked commit inventory and scope metadata are local generated artifacts:
`build/research/fm1-2026-11-14/commits.tsv` and `scope.json`.
Public source snapshots and selected API diff responses are in
`/private/tmp/fm1-nov-review/`. The inventory records history and topic flags;
those flags are search aids, not a claim that every matching commit was audited.

## Changes to prioritize before release

### 1. Accept the second FM1 flash chip

PIGEON's `firmware/src/project.c:persist_boot` currently accepts only `0x856014`.
Newer units can carry the 1 MiB UC25HQ80, ID `0xB36014`. Other firmware authors
report RAM-only saves and blocked updates when it is rejected. Both parts use
the same basic commands; recognition does not increase storage capacity.

Backport a shared known-chip predicate, retaining refusal for unknown parts.
Use it consistently wherever the app, loader or recovery path checks the ID.
PIGEON's current loader has no separate ID allowlist; do not invent a second
existing check. Add the ID to installer diagnostics so a failed save is explained.

Sources: [Felucca f4cbb6a](https://github.com/hugelton/Felucca/commit/f4cbb6a2a0a35e068d4f063083d464eb4dbaa415),
[SLOOP bac9c05](https://github.com/isod89/sloop-fm1/commit/bac9c05ea7),
[X0X a02727b](https://github.com/charlesvestal/fm1-x0x/commit/a02727b493),
[JIANT ac455d6](https://github.com/juanjiant-bit/JIANT/commit/ac455d655b).

### 2. Never resume XIP while NOR flash is busy

PIGEON's `fm1_flash.h:fl_wait_ready` returns on timeout, and its callers then
restore execute-in-place access even if the flash is still erasing/programming.
That failure path can fetch invalid instructions/data. A slow chip, weak supply
or longer erase can expose it; it is not necessarily a bad CPU.

The BSP fix waits for actual BUSY clearance, with an extended limit followed by
a RAM-only flash/chip reset if still stuck. ChoralRoot separately treats a
completed-but-late operation as success and counts it. Choose the late-result
policy deliberately: preserving an old error code can make callers reject a
write that actually completed. Preserve PIGEON's USB receive service while
programming; an upstream replacement must not remove its RAM polling hook.

Sources: [BSP PR 12](https://github.com/hugelton/felucca-bsp/pull/12),
[BSP 2d37ec8](https://github.com/hugelton/felucca-bsp/commit/2d37ec8f26ba3ca6a381b323dd2b40ed4db248e4),
[ChoralRoot 0a5a3a3](https://github.com/Quixotic7/ChoralRootFM1/commit/0a5a3a3422).

### 3. Preserve interrupt state and enforce flash ownership

PIGEON's current `irq_save()` disables interrupts and returns zero;
`irq_restore()` always enables them. That does not preserve a caller's disabled
state and is unsafe for nested use. The BSP now saves/restores ICFG, masks both
relevant interrupt-enable bits and checks CPU/flash ownership. Its policy also
validates a complete multi-page request before mutating flash.

Port the nesting fix and boundary tests independently of dual-core work. Keep
PIGEON's custom sample ranges and boot marker, rather than adopting Felucca's
default write map. If CPU1 is introduced, require an acknowledged RAM-only idle
state before disabling XIP; merely disabling CPU0 interrupts is insufficient.

Source: [BSP 014add8](https://github.com/hugelton/felucca-bsp/commit/014add8deb628a14d89c12e3e034505027818c4a),
with subsequent ICFG review changes in the collected BSP history.

### 4. Clear update records without erasing unrelated data

PIGEON's `ldr_core.c` scans for update records and erases their entire sectors,
outside its excluded storage ranges. The BSP now invalidates records in place
and verifies them, preserving neighboring data in the usual case. Its fallback
can still erase a sector when invalidation fails; describe that accurately.

Adapt this to PIGEON's layout and test foreign data beside records, malformed
records, interruptions and retries. Do not import upstream address constants.

Source: [BSP 249f81d](https://github.com/hugelton/felucca-bsp/commit/249f81daa8e6c5b8839f5d7ae1705dbdbe5fbd1c).

### 5. Update host compatibility and recovery guidance

X0X/BSP fixed M-UPGRADE 3.11 rejecting long identities: the plain handshake
returns a short compatible identity; an extended query returns the complete
version. PIGEON currently has only the old full-identity reply. Its short current
identity may already pass; this matters when changing the release identity.
Implement and test both host/device halves together.

Handle V15/V16 and installed boot-area compatibility explicitly. A package that
cannot safely change the current head must be refused before erasing. A generic
"return to stock" promise is wrong: V16/V15 transitions can affect stock presets,
and not every app-only loader can perform them. PIGEON's own recovery document
also still calls Transit host-tested only; Transit 0.1.4 now records device tests.

Sources: [X0X 502b2c2](https://github.com/charlesvestal/fm1-x0x/commit/502b2c28c1),
[Transit 0.1.4](https://github.com/Quixotic7/TransitFM1/releases/tag/v0.1.4),
[M-Flasher](https://github.com/jvitkauskas/m-flasher),
[m-bootloader current limitations](https://github.com/jvitkauskas/m-bootloader#status).

## Silicon variation, supplies and clocks

There are several different failure classes. Keep evidence for each separate:

| Observation | What it supports | Response for PIGEON |
|---|---|---|
| New JEDEC ID | Different flash component | Recognize the known part, test save/update on it |
| Slow erase/program | Flash timing or supply margin | Busy-safe completion and late counters |
| Bit-wrong addresses under load | Reported memory/bus instability; root cause needs evidence | Capture fault state, inspect supply setup and workload |
| Same device slower after bootloader change | Different inherited clock state | Read/report actual clocks; budget for supported states |
| Hang during PLL retune | Startup sequence/chip sensitivity | Preserve recovery; avoid speculative retuning |
| Crash with CPU1/radio active | Added bus/power demands, possibly concurrency defects | Verified power prerequisites, worker checks and tested fallback |

The older X0X issue 21 and Melodee PR 27 predate this review window, but they are
important background. Their initial clock/supply suggestions were corrected as
testing progressed: an apparently stable 320 MHz retune later hung during boot.
Melodee's current clock header only reads the clock; the retune was removed.
Do not copy an early proposal as though it were the final fix.

Stock V15's app sets supply rails higher than the SPL defaults. Melodee's fixed
startup sequence reproduces the stock setup with transfer/readback checks;
ChoralRoot has both earlier capped-rail code and later stock setup. Which path
is active matters. These are reports/source behavior, not an independent
electrical safety certification or a guarantee for every unit.

The BSP's October 23 clock commit measured a 320 MHz inherited state versus
stock-style 360 MHz, but explicitly says the bootloader responsible was unknown;
its bundled m-bootloader 1.2 was measured at 360 MHz. This corrects the broader
claim in the developers' wiki that all m-bootloader 1.2 starts are 320 MHz.
320/360 is about 11% less CPU throughput, while the same work takes 12.5% longer.
Dividers assuming a 60 MHz peripheral bus can also be wrong.

The newer BSP can restore a stock-style clock from RAM and now has a 396 MHz
helper. That is not evidence PIGEON should overclock. The corrective path in the
initial commit was explicitly not yet run on hardware, and Melodee's historical
retune failures deserve a regression case. Begin with read-only diagnostics and
tested power initialization. Keep PLL changes separate and hardware-gated.

JIANT's newer safe-start code records an incomplete power startup and skips it
after a failed boot; its later CPU1 start requires successful stock-power setup.
That is a useful pattern: a startup optimization must not make recovery depend
on the same failing operation. The fallback must also reduce performance
expectations, rather than silently promising full polyphony.

PIGEON currently has no CPU1 worker. `FELUCCA_KO_DUAL=1` selects the dual-song
sampler layout; it does not enable a second CPU core. A second-core port should
be justified with measured PIGEON audio/USB workloads. It needs mailbox sequence
and integrity checks, bounded waits, output publication rules and safe flash
parking. It must also address CPU0 faults: worker validation cannot catch every
bad stack return or interrupt-vector fetch.

Sources: [X0X issue 21 and corrections](https://github.com/charlesvestal/fm1-x0x/issues/21),
[Melodee PR 27](https://github.com/keremimo/melodee/pull/27),
[Melodee clock source](https://github.com/keremimo/melodee/blob/main/firmware/hal/fm1_clock.h),
[Melodee power source](https://github.com/keremimo/melodee/blob/main/firmware/hal/fm1_power.h),
[BSP clock commit](https://github.com/hugelton/felucca-bsp/commit/f6954b4af95c6895d5d1e56a165180ea7104750c),
[JIANT safe start](https://github.com/juanjiant-bit/JIANT/commit/8684ab3da6),
[JIANT CPU1 prerequisite](https://github.com/juanjiant-bit/JIANT/commit/cac23c6d0b).

## Flashing upgrades worth adapting

PIGEON already validates the package before writes, skips equal sectors, verifies
changed sectors, pins its ChoralRoot-derived stub and writes the body commit
marker last. Its first stub installation/change still has a vulnerable sector
write window. These are existing capabilities, not newly proposed features.

The BSP's fast updater adds a per-sector checksum table, larger requests and
overlapped erase/receive. Consider it after the correctness fixes, with classic
fallback, hostile-host tests and explicit protection for PIGEON's samples,
marker and staged loader. Add device progress, reconnect state and final
restarted-version verification. Host "100% sent" is not device completion.

m-bootloader 2.x adds recovery independent of a working app, including MIDI mode;
2.4 automatically enters it for an invalid app and removes the destructive wipe
menu item. Its README still flags limited newer-chip validation. Recommend/test
compatibility, preserve an existing installation, and make replacement a separate
explicit action. PIGEON's application stub and a replacement bootloader solve
different parts of recovery; neither removes the other's installation risks.

M-Flasher supplies full-flash backup, planned writes and native ROM recovery.
Its recent releases improve durable backups, keep settings during firmware
installation, inspect chip identity and reject unbootable boot areas. A musical
PIGEON backup does not substitute for a whole-device backup of factory areas.

Sources: [fast updater 028f5c1](https://github.com/hugelton/felucca-bsp/commit/028f5c1bfdff20d47044d40d7925be95c97f532b),
[m-bootloader 2.4](https://github.com/jvitkauskas/m-bootloader/releases/tag/v2.4),
[M-Flasher 0.12](https://github.com/jvitkauskas/m-flasher/releases/tag/v0.12.0).

## Musical and workflow changes to borrow

| Firmware | Changes in the reviewed history | Fit for PIGEON |
|---|---|---|
| Felucca | Undo for hand-edited steps, unsaved-load confirmation, MIDI timing fixes, aftertouch, optional ADPCM engine | Confirmations/undo and timing fixes first; assess ADPCM against existing codec before adding another |
| Melodee | Larger arrangements/pattern sets, per-pattern/section sounds, shared compact saves, MIDI Learn, clock/transport priority queues, Song Position; nightly free-take capture | Priority clock queues, range editing and free-take review; capture history already exists locally |
| JIANT | Clip launches recorded into rows, trig conditions, scene generation, safe start, USB input fixes | Jam/scene recording overlaps local 1.0; audit conditions and note ownership; borrow safe-start design |
| ChoralRoot | Better clock locking, USB host/BLE, coherent controls, grouped settings, per-drum mix/sends, CPU1 drum rendering | Stable clock, consistent controls and remembered settings; avoid importing its whole synth layer |
| X0X | Tap tempo, steadier delay tempo under jitter, timestamped taps, smoother reverb, render optimizations | Timestamped taps and transport ordering; DSP approaches require measurement in PIGEON |
| SLOOP | Non-clicking sample retrigger, held-note overdubs, kick-aware voice allocation, lost-note-off release, CPU1 hardening | High-value sample/voice tests; compare current behavior before claiming a new feature |
| Skiff | Note ranges/feel, entry sounds, stereo FX, timed MIDI out, stopped free takes, browser screen following | Range edits, clear song progress and screen mirroring; external MIDI-out is a separate scope decision |
| ZP12 | USB recording to selected pad, retakes reuse storage, no-packet prompt, independent monitor gain | Retake space reclamation and clearer input-state messages; PIGEON already records USB and monitors |
| Bubba | Dedicated slicer, automatic slices/sequence, scenes, direct mixer workflow | Optional slice-to-pattern workflow; internal resampling remains excluded by user preference |
| Optimist | Planned upgrade routes, bootloader preservation, screen mirror, device/web project exchange, compact configurable builds, SD experiments/mod | Preserve bootloader, exchange projects and mirror screen; SD requires hardware changes and a different storage plan |

Sources: each repository's collected commits/releases; useful entry points are
[Melodee releases](https://github.com/keremimo/melodee/releases),
[JIANT changelog](https://github.com/juanjiant-bit/JIANT/blob/main/CHANGELOG.md),
[ChoralRoot releases](https://github.com/Quixotic7/ChoralRootFM1/releases),
[SLOOP 2.8.3](https://github.com/isod89/sloop-fm1/releases/tag/v2.8.3),
[Skiff 2.5](https://github.com/illuminus5/skiff/releases/tag/v2.5),
[ZP12 retakes](https://github.com/zvenson/zp12/commit/8de7022f01),
[Optimist install routes](https://github.com/w0ts/optimist/commit/0352a1e2b9).

## Space and release-validation lessons

Melodee compressed all SRAM load images, reporting18,828 bytes saved in its
build; JIANT packs tables and reduces descriptor/font overhead; ChoralRoot moves
assets into resource regions. Gains are firmware-specific. A resource region
uses physical flash and may reduce PIGEON's sample bank. Compression or dead-code
removal is a better first candidate when the goal is preserving its 500 KiB bank.

If adding external resources, put them in the install package or verify their
installation explicitly. Melodee's rc.8 fixed package-only installs missing assets;
its migration can require two installs from older versions. JIANT also now detects
missing resources. A working custom website installer is insufficient when
Firmware Hub sends only the package.

Felucca fixed a loop-cost estimator that counted overlapping loop spans as
nested. PIGEON's outstanding `slice_render` budget failure might be affected by
the same class of issue, but that is a lead, not a diagnosis. Compare assembly
and old/new estimator results; retain measured audio gates rather than simply
raising the baseline.

Sources: [Melodee 64ee979](https://github.com/keremimo/melodee/commit/64ee979d25c820560c67ed75c4230d843fda1c19),
[Melodeerc.8](https://github.com/keremimo/melodee/releases/tag/v1.6.0-rc.8),
[Felucca 7fe8937](https://github.com/hugelton/Felucca/commit/7fe8937ea1c264f3f421dc55ef85040fe03d0e62).

## Suggested implementation order and acceptance evidence

1. Known-chip support, BUSY-safe flash, nested IRQ preservation and ownership
   checks, record cleanup. Host models: both known IDs and unknown refusal;
   late/stuck operations; nested interrupts; every page boundary and power cut;
   PIGEON sample/marker isolation.
2. Short/full identity handshake, informative progress, safe routing, whole-device
   backup/recovery links. Test legacy/new hosts, V15/V16 refusals, interrupted
   installs and same-version retries without changing the bootloader silently.
3. Read-only hardware report, checked power startup with safe-start path, cold and
   warm boot coverage. Test both flash variants and more than one physical FM1;
   include powered/charging/battery states and sustained load. No automatic
   voltage searching or untested PLL retuning.
4. Retake-space/input-state improvements, clock/transport priority and sample
   retrigger/held-note tests. Resolve the existing target-budget failure.
5. Only then evaluate CPU1, faster updater, compressed load images and optional
   UI/MIDI additions, with measured headroom and migration/recovery coverage.

Preserve GPL/MPL/MIT notices for any borrowed implementation and keep compatible
wire/storage formats where possible. No implementation or hardware acceptance is
implied by this review.
