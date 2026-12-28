#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Install a Felucca package (.fwsc) on an FM-1 over USB-MIDI.

The same update as the web installer (web/fm1ota.js): step 1, the
running firmware reads parts of the package and starts the update loader;
step 2, the loader reads the whole package and writes it. In both steps the
device asks (SysEx read requests on the logical image) and we answer. Then
the FM-1 restarts and the installed identity is checked.

  fm1_install.py PACKAGE.fwsc [--port NAME] [--yes] [--force]
  fm1_install.py FM-1.fwsc            (the official V15 file: back to the stock firmware)
  fm1_install.py --info [--port NAME]

If the FM-1 is still in update mode (an earlier install was cut off), the
install finishes the write. Needs mido with python-rtmidi.

Exit codes: 0 done, 1 cancelled or other error, 2 bad arguments or package,
3 FM-1 not found, 4 connection lost or the device stopped, 5 timeout (no
loader / no restart), 6 wrong model or restart identity, 8 unsupported source firmware.
"""
import argparse
import hashlib
import queue
import re
import sys
import time

HS_QUERY = bytes([0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7])
UPGRADE = bytes([0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7])
FINISH_CHECK, FINISH_WRITE = 0xE0000000, 0xF0000000
MAXDATA = 512
BLOCKS, BLK, KEEP = 20, 0x30, 0x2F
LOADER_MARK = b"FELUCCA-LOADER-1"
# the unmodified official FM-1 V15 (FM-1.fwsc from M-VAVE): returning to it is allowed without --force,
# as the web installer's "Return to official V15" (web/fm1pkg.js validateStockPackage)
STOCK_V15_SHA256 = "db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a"
PORT_RE = re.compile(r"fm-1|felucca|pigeon|melodee|choralroot|ota|composite|sinco|usb-midi", re.I)   # never probe other gear

# seconds; the tests shorten them
DELAY = {"open": 0.3, "start": 2.0, "reply": 0.01, "loader": 3.0, "reboot": 3.0, "retry": 1.0,
         "poll": 1.0, "hs": 1.0, "idle_check": 8.0, "idle_write": 180.0,
         "wait_loader": 30.0, "wait_reboot": 40.0}

EXIT = {"usage": 2, "badpkg": 2, "notfound": 3, "model": 6, "lost": 4, "stopped": 4, "badreq": 4,
        "noloader": 5, "noreturn": 5, "mismatch": 6, "unsafe": 8}


class InstallError(Exception):
    def __init__(self, code, msg):
        super().__init__(msg)
        self.code = code


# ------------------------------------------------------------ wire format ---

def pack7(data):
    out, acc, nb = [], 0, 0
    for b in data:
        acc |= b << nb
        nb += 8
        while nb >= 7:
            out.append(acc & 0x7F)
            acc >>= 7
            nb -= 7
    if nb:
        out.append(acc & 0x7F)
    return bytes(out)


def unpack7(s):
    out, acc, nb = [], 0, 0
    for b in s:
        acc |= (b & 0x7F) << nb
        nb += 7
        while nb >= 8:
            out.append(acc & 0xFF)
            acc >>= 8
            nb -= 8
    return bytes(out)


def response(addr, data, fl=0):
    n = len(data)
    body = bytearray([0x00, 0x59, 0x30, (n + 8) & 0xFF, ((n + 8) >> 8) & 0xFF, 0, fl])
    body += addr.to_bytes(4, "little") + bytes([n & 0xFF, (n >> 8) & 0xFF, 0]) + bytes(data)
    body.append(~sum(body[6:]) & 0xFF)
    return b"\xF0" + pack7(body) + b"\xF7"


def parse_request(pkt):
    """-> (flags, addr, len) or None"""
    if len(pkt) < 2 or pkt[0] != 0xF0 or pkt[-1] != 0xF7:
        return None
    u = unpack7(pkt[1:-1])
    if len(u) != 15 or u[:3] != b"\x00\x59\x30" or ~sum(u[6:14]) & 0xFF != u[14]:
        return None
    return u[6], int.from_bytes(u[7:11], "little"), int.from_bytes(u[11:14], "little")


class Identity:
    def __init__(self, text, model, version, flash_id=0):
        self.text, self.model, self.version = text, model, version
        self.flash_id = flash_id

    @property
    def loader(self):
        return self.model.lower().startswith("ota-")


def printable(b):
    """bytes from the device as text for the terminal: printable ASCII only (no escape sequences)"""
    return "".join(chr(c) if 32 <= c < 127 else "?" for c in b)


def parse_identity(pkt):
    if len(pkt) < 2 or pkt[0] != 0xF0 or pkt[-1] != 0xF7:
        return None
    d = unpack7(pkt[1:-1])
    if len(d) != 34 or d[:3] != b"\x00\x59\x11":
        return None
    # Retain older stock-compatible identity frames with zero length/check byte.
    legacy = d[3:6] == bytes(3) and d[33] == 0
    if not legacy and (d[3:6] != bytes([27,0,0]) or (~sum(d[6:33]) & 255) != d[33]):
        return None
    txt = printable(d[6:33].split(b"\0",1)[0])
    m = re.fullmatch(r"([^_]+)_(\d+)", txt)
    return Identity(txt, m[1], int(m[2]), int.from_bytes(d[30:33],"big")) if m else None


# --------------------------------------------------------------- package ---

def product_of(raw):
    """the package identity ("FM-1_906"): one marker byte after each of the first 20 blocks"""
    if len(raw) < BLOCKS * BLK:
        raise InstallError("badpkg", "not an FM-1 package (too short)")
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


def logical_image(raw):
    """the image the device reads during an update: the package without the 20 marker bytes"""
    out = bytearray()
    for i in range(BLOCKS):
        out += raw[i * BLK:i * BLK + KEEP]
    return bytes(out + raw[BLOCKS * BLK:])


def model_of(text):
    return text.split("_")[0].removeprefix("ota-")


# Compatibility policy adapted from ChoralRoot FM-1 contributors (GPL-3.0-only).
# https://github.com/Quixotic7/ChoralRootFM1
RECOVERY_URL = "https://github.com/Quixotic7/MvaveFM1Unbricker"
REFUSE_REASON = "ChoralRoot reports failed installs over Sloop and old Felucca betas. This firmware is not recognized as a supported PIGEON update source."


def classify_firmware(identity, info):
    """-> (verdict "allow" | "refuse" | "loader", kind, name)"""
    m = re.fullmatch(r"(ota-)?([^_]+)_(\d+)", identity or "", re.I)
    v = (info or "").strip()
    if not m:
        return "refuse", "unknown", f"an unknown firmware ({identity or 'no identity'})"
    if m[1]:
        return "loader", "loader", identity
    num = int(m[3])
    if m[2] != "FM-1":
        return "refuse", "unknown", identity
    if 1 <= num < 100:
        return "allow", "stock", f"the official M-VAVE firmware ({identity})"
    if num == 0:
        return "refuse", "sloop", "Sloop's rescue mode (FM-1_000)"
    if num < 900:
        return "refuse", "unknown", f"an unknown firmware ({identity})"
    if re.match(r"pigeon\b", v, re.I):
        return "allow", "pigeon", v
    if re.match(r"choralroot\b", v, re.I):
        return "allow", "choralroot", v
    if re.match(r"melodee\b", v, re.I):
        return "allow", "melodee", f"Melodee ({v[8:]})"
    if re.search(r"sloop", v, re.I):
        return "refuse", "sloop", "Sloop"
    f = re.fullmatch(r"felucca\s+(v)?(\d+)\.(\d+)(\S*)", v, re.I)
    # Felucca 1.0 and later: "v1.0", "v1.0.1", "v1.1-rc1" (build.py "v" + release); the 0.x betas: "0.9-BETA", "0.5 BETA"
    if f and int(f[2]) >= 1 and not re.search(r"beta", v, re.I) and (f[1] or not f[4]):
        return "allow", "felucca", f"Felucca {f[1] or 'v'}{f[2]}.{f[3]}{f[4]}"
    if re.match(r"felucca\b", v, re.I):
        return "refuse", "felucca-beta", f"a Felucca beta or a firmware based on one ({v})"
    if v:
        return "refuse", "unknown", f"an unknown firmware ({identity}, {v})"
    return "refuse", "unknown", f"an unknown Felucca-based firmware ({identity})"


def refusal_text(name):
    return (f"Installing over {name} is not supported: {REFUSE_REASON} "
            "Use TransitFM1 as the intermediate firmware: https://quixotic7.github.io/TransitFM1/ . "
            "Follow its supported-source instructions; if refused, follow its documented alternative route. "
            f'If an FM-1 is already dark (black screen, a "WL82 UBOOT1.00" USB disk): {RECOVERY_URL}')


def firmware_info(link):
    """Read-only editor INFO; absent or malformed replies remain unidentified."""
    link.drain()
    if not link.send(bytes([240, 125, 70, 76, 1, 247])):
        return None
    end = time.monotonic() + 1.2
    while time.monotonic() < end:
        p = link.read(end - time.monotonic())
        if p is None:
            break
        if len(p) >= 30 and p[:5] == bytes([240,125,70,76,1]) and p[-1] == 247:
            return printable(p[5:29].split(b"\0",1)[0]).strip()
    return None


def hardware_info(link):
    """Read-only PIGEON command 111; only call after identifying PIGEON."""
    link.drain()
    if not link.send(bytes([240,125,70,76,111,247])):
        return None
    end = time.monotonic() + 1.2
    while (left := end - time.monotonic()) > 0:
        pkt = link.read(left)
        if pkt is None:
            break
        if len(pkt) != 82 or pkt[:6] != bytes([240,125,70,76,111,1]) or pkt[-1] != 247:
            continue
        payload = pkt[6:-1]
        if any(b > 127 for b in payload) or any(payload[i] > 15 for i in range(4,len(payload),5)):
            continue
        v = [sum(payload[i+j] << (7*j) for j in range(5)) for i in range(0,75,5)]
        return dict(zip(("flash_id","power_status","clock_source","pll_multiplier_register","clock_dividers",
                         "rails_before","rails_after","p33_reset","reset_source","p33_timeouts",
                         "late_erases","late_programs","last_crash_pc","last_crash_debug","cpu1_control"),v))
    return None


# ------------------------------------------------------------------ MIDI ---

class MidoLink:
    """one MIDI in/out pair with a SysEx queue"""

    def __init__(self, backend, in_name, out_name):
        import mido
        self.backend, self.name, self.mido = backend, in_name, mido
        self.q = queue.Queue()
        self.inp = mido.open_input(in_name, callback=self._rx)
        try:
            self.out = mido.open_output(out_name)
        except Exception:
            self.inp.close()
            raise
        time.sleep(DELAY["open"])   # CoreMIDI may drop a message sent just after opening

    def _rx(self, msg):
        if msg.type == "sysex":
            self.q.put(bytes([0xF0, *msg.data, 0xF7]))

    @property
    def lost(self):
        return self.name not in self.backend.input_names()

    def send(self, pkt):
        try:
            self.out.send(self.mido.Message("sysex", data=pkt[1:-1]))
            return True
        except Exception:
            return False

    def read(self, timeout):
        try:
            return self.q.get(timeout=max(timeout, 0))
        except queue.Empty:
            return None

    def drain(self):
        while not self.q.empty():
            self.q.get_nowait()

    def close(self):
        for p in (self.inp, self.out):
            try:
                p.close()
            except Exception:
                pass


class MidoBackend:
    def __init__(self):
        import mido
        self.mido = mido

    def input_names(self):
        return list(dict.fromkeys(self.mido.get_input_names()))

    def output_names(self):
        return list(dict.fromkeys(self.mido.get_output_names()))

    def open(self, in_name, out_name):
        return MidoLink(self, in_name, out_name)


def pair_output(name, outs):
    if name in outs:
        return name
    base = re.sub(r"\s+\d+$", "", name)     # Windows numbers each port
    same = [o for o in outs if re.sub(r"\s+\d+$", "", o) == base]
    if len(same) == 1:
        return same[0]
    return outs[0] if len(outs) == 1 else None


# --------------------------------------------------------------- updater ---

class Device:
    def __init__(self, link, ident, name):
        self.link, self.id, self.name = link, ident, name


def handshake(link, tries=3):
    link.drain()
    for _ in range(tries):
        if not link.send(HS_QUERY):
            return None
        end = time.monotonic() + DELAY["hs"]
        while (left := end - time.monotonic()) > 0:
            p = link.read(left)
            if p is None:
                break
            ident = parse_identity(p)
            if ident:
                if not ident.loader and re.fullmatch(r"[^_]+_\d{3}", ident.text):
                    full_query = b"\xF0" + pack7(bytes([0,0x59,0x11,1,0,0,1,0xFE])) + b"\xF7"
                    if link.send(full_query):
                        full_end = time.monotonic() + min(DELAY["hs"],0.6)
                        while (left := full_end - time.monotonic()) > 0:
                            pkt = link.read(left)
                            if pkt is None:
                                break
                            full = parse_identity(pkt)
                            if full and full.model == ident.model and full.text.startswith(ident.text):
                                return full
                return ident
    return None


class Updater:
    def __init__(self, backend, port=None):
        self.backend = backend
        self.port = port

    def candidates(self, only_port):
        names = self.backend.input_names()
        if self.port:
            mine = [n for n in names if self.port.lower() in n.lower()]
            if only_port:
                return mine
            return mine + [n for n in names if n not in mine and PORT_RE.search(n)]
        return [n for n in names if PORT_RE.search(n)]

    def find(self, want=None, only_port=True):
        """the first matching port that answers the handshake (and want(identity))"""
        outs = self.backend.output_names()
        for name in self.candidates(only_port):
            out = pair_output(name, outs)
            if not out:
                continue
            try:
                link = self.backend.open(name, out)
            except Exception:
                continue
            ident = handshake(link, 2)
            if ident and (want is None or want(ident)):
                return Device(link, ident, name)
            link.close()
        return None

    def wait_for(self, want, secs):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            dev = self.find(want, only_port=False)
            if dev:
                return dev
            time.sleep(DELAY["retry"])
        return None

    def serve(self, link, image, finish, idle, progress, device_progress=None):
        """answer read requests until the device asks for `finish`; -> (served, finished, lost)"""
        served, last, device_percent = 0, time.monotonic(), -1
        while True:
            pkt = link.read(DELAY["poll"])
            if pkt is None:
                if link.lost:
                    return served, False, True
                if time.monotonic() - last > idle:
                    return served, False, False
                continue
            d = unpack7(pkt[1:-1]) if len(pkt)>2 and pkt[0]==240 and pkt[-1]==247 else b""
            if len(d)==11 and d[:6]==bytes([0,89,0x32,4,0,0]) and (~sum(d[6:10])&255)==d[10]:
                done,total=int.from_bytes(d[6:8],"little"),int.from_bytes(d[8:10],"little")
                if total and done<=total:
                    last=time.monotonic()
                    percent=done*100//total
                    if percent>device_percent:
                        device_percent=percent
                        if device_progress:device_progress(percent)
                continue
            r = parse_request(pkt)
            if not r:
                continue
            fl, addr, n = r
            last = time.monotonic()
            if addr in (FINISH_CHECK, FINISH_WRITE):
                link.send(response(addr, b"success\0"))
                if addr == finish:
                    return served, True, False
                continue
            if n > MAXDATA or addr + n > len(image):
                raise InstallError("badreq", f"the device asked for {addr:#x}+{n}, outside the package")
            time.sleep(DELAY["reply"])
            if not link.send(response(addr, image[addr:addr + n], fl)):
                return served, False, True
            served += 1
            if device_percent < 0:
                progress(served, addr + n)

    def check(self, dev, image, step):
        """step 1: the running firmware checks the package and starts the loader"""
        step("start", dev.id.text)
        dev.link.send(UPGRADE)
        time.sleep(DELAY["start"])
        served, finished, lost = self.serve(dev.link, image, FINISH_CHECK, DELAY["idle_check"],
                                            lambda k, end: step("check", k))
        dev.link.close()
        if not finished:
            raise InstallError("lost" if lost else "stopped",
                               f"the FM-1 {'was disconnected' if lost else 'stopped answering'} after "
                               f"{served} requests; application installation was not confirmed. "
                               "Update staging may have changed. Reconnect and check the device before retrying.")
        step("loader")
        time.sleep(DELAY["loader"])
        ota = self.wait_for(lambda i: i.loader, DELAY["wait_loader"])
        if not ota:
            raise InstallError("noloader", "the update loader did not appear. Replug the USB cable and "
                                           "run the install again: the FM-1 stays in update mode until it is done")
        return ota

    def write(self, ota, image, step):
        """step 2: the loader reads and writes the whole package, then restarts"""
        step("write", 0)
        ota.link.send(UPGRADE)
        time.sleep(DELAY["start"])
        served, finished, lost = self.serve(ota.link, image, FINISH_WRITE, DELAY["idle_write"],
                                            lambda k, end: step("write", min(99, end * 100 // len(image))),
                                            lambda percent: step("device-progress",percent))
        ota.link.close()
        if not finished:
            raise InstallError("lost" if lost else "stopped",
                               f"the loader {'was disconnected' if lost else 'stopped answering'} after "
                               f"{served} requests. Replug the USB cable and run the install again to finish")
        step("write", 100)

    def verify(self, product, step):
        step("reboot")
        time.sleep(DELAY["reboot"])
        back = self.wait_for(lambda i: not i.loader, DELAY["wait_reboot"])
        if not back:
            raise InstallError("noreturn", "the FM-1 did not come back: power-cycle it")
        back.link.close()
        if back.id.text != product:
            raise InstallError("mismatch", f"written, but the FM-1 reports {back.id.text} (expected {product})")
        step("done", back.id.text)
        return back.id.text

    def install(self, dev, image, product, step=lambda *a: None, allow_unsafe=False, returning_stock=False):
        """running firmware -> loader -> new firmware; dev from find(). A device already in
        update mode only needs the write."""
        if model_of(dev.id.text) != model_of(product):
            dev.link.close()
            raise InstallError("model", f"the device is {dev.id.text}, the package is for {product}")
        if dev.id.flash_id and dev.id.flash_id not in (0x856014,0xB36014):
            dev.link.close()
            raise InstallError("unsafe",f"Unknown flash chip 0x{dev.id.flash_id:06X}; no update started.")
        if not dev.id.loader and not returning_stock:
            info = firmware_info(dev.link) if dev.id.version >= 900 else None
            verdict, _, name = classify_firmware(dev.id.text, info)
            if verdict != "allow" and not allow_unsafe:
                dev.link.close()
                raise InstallError("unsafe", refusal_text(name))
        ota = dev if dev.id.loader else self.check(dev, image, step)
        self.write(ota, image, step)
        return self.verify(product, step)


# ------------------------------------------------------------------- CLI ---

def load_package(path, force):
    try:
        raw = open(path, "rb").read()
    except OSError as e:
        raise InstallError("badpkg", f"cannot read {path}: {e.strerror}")
    product = product_of(raw)
    if not re.fullmatch(r"[^_]+_\d+", product):
        raise InstallError("badpkg", f"{path}: not an FM-1 package (identity {product!r})")
    if product == "FM-1_016":
        raise InstallError("badpkg","V16 uses a different boot-area layout. This PIGEON app-only updater cannot install it; use M-VAVE's updater or M-Flasher's documented route. Keep a whole-device backup.")
    official = hashlib.sha256(raw).hexdigest() == STOCK_V15_SHA256
    if LOADER_MARK not in raw and not official and not force:
        raise InstallError("badpkg", f"{path}: no Felucca update loader in this package; only Felucca's own "
                                     "packages and the unmodified official V15 (FM-1.fwsc) are installed "
                                     "(--force overrides)")
    return product, logical_image(raw), official


def not_found(up):
    names = up.backend.input_names()
    where = f"no MIDI port matching {up.port!r} answered" if up.port else "FM-1 not found"
    return InstallError("notfound", f"{where} (USB data cable? another app using it?)"
                        f"\n  MIDI inputs: {', '.join(names) if names else '(none)'}")


class Progress:
    def __init__(self, out):
        self.out, self.line = out, False

    def __call__(self, k, a=None):
        if k == "device-progress":
            self.put(f"device write verified {a:3d}% — waiting for restart to finish")
        elif k == "check":
            self.put(f"checking the package ({a} reads)")
        elif k == "write":
            self.put(f"writing {a:3d}%")
        else:
            self.end()
            msg = {"start": f"starting the update on {a}", "loader": "switching to update mode",
                   "reboot": "restarting", "done": f"done: the FM-1 runs {a}"}[k]
            print(msg, file=self.out, flush=True)

    def put(self, s):
        print(f"\r{s}\033[K", end="", file=self.out, flush=True)
        self.line = True

    def end(self):
        if self.line:
            print(file=self.out, flush=True)
            self.line = False


def run(a, backend, out, ask):
    up = Updater(backend, a.port)
    if a.info:
        dev = up.find()
        if not dev:
            raise not_found(up)
        diagnostics = None
        if a.diagnostics and not dev.id.loader:
            version = firmware_info(dev.link)
            if version and re.match(r"pigeon\b",version,re.I):
                diagnostics = hardware_info(dev.link)
        dev.link.close()
        mode = "update loader (update not finished)" if dev.id.loader else "running"
        print(f"{dev.id.text}  [{mode}]  port: {dev.name}", file=out)
        if dev.id.flash_id:
            print(f"flash chip: 0x{dev.id.flash_id:06X}",file=out)
        if a.diagnostics:
            import json
            print(json.dumps(diagnostics,indent=2) if diagnostics else
                  "Hardware report unavailable (requires current PIGEON firmware).",file=out)
        return 0
    product, image, official = load_package(a.package, a.force)
    print(f"package: {product}  ({a.package})", file=out)
    dev = up.find()
    if not dev:
        raise not_found(up)
    print(f"device:  {dev.id.text}  ({dev.name})" + ("  in update mode: the write will be finished" if dev.id.loader else ""),
          file=out)
    if not a.yes and not ask("Install? Do not unplug the FM-1 while writing. [y/N] "):
        dev.link.close()
        print("cancelled", file=out)
        return 1
    prog = Progress(out)
    try:
        up.install(dev, image, product, prog, allow_unsafe=a.force,
                   returning_stock=official)
    finally:
        prog.end()
    return 0


def ask_tty(prompt):
    try:
        return input(prompt).strip().lower() in ("y", "yes")
    except EOFError:
        return False


def main(argv=None, backend=None, out=sys.stdout, ask=ask_tty):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("package", nargs="?", help="Felucca package (.fwsc)")
    ap.add_argument("--info", action="store_true", help="print the identity of the connected FM-1")
    ap.add_argument("--diagnostics", action="store_true", help="read PIGEON hardware diagnostics with --info (no writes)")
    ap.add_argument("--port", metavar="NAME", help="MIDI port to use (part of its name)")
    ap.add_argument("--yes", action="store_true", help="do not ask for confirmation")
    ap.add_argument("--force", action="store_true", help="override package marker or unsupported source-firmware checks (risk of an unbootable FM1)")
    a = ap.parse_args(argv)
    if a.diagnostics and not a.info:
        ap.error("--diagnostics requires --info")
    if bool(a.info) == bool(a.package):
        ap.error("give a PACKAGE.fwsc or --info")
    try:
        if backend is None:
            try:
                backend = MidoBackend()
            except ImportError:
                raise InstallError("usage", "needs mido and python-rtmidi (pip install mido python-rtmidi)")
        return run(a, backend, out, ask)
    except InstallError as e:
        print(f"error: {e}", file=sys.stderr)
        return EXIT.get(e.code, 1)
    except KeyboardInterrupt:
        print("\ninterrupted: if the FM-1 is in update mode, run the install again to finish", file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())
