# PIGEON 1.0 flash compatibility acceptance

This checklist applies to the current development candidate, not the released
0.5 beta. Source support and host models cover both known 1 MiB flash parts.
**Neither chip has physical acceptance for this candidate yet.** The maintainer
has an older-chip unit; a newer-chip tester is still needed.

| Flash | App/loader source support | Host persistence model | Physical install/boot | Full power-cycle readback | Subsequent upgrade |
|---|---|---|---|---|---|
| Puya P25Q80, `0x856014` | Implemented | Pass | Pending | Pending | Pending |
| UC25HQ80, `0xB36014` | Implemented | Pass | Pending | Pending | Pending |

An instrument booting, producing sound or displaying SAVED does not establish
persistence. Returning to official firmware first does not make an older custom
firmware support the newer chip. These acceptance criteria follow the
[FM1 compatibility notice](https://www.reddit.com/r/MVaveFM1/comments/1xslwkb/note_fm1_thirdparty_firmware_flash_compatibility/).

## Record the exact instrument and candidate

For each tester, keep: flash ID, bootloader/version if known, previous firmware,
candidate SHA-256, host OS/installer, power source and the read-only diagnostics.
Identify the flash using M-Flasher's Device Info → Flash Chip, or a current
PIGEON candidate's `--info --diagnostics` report. Do not identify a chip by its
case/logo or assume a batch from the purchase date.

Keep a complete musical backup and a whole-device backup where available. The
latter preserves factory areas that a PIGEON project archive does not include.
Use the supported installation/recovery route for the firmware already running.
If an incompatible older firmware cannot save or start its update loader, use
the documented M-Flasher recovery route rather than overriding source checks.

## Required checks on each chip

1. Install the exact candidate and verify its restarted identity. Record the
   installer result and chip ID. Check a cold start and an ordinary warm restart.
2. Read diagnostics:
   `.venv/bin/python tools/fm1_install.py --info --diagnostics`.
   Record power status, supply snapshots, clock registers and reset/crash state.
   The normal candidate should report READY; FAILED/SKIPPED needs investigation.
3. Save a recognizable project: notes on both song tracks, drum steps, a changed
   tempo and a named slot. Load another slot and return to verify the save.
4. Load a known sample bank and save metadata/chops. Capture a short USB take,
   review and save it. Export a backup and keep the audio/bank CRCs as evidence.
5. Switch the FM1 fully off, remove USB power, then power it on again. Load the
   saved project and check the exact notes, tempo, metadata, drum kit and audio.
   Export/read back and compare the saved data/CRCs, not just the slot's name.
6. Upgrade again through the normal USB-MIDI route. A same-candidate reinstall
   checks retries; a later distinct candidate checks changed sectors. Verify
   restart and repeat the saved-project/audio readback after full power-off.
7. Check USB recording during page writes, monitor OFF/ON, cable removal and
   recovery from an interrupted transfer using the existing recovery procedure.
   Do not intentionally interrupt the initial boot-stub installation sector.
8. Exercise backup/restore and repeated saves under ordinary battery and USB
   operation. Keep diagnostics before/after: late completed writes are counted;
   resets, rejected takes, unexpected supply state or missing data are failures
   to investigate. No PLL retune or automatic bootloader replacement is involved.

Also complete the musical/monitor/capture checks in
[the 1.0 development notes](PIGEON_V10_DEVELOPMENT.md). Passing the chip matrix
does not validate all new musical controls, and the old beta's hardware sign-off
does not validate these changed startup/update paths.

## Evidence record

```text
Tester / date:
Flash ID:
Bootloader / previous firmware:
Candidate file / SHA-256:
Host OS / installer:
Install and cold/warm boot:
Saved project + sample/metadata readback after full power-off:
Subsequent upgrade and readback:
USB recording / backup / restore:
Diagnostics and exported backup locations:
Remaining failures or limits:
```

Only replace a physical Pending cell with Pass when evidence for that exact
candidate and chip is recorded. Do not advertise newer-chip hardware verification
or carry it into hub metadata based only on the shared-ID predicate or models.
