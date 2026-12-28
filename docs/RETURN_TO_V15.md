# Going back to the official firmware (V15)

You need a computer, a USB **data** cable and a fully charged FM-1. Allow a few minutes and
do not unplug it while it writes.

## 1. Save your work

Open the [sample tool](https://theshrimpblimp.com/pigeon/webapp/pigeon/) and save a full recovery archive. Official
firmware cannot read PIGEON samples or projects. With
[M-Flasher](https://github.com/jvitkauskas/m-flasher) you can also save the whole flash; that is
the only backup that brings back everything, including the official presets from before PIGEON.

## 2. Install V15

Get the unmodified `FM-1.fwsc` for V15 from M-VAVE. Its SHA-256 must be
`db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a`. A V16 file has the same
name, so check it.

Pick one way:

- **M-Flasher.** Connect the running FM-1 and press DOWNLOAD MODE. If it does not find the port,
  hold OCT- and OCT+ together for five seconds. Restore a whole-flash backup made on V15, or
  install the V15 file.
- **Command line.** `python3 tools/fm1_install.py FM-1.fwsc` from this repository. It accepts
  only that exact file.

An official file does not contain PIGEON's recovery stub. If the write is cut off, use M-Flasher
or [MvaveFM1Unbricker](https://github.com/Quixotic7/MvaveFM1Unbricker).

## 3. If presets look garbled

V15 may read what other firmware left in its preset area. Use **System > Reset Patches** on the
FM-1. This erases the presets stored on it. A whole-flash backup from V15 avoids the problem.

## Going to V16 or Baud Girl

Install V15 first, then use M-VAVE's updater or Baud Girl's installer. Both need a boot area or
an image size that PIGEON's app-only updater does not write.

## Going from V16 to PIGEON

Go back to V15 first. V16 stores presets in a different layout, so save a whole-flash backup
before you do.
