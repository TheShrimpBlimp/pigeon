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

    # The page is the beta's own; the script is the public installer's, so there is one update procedure.
    script = re.search(r'<script type="module">\nimport .*?</script>', (HERE / "pigeon-installer.html").read_text(encoding="utf-8"), re.S)
    if not script:
        raise SystemExit("pigeon-installer.html: its script was not found; update make_beta.py")
    script = swap(script[0], "import { recordInstall } from '../pigeon/install-count.js';\n", "")      # test installs are not counted
    script = swap(script, "void recordInstall(meta.sha256,'installer');", "")
    script = swap(swap(script, "/*LIB*/", lib), "/*META*/", meta)
    html = (HERE / "pigeon-beta.html").read_text(encoding="utf-8")
    html = html.replace("{{TITLE}}", re.sub(r"^(\d+\.\d+)\.0-beta\.(\d+)$", r"\1 beta \2", version)).replace("{{VERSION}}", version)
    html = swap(html, "{{SCRIPT}}", script)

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
