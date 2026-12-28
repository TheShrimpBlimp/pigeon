#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add the unlisted beta test installer and sample tool to a website release:

  web/make_beta.py build/pigeon.fwsc SITE/dist/client SOURCE_COMMIT

Writes only SITE/dist/client/beta/: the installer page, the 1.0 sample tool, the package, its licences, the controls guide and the source of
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


def edit(path, *pairs):
    text = path.read_text(encoding="utf-8")
    for old, new in pairs:
        text = swap(text, old, new)
    path.write_text(text, encoding="utf-8")


def sample_tool(out, title):
    """The sample tool of this checkout, in beta/webapp/pigeon/. It is on the public tool's origin, so it gets a library and an
    offline cache of its own: neither tool may replace what the other one keeps."""
    tool = out / "webapp/pigeon"
    shutil.copytree(HERE / "pigeon", tool, ignore=shutil.ignore_patterns("test*.mjs", ".DS_Store", "__pycache__"))
    for name in ("fm1backup.js", "ko_bank.js", "fm1pkg.js", "fm1ota.js"):
        shutil.copy(HERE / name, out / "webapp")
    for name in ("footer.css", "footer.js", "header.css"):
        shutil.copy(HERE / name, out)
    edit(tool / "app.js", ('indexedDB.open("pigeon-library", 1)', 'indexedDB.open("pigeon-beta-library", 1)'))
    edit(tool / "bank-handoff.js", ("indexedDB.open('pigeon-library',1)", "indexedDB.open('pigeon-beta-library',1)"))
    text = (tool / "sw.js").read_text(encoding="utf-8")
    text, n = re.subn(r'const CACHE = "pigeon-library-(v\d+)";', r'const CACHE = "pigeon-beta-library-\1";', text)
    if n != 1:
        raise SystemExit("sw.js: its cache name was not found; update make_beta.py")
    (tool / "sw.js").write_text(swap(text, 'name.startsWith("pigeon-library-")', 'name.startsWith("pigeon-beta-library-")'), encoding="utf-8")
    (tool / "install-count.js").write_text("// The beta does not count installs.\nexport async function recordInstall() {}\n"
                                           "export async function flushInstallCounts() {}\n", encoding="utf-8")
    edit(tool / "manifest.webmanifest", ('"PIGEON FM1 Sampler"', '"PIGEON FM1 Sampler beta"'), ('"short_name": "PIGEON"', '"short_name": "PIGEON beta"'))
    # The emulator on the site is the public one: it neither has 1.0's sound nor sees this library, so its button is hidden.
    html = (tool / "index.html").read_text(encoding="utf-8")
    html, n = re.subn(r"<title>.*?</title>", f'<meta name="robots" content="noindex, nofollow, noarchive"><title>PIGEON {title} · sample tool</title>', html, flags=re.S)
    html, m = re.subn(r'<nav aria-label="Main">.*?</nav>', '<nav aria-label="Main"><a href="../../">Installer and tutorial</a>'
                      '<a href="../../PIGEON_CONTROLS.md">Controls</a><a href="../../../webapp/pigeon/">Public sample tool</a></nav>', html, flags=re.S)
    if (n, m) != (1, 1):
        raise SystemExit("the sample tool's title or navigation was not found; update make_beta.py")
    html = swap(html, "PIGEON 0.5 CANDIDATE / M-VAVE FM1", f"PIGEON {title} / M-VAVE FM1")
    html = swap(html, "PIGEON / FM1 SAMPLER FIRMWARE", f"PIGEON {title} / TEST BUILD")
    html = swap(html, '<button id="open-emulator" data-bank>', '<button id="open-emulator" data-bank style="display:none">')
    html = html.replace('href="../../webapp/emu/"', 'href="../../../webapp/emu/"').replace('href="../../webapp/pigeon/"', 'href="./"')
    (tool / "index.html").write_text(html, encoding="utf-8")


def main(pkg, site, revision):
    pkg, site = Path(pkg), Path(site)
    if not (site / "webapp/installer/index.html").is_file():
        raise SystemExit(f"{site} is not a website release (dist/client)")
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_9\d\d", product) or b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: not a PIGEON package")
    version = re.search(r'^#define FW_DISPLAY_VERSION "v([^"\n]+)"$', (ROOT / "firmware/src/project_identity.h").read_text(), re.M)[1]
    if subprocess.run(["git", "diff", "--quiet", revision, "--", *FIRMWARE, "web/pigeon", "web/fm1ota.js"], cwd=ROOT).returncode:
        raise SystemExit(f"the firmware here or the sample tool differs from {revision}: the source would not match")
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
    title = re.sub(r"^(\d+\.\d+)\.0-beta\.(\d+)$", r"\1 beta \2", version)
    html = html.replace("{{TITLE}}", title).replace("{{VERSION}}", version)
    html = swap(html, "{{SCRIPT}}", script)

    out = site / "beta"
    shutil.rmtree(out, ignore_errors=True)
    fw = out / "firmware"
    fw.mkdir(parents=True)
    (out / "index.html").write_text(html, encoding="utf-8")
    shutil.copy(ROOT / "docs/PIGEON_CONTROLS.md", out)
    sample_tool(out, title)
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
