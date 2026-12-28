#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add the unlisted beta test installer to a website release:

  web/make_beta.py build/pigeon.fwsc SITE/dist/client SOURCE_COMMIT

Writes only SITE/dist/client/beta/: the installer page, the package, its licences, the controls guide and the source of
SOURCE_COMMIT. The public installer, package and pages stay as they are."""
import hashlib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

from make_site import HERE, product_of, strip_module

ROOT = HERE.parent
FIRMWARE = ("firmware", "tools", "assets", "build.sh", "build-sampler.sh")      # what a package is built from

NOTICE = """<section class="stage" style="border-color:#e0b45c"><h2>This is a test build</h2>
<p><strong>PIGEON {version} has not been tested on a real FM1.</strong> It is for testers who can live with problems, and it is not a public release. For normal use, install <a href="../webapp/installer/" target="_top">the public release</a>.</p>
<p>Before installing, save a complete recovery archive with the sample tool. To go back, install the public release over this one, then restore that archive.</p>
<p>The sample tool on this site is still the 0.5 version. Use it for backups and for loading samples. Do not edit a bank made with this test build there: it removes chop panning and refuses looping pads.</p>
<p>The newer 0xB36014 flash chip has never been tried with this build. The page shows your chip after you press Connect.</p></section>"""


def swap(text, old, new, count=1):
    if text.count(old) != count:
        raise SystemExit(f"pigeon-installer.html: expected {count} of {old[:70]!r}, found {text.count(old)}; update make_beta.py")
    return text.replace(old, new)


def main(pkg, site, revision):
    pkg, site = Path(pkg), Path(site)
    if not (site / "webapp/installer/index.html").is_file():
        raise SystemExit(f"{site} is not a website release (dist/client)")
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_9\d\d", product) or b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: not a PIGEON package")
    version = re.search(r'^#define FW_DISPLAY_VERSION "v([^"\n]+)"$', (ROOT / "firmware/src/project_identity.h").read_text(), re.M)[1]
    if subprocess.run(["git", "diff", "--quiet", revision, "--", *FIRMWARE], cwd=ROOT).returncode:
        raise SystemExit(f"the firmware here differs from {revision}: its source would not match the package")
    digest = hashlib.sha256(raw).hexdigest()
    meta = json.dumps({"version": version, "product": product, "pkg": f"firmware/pigeon-{version}.fwsc", "sha256": digest,
                       "releaseStatus": f"PIGEON {version}. Test build: software checks passed, not tested on hardware."})
    lib = "\n".join(strip_module((HERE / name).read_text(encoding="utf-8")) for name in ("fm1pkg.js", "fm1ota.js", "fm1backup.js"))

    html = (HERE / "pigeon-installer.html").read_text(encoding="utf-8")
    html = swap(html, "<title>PIGEON · USB MIDI firmware installer</title>",
                f'<meta name="robots" content="noindex, nofollow, noarchive"><title>PIGEON {version} · beta test installer</title>')
    html = swap(html, "PIGEON / USB SETUP</p><h1>PIGEON</h1>", "PIGEON / BETA TEST</p><h1>PIGEON 1.0 beta 1</h1>" if version == "1.0.0-beta.1"
                else f"PIGEON / BETA TEST</p><h1>PIGEON {version}</h1>")
    html = swap(html, '<section class="stage"><h2><span class="stage-number">01</span>',
                NOTICE.format(version=version) + '\n<section class="stage"><h2><span class="stage-number">01</span>')
    html = swap(html, ">Download this package</a>", f'>Download this package</a> · <a href="firmware/pigeon-source-{version}.tar.gz" download>Source</a>')
    html = swap(html, "This release includes a recovery boot stub", "This build includes a recovery boot stub")
    # Test installs stay out of the public counter.
    html = swap(html, "import { recordInstall } from '../pigeon/install-count.js';\n", "")
    html = swap(html, "void recordInstall(meta.sha256,'installer');", "")
    html = swap(html, "Successful installs send an anonymous completion event to PIGEON’s counter. No sample data or device identity is sent. Offline reports wait until you reconnect.",
                "Test installs are not counted, and nothing is sent.")
    # One folder deep, not two; the guide and the licences are the test build's own.
    html = swap(html, "../../guide/PIGEON_CONTROLS.md", "PIGEON_CONTROLS.md")
    html = swap(html, "../../firmware/LICENSING.md", "firmware/LICENSING.md")
    html = html.replace("../pigeon/", "../webapp/pigeon/").replace("../../", "../")
    html = swap(html, "/*LIB*/", lib)
    html = swap(html, "/*META*/", meta)

    out = site / "beta"
    shutil.rmtree(out, ignore_errors=True)
    fw = out / "firmware"
    fw.mkdir(parents=True)
    (out / "index.html").write_text(html, encoding="utf-8")
    shutil.copy(ROOT / "docs/PIGEON_CONTROLS.md", out)
    shutil.copy(pkg, fw / f"pigeon-{version}.fwsc")
    for doc in ("LICENSE", "LICENSING.md"):
        shutil.copy(ROOT / doc, fw)
    shutil.copytree(ROOT / "LICENSES", fw / "LICENSES")
    subprocess.run(["git", "archive", "--format=tar.gz", "--prefix=pigeon/", "-o", str((fw / f"pigeon-source-{version}.tar.gz").resolve()), revision],
                   cwd=ROOT, check=True)
    print(f"beta: {out}: PIGEON {version}, {len(raw)} B, {product}, sha256 {digest}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
