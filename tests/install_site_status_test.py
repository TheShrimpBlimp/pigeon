#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A development build must not inherit a released package's hardware sign-off."""
import runpy
from pathlib import Path
m=runpy.run_path(str(Path(__file__).resolve().parents[1]/'web/make_site.py'))
status=m['installer_release_status']
accepted='a6cbb4fbd80baa38eb99400bb4bef5ddd5d4167024a8342189a07bc6b8861bed'
assert 'hardware checklist completed' in status('0.5.0-beta.1',accepted)
for version,digest in [('0.5.0-beta.1','0'*64),('1.0-hardware-dev',accepted),('1.0-hardware-dev','0'*64)]:
    assert 'not established' in status(version,digest)
    assert 'hardware checklist completed' not in status(version,digest)
print('Installer status PASS: only the exact accepted beta inherits its hardware record')
