# PIGEON USB Audio Fix • Boot 2

Unofficial prerelease for the M-VAVE FM-1 based on [TheShrimpBlimp's PIGEON v0.5.0-beta.1](https://github.com/TheShrimpBlimp/pigeon/tree/v0.5.0-beta.1). Original PIGEON by The Shrimp Blimp, based on Felucca. Firmware licensed under GPL-3.0-only. See LICENSE, LICENSING.md and the included asset notices.

On one FM-1 running m-bootloader 2.4-395e6cc, the tester confirmed clean USB sampling through saved playback and direct startup into PIGEON after power cycling. Wider hardware testing is pending. The display still reads **v0.5.0-usb-rc1**. Identify Boot 2 by the package hash.

* USB EP4 OUT uses RXMAXP 0xFF and a 256-byte receive buffer. The advertised 46-byte packet limit and PCM format stay unchanged.
* The application file checksum ends before writable KOPOOL3, retaining the 500 KiB sample layout. The v5 stub still verifies the commit marker and body. A file status of OK alone cannot verify the marker.
* The included local browser updater uses the selected MIDI ports initially and recognizes PIGEON during rediscovery. The upstream hosted loader is separate. Reconnection still depends on matching port names.

## Before installing

**Migration rewrites the first application sector containing the boot stub. Losing power during that step can require external recovery.** Keep a verified full flash backup and a separate full PIGEON session backup. Generic M-Flasher firmware writes can overwrite sample storage. Use the included PIGEON updater. Never force an unsupported update. This release was tested from USB RC1 only. Read docs/PIGEON_RECOVERY.md for compatibility and recovery before continuing.

1. Extract the release ZIP. Verify pigeon-usb-rc1-boot2.fwsc with PowerShell using Get-FileHash .\\pigeon-usb-rc1-boot2.fwsc. SHA-256 must match
   `cb66802e67d769af4b8fcad956af20d82d414d8bd402989dea3a4dd0a205eaf3`.
2. Fully charge the unit, use a direct USB data cable, keep the PC awake and disconnect other MIDI gear. Close other MIDI apps. Start in running PIGEON and stop playback and recording.
3. From the extracted directory run `py tools/pigeon_gui.py --port 8872 --no-open` with Python 3 on Windows or substitute python3 on Linux. Keep it running and open http://127.0.0.1:8872/pigeon/ in Chrome or Edge. Allow MIDI and SysEx. Select the correct FM-1 ports. Back up and verify the full session. Stop if detection or backup fails.
4. In Firmware update choose the verified file and select Back up and install firmware. Keep power and USB connected through verified restart. If interrupted or stalled, retain the exact message and consult the recovery guide before taking further action.
5. Check your saved work, cold boot, then try a short USB recording in spare space. Save and replay it, power cycle again and confirm normal startup.

## Source and checks

The release ZIP includes the corresponding source, local loader and license notices. See BUILDING.md for dependencies and build instructions. The tested package reused the RC1 executable and OTA loader, repacked with this revision of tools/fm1pkg_make.py. Build dates can affect binary hashes. The upstream README below the fork notice describes the original beta and links to upstream downloads. Use the fork release for Boot 2.
