#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Identity negotiation and read-only hardware reporting, without MIDI hardware."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import fm1_install as I

def identity(text, flash=0):
    body=bytearray(text.encode().ljust(27,b"\0"))
    body[24:27]=flash.to_bytes(3,"big")
    return b"\xF0"+I.pack7(bytes([0,89,17,27,0,0])+body+bytes([~sum(body)&255]))+b"\xF7"

class Link:
    def __init__(self,full=True):self.q=[];self.sent=[];self.full=full
    def drain(self):self.q.clear()
    def send(self,p):
        self.sent.append(p)
        if p==I.HS_QUERY:self.q.append(identity("FM-1_901",0xB36014))
        elif self.full:self.q.append(identity("FM-1_9010203",0xB36014))
        return True
    def read(self,timeout):return self.q.pop(0) if self.q else None

for full in (False,True):
    link=Link(full);ident=I.handshake(link)
    assert ident.text==("FM-1_9010203" if full else "FM-1_901")
    assert ident.flash_id==0xB36014 and len(link.sent)==2
    assert I.UPGRADE not in link.sent
pkt=identity("FM-1_900",0x856014)
assert I.parse_identity(pkt).text=="FM-1_900"
bad=bytearray(pkt);bad[-2]^=1
assert I.parse_identity(bad) is None
assert I.parse_identity(pkt[:-1]) is None
for text in ("ota-FM-1_900","FM-1_9010203"):
    link=Link();link.send=lambda p:link.q.append(identity(text)) or True
    assert I.handshake(link).text==text
values=[0xB36014,1,6,0x0750310C,0x10200,0x0B0304,0x0F0734,1,0,0,2,3,0,0,2]
data=bytes((v>>shift)&127 for v in values for shift in range(0,35,7))
class Diagnostics(Link):
    def send(self,p):
        assert p==bytes([240,125,70,76,111,247])
        self.q.append(bytes([240,125,70,76,111,1])+data+bytes([247]));return True
report=I.hardware_info(Diagnostics())
assert report['flash_id']==0xB36014 and report['late_erases']==2 and report['late_programs']==3
print("Installer handshake PASS: short/full/legacy/loader, flash IDs, malformed replies and read-only diagnostics")

legacy=b"\xF0"+I.pack7(bytes([0,89,17,0,0,0])+b"FM-1_015"+bytes(20))+b"\xF7"
assert I.parse_identity(legacy).text=="FM-1_015"
class ClosedLink(Link):
    def close(self):self.closed=True
link=ClosedLink();dev=I.Device(link,I.Identity("FM-1_900","FM-1",900,0x123456),"FM1")
try:I.Updater(None).install(dev,b"","FM-1_900")
except I.InstallError as e:assert e.code=="unsafe" and not link.sent and link.closed
else:raise AssertionError("Unknown chip update was not refused")
print("Legacy identity accepted; unknown chip refused before UPGRADE")

def frame(cmd,body):
    return b"\xF0"+I.pack7(bytes([0,89,cmd,len(body),0,0])+body+bytes([~sum(body)&255]))+b"\xF7"
link=Link(False)
finish=bytes([0])+I.FINISH_WRITE.to_bytes(4,"little")+bytes([8,0,0])
link.q=[frame(0x32,bytes([5,0,4,0])),frame(0x32,bytes([2,0,4,0])),frame(0x32,bytes([1,0,4,0])),frame(0x30,finish)]
link.send=lambda p:True
progress=[]
served,finished,lost=I.Updater(None).serve(link,b"",I.FINISH_WRITE,1,lambda *a:None,progress.append)
assert finished and not lost and served==0 and progress==[50]
print("Device progress validated; finish still requires the loader confirmation")
