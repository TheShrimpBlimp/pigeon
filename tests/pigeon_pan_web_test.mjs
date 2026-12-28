// SPDX-License-Identifier: GPL-3.0-only
// The browser packs a chop's pan exactly where the firmware reads it (ko_store.c ko_disk_encode, bits 25..31).
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {chopPreview} from '../web/pigeon/chop-audio.js';
const src=readFileSync(new URL('../web/pigeon/editing.js',import.meta.url),'utf8');
const enc=src.match(/v\.setUint32\(p\+8,(.*),true\);/)[1],dec=src.match(/pan:modern\?(packed>>25):0/)[1];
const pack=new Function('cents','gain','xfade','c','pan',`return ${enc}`),pan=new Function('packed',`return ${dec}`);
for(let p=-64;p<64;p++)for(const cents of [-100,0,100])for(const empty of [0,1]){
 const w=pack(cents,4095,8,{empty},p);
 assert.equal(w,(((p&127)*2**25)+empty*2**24+8*2**20+4095*256+(cents&255)));
 assert.equal(pan(w),p);assert.equal((w<<24)>>24,cents);assert.equal((w>>>8)&4095,4095);assert.equal((w>>>20)&15,8);assert.equal((w>>>24)&1,empty);
}
const pcm=new Float32Array(128).fill(.5);
assert.equal(chopPreview(pcm,{a:0,b:128,pan:-64},22050).pan,-64);assert.equal(chopPreview(pcm,{a:0,b:128},22050).pan,0);
console.log('PIGEON web pan packing: PASS');
