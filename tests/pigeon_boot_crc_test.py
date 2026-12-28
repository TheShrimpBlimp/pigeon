#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The boot file checksum must survive writes to the sample pool.

A bootloader that verifies app.bin (m-bootloader 2.x and later) refuses a unit whose
declared file covers KOPOOL3, as soon as a sample is saved there."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import fm1pkg_make as p

STUB = bytes(8) + p.STUB_SIG + (5).to_bytes(2, "little")
STUB += bytes(p.STUB_LEN - len(STUB))


def packed(size, seed):
    return bytearray(p.commit(STUB + bytes((i * seed + (i >> 7)) & 255 for i in range(size))))


a, b = packed(300000, 7), packed(352376, 13)
pool = p.KO_GROW_LO - 0x4120
assert p.APP_FILE_LEN == pool, "the boot file ends where the sample pool starts"
for image in (a, b):
    assert p.crc16(bytes(image[:p.APP_FILE_LEN])) == p.APP_CRC_FIXED
    image[pool:pool + 0x17000] = bytes(0x17000)          # a full KOPOOL3 of samples
    assert p.crc16(bytes(image[:p.APP_FILE_LEN])) == p.APP_CRC_FIXED, "samples changed the boot checksum"
    image[p.STUB_LEN + 5000] ^= 1
    assert p.crc16(bytes(image[:p.APP_FILE_LEN])) != p.APP_CRC_FIXED, "damaged firmware must be caught"
packed(p.FILE_COMP - p.STUB_LEN, 3)                      # the largest body that leaves the compensation bytes
try:
    packed(p.FILE_COMP - p.STUB_LEN + 4, 3)
except SystemExit:
    pass
else:
    raise AssertionError("a body over the compensation bytes was accepted")
print("Boot checksum: stable across sample writes, constant between builds, catches damage PASS")
