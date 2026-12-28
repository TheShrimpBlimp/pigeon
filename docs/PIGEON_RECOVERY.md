# PIGEON update safeguards and recovery

Adapted from ChoralRoot FM-1 by Quixotic7 and the ChoralRoot contributors:
https://github.com/Quixotic7/ChoralRootFM1 (GPL-3.0-only).
Reference revision: aa5875af20e3046ee161f988c5d91d3ae66d0c74.

## Before installing

Charge the FM1 fully. Use a USB data cable directly to the computer, without a
hub; keep the computer awake. When coming from another custom firmware, use
[TransitFM1](https://quixotic7.github.io/TransitFM1/) as the stopover before
installing PIGEON. TransitFM1 0.1.4 documents device tests; consult its current compatibility notes. Follow its supported-source
instructions and documented alternatives if your firmware is refused. Back up your instrument and keep it connected
until the installer verifies the restarted identity.

Browser and command-line installers read the running firmware's INFO text,
because FM-1_9xx identities are shared by forks. Stock V1–V99, PIGEON, Felucca
1.0 or later, Melodee, and ChoralRoot are recognized update sources. Sloop,
FM-1_000 rescue mode, Felucca 0.x/beta builds, missing INFO on a 9xx identity,
and unknown firmware are refused before the update command. Follow the source
firmware’s supported transition path first; TransitFM1 also checks compatibility. CLI --force overrides this refusal
and is explicitly unsafe. A checksum-verified official V15 return remains possible.

## 0.5 sample-layout checks

The 0.5 candidate appends `0x5F000–0x60000` as sample space, giving 500 KiB
usable. Existing sample addresses and the version-5 stub stay unchanged. The
body must now end below `0x5F000`, with a build-enforced 4 KiB growth reserve.
OTA rejects an older pool descriptor before staging if the bank uses the added
tail (result -17). Export and replace it with a bank that fits the older layout
before downgrading. See [flash layout](PIGEON_FLASH_LAYOUT.md).

## v0.3 recovery stub version 5

v0.3 uses ChoralRoot’s boot-stub design, adapted to PIGEON’s
sample storage boundaries. This describes the published v0.3 package. Flash 0x4120–0x4fff contains the pinned stub;
the app starts at 0x5000. Flash sector 0x76000 holds the commit marker at
0x76fe0. The app body must end at or before 0x60000; the additional sample extent
occupies 0x60000–0x76000. The KOPOOL2 boundary stays 0x78000. Existing sample
extents, metadata, projects and settings retain their physical addresses. The
new extent is appended logically, with a KOPOOL3 descriptor alongside KOPOOL2.
Stub version 5 restores the plaintext window before reading the unchanged
boot marker after the running application has exposed the expanded sample pool.
Changing from an older stub rewrites sector 0x4000 and renews the first-sector
protection gap described below. Do not infer physical recovery safety from
simulated interrupted-write tests.

The loader checks the complete package before erasing, invalidates the commit
marker before changing any other sector, and writes its marker sector last.
The marker contains body length, body CRC-32, and marker CRC-32. The application
directory CRC-16 is compensated to a fixed value so the first sector stays
identical between builds with the same stub. Valid staged loaders remain stored
at 0xe0000 after a successful update.

If the body is incomplete, the stub hands off to that staged loader on the next
power-on. Reconnect and run the installer to finish the update. Hold OCT- alone
while switching on to request recovery; holding both OCT keys retains calibration.
Three short LED flashes indicate loader handoff. A missing/invalid loader or a
repeated failed handoff falls back to ROM USB boot (one long flash).
For a dark instrument exposing WL82 UBOOT1.00, see Quixotic7's recovery project:
https://github.com/Quixotic7/MvaveFM1Unbricker.

The first installation of this stub, or a change to its bytes, rewrites sector
0x4000 and has an unprotected window. Fully charge the instrument and keep the
cable connected. Installing older firmware or stock removes this protection.
This is recovery support, not a guarantee against every cause of an unbootable
instrument. Device power-cycle recovery and the OCT- gesture require physical
FM1 verification; host tests and target compilation cannot establish those results.

The stub is pinned in firmware/stub/stub.lock. Intended stub changes require a
version bump and FM1_STUB_LOCK=update when building, with the renewed first-sector
window documented in release notes. No hardware is flashed by the build or tests.

## Installing from m-bootloader's MIDI mode

The web installer works with [m-bootloader](https://github.com/jvitkauskas/m-bootloader)'s
MIDI mode, which answers as `ota-FM-1_900` on a port called "FM-1 Update". That mode writes
every sector of the package, including the blank ones, so it **erases the sample bank between
0x5F000-0x76000 and 0x78000-0x92000** (196 KiB). PIGEON's own update loader leaves those
sectors alone. To keep samples, update from running PIGEON. If PIGEON no longer starts,
install from MIDI mode and restore your last recovery archive. The installer warns first.
This is checked against a model of the documented protocol, not on an instrument.

## Returning to the official firmware

See [Going back to V15](RETURN_TO_V15.md).

## 1.0 development: flash compatibility and diagnostics

The development app and update loader recognize both known 1 MiB flash parts:
Puya P25Q80 (`0x856014`) and UC25HQ80 (`0xB36014`). Unknown parts remain read-only.
This does not increase the sample bank or establish physical compatibility by
itself. Both-chip host models pass; the current candidate still needs device
checks on each chip. The maintainer currently has only the older part.

Use `tools/fm1_install.py --info --diagnostics` to read the current PIGEON
candidate's chip ID, power-startup status, clock registers, supply snapshots,
reset/crash state and late flash operations. The command performs no flash writes.
Older firmware may not expose the report; M-Flasher's Device Info / Flash Chip
is another way to identify the part. A previous release's acceptance record
cannot validate this candidate.

Late flash operations are allowed to finish before execution returns to flash.
An operation that remains busy at the extended bound resets the NOR and chip
from RAM. PIGEON retains its USB receive service during page programming.

The candidate's checked stock-power startup leaves the clock unchanged. If
startup fails, the next warm start skips the supply sequence; diagnostics report
FAILED or SKIPPED, and the UI reports safe start. A full power-on retries it.
This fallback is not a substitute for validating the startup on real devices.

The app-only updater refuses stock V16's different boot-area layout. Follow
M-VAVE's updater or M-Flasher's documented route when a boot-area change is
required, keeping a whole-device backup. A stock V15/V16 detour does not add
new-chip support to an older custom firmware. PIGEON does not install or replace
m-bootloader automatically.

Follow the [1.0 hardware matrix](PIGEON_V10_HARDWARE_TEST.md) for installation,
full-power-cycle save readback and subsequent upgrades on each chip type.

## Boot checksum and m-bootloader

Up to 0.5.0-beta.1 the application's declared boot file covered the KOPOOL3 sample
extent. The stock bootloader does not check that file, but
[m-bootloader](https://github.com/jvitkauskas/m-bootloader) 2.x and later does, so
saving samples there could make it report a damaged or incomplete application.
The boot file now ends at 0x5F000, before the sample pool. The stub still checks
the commit marker and the whole body.

The directory entry changed, so the **first update to a build with this fix rewrites
sector 0x4000 once** and renews the short first-sector gap described above. Later
updates with the same stub leave that sector alone. Back up first, fully charge the
instrument and keep the cable connected. Contributed by
[tinmadetongs](https://github.com/tinmadetongs/pigeon), who reported clean USB
sampling and normal cold starts on one FM-1 with m-bootloader 2.4.
