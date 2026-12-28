# PIGEON 1.0: flash, startup and installer upgrades

Development source, reviewed 17 November 2026. These changes have not been
published or flashed by this task. The release beta's hardware acceptance does
not cover this candidate. Use the [both-chip hardware checklist](PIGEON_V10_HARDWARE_TEST.md)
before making physical compatibility claims.

## Implemented

- The app and update loader share recognition of the older Puya P25Q80
  (`0x856014`) and newer UC25HQ80 (`0xB36014`). Unknown IDs cannot program or
  erase flash. The USB identity and installer expose the detected ID.
- Flash requests validate capacity, ownership, RAM buffers and complete write
  ranges before mutating a page. Interrupt save/restore preserves the caller's
  state, including nested use. A stale CPU1 is held before app/loader RAM setup
  and reset paths; PIGEON still uses one CPU core.
- Erases/programs never deliberately return to XIP while the part reports BUSY.
  Late completions are successful and counted. A stuck operation resets the NOR
  and chip from RAM. USB receive servicing during page programming is retained.
- Update-record invalidation normally preserves neighboring data. Failed
  invalidation can still require a sector erase; cleanup failures are reported.
  The pinned recovery stub, marker ordering and sample layout are preserved.
- Checked stock V15 supply initialization replaces inherited bootloader supply
  assumptions. Failure is reported; a warm restart can skip the sequence until
  a cold power-on retries it. No clock retuning or overclocking was added.
- Read-only hardware diagnostics report supply/clock snapshots, flash ID,
  reset/crash state and late flash counters:
  `.venv/bin/python tools/fm1_install.py --info --diagnostics`.
  See [the protocol](../web/EDITOR_PROTOCOL.md#pigeon-hardware-diagnostics-development-command-111).
- The plain update handshake remains compatible with M-UPGRADE's short identity;
  newer hosts request the full identity and retain old-firmware fallback.
  Unknown reported chips are refused before UPGRADE. V16's incompatible boot-area
  route is explained instead of implying that an app-only update can install it.
- Device progress is accepted only from valid messages and is monotonic.
  Installation still requires loader confirmation and restarted identity
  verification. The installer does not infer hardware acceptance from a version
  label: its historical final-beta claim is tied to the exact accepted artifact.
- Candidate folders carry GPL/MPL notices and track hardware verification
  separately for each flash ID. A candidate output label does not change its
  embedded display version.

These changes adapt work from Felucca/felucca-bsp, Melodee, ChoralRoot, JIANT,
PERF-1 and X0X. Specific revisions and original authors/licenses are recorded in
[LICENSING.md](../LICENSING.md) and the source headers. The upstream comparison
is in [the review](FM1_UPSTREAM_REVIEW_2026-11-14.md).

## Target-budget correction

The target-cost checker now joins partially overlapping loop-entry spans while
retaining real nesting, and fails on missing artifacts/functions/budgets.

The remaining `slice_render` failure exposed an unsupported-track guard that
zeroed an additive mix buffer. It now deactivates the unsupported voice without
erasing audio already mixed. A regression test covers both retired track cases.
The compiled renderer has 512 instructions and estimated cost 241 against the
unchanged baseline 453. This is a static estimate, not a measured hardware CPU
percentage. No target baseline was raised.

## Local candidate

`build/releases/pigeon-1.0-hardware-dev/` contains the development package,
manifest, source hashes, license notices and hardware checklist. The manifest
records the actual embedded version separately from the output label. It is
not a public 1.0 release.

- App: 356,208 bytes.
- Interrupt-side data/BSS: 50,904 / 65,536 bytes.
- Pool: 355,492 / 376,832 bytes.
- Package: 612,166 bytes; update identity `FM-1_900`.
- Usable sample payload: 512,000 bytes (500 KiB).
- Pinned recovery stub remains version 5 and byte-for-byte unchanged.

Package SHA-256:
`683dade559749933f8975e4c0bf94a1f7b8400a6a78d914d4e88c3cf5de7e359`.

The candidate's manifest honestly records `host_suite_run: false`: the packaging
command was run without its optional suite flag. The separate validation run is
recorded below; do not rewrite the manifest to claim the packaging command ran
tests it did not run.

## Verification

Current verification logs are stored in `build/validation/2026-11-17/`.
The native/sanitizer recovery suite and Node web protocol tests pass. The full
product and bundled-installer browser checks are being completed; final results
will be recorded here before handoff.

Physical checks remain pending on **both** flash variants for this candidate.
The maintainer has only an older-chip unit. A newer-chip tester must establish
install/boot, full-power-cycle saved-data readback and a subsequent upgrade;
models and a SAVED message do not establish that result.

Faster negotiated sector transfers, compressed SRAM images, CPU1 audio and
automatic bootloader replacement are not part of this candidate.
