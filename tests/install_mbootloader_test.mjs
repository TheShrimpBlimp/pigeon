// SPDX-License-Identifier: GPL-3.0-only
// The web installer against m-bootloader's MIDI mode (jvitkauskas/m-bootloader 3.1, docs/SPEC.md 11.6): the device
// side below follows its documented protocol and checks. It answers as ota-FM-1_900 and drives the whole install.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {pack7,unpack7,Updater,erasesSamples} from '../web/fm1ota.js';
import {logicalImage} from '../web/fm1pkg.js';
const image=logicalImage(new Uint8Array(readFileSync(process.argv[2]||'build/pigeon.fwsc')));
globalThis.setTimeout=(f=>(fn,ms)=>f(fn,ms>=1000?ms/1000:0))(globalThis.setTimeout);
const crc16=(d,c=0)=>{for(const x of d){c^=x<<8;for(let i=0;i<8;i++)c=(c&0x8000?(c<<1)^0x1021:c<<1)&0xffff}return c};
const enc=(key,d)=>d.map(x=>{const o=x^(key&255);key=(key&0x8000?(key<<1)^0x1021:key<<1)&0xffff;return o});
const w=(d,i,n=4)=>{let v=0;for(let k=n;k--;)v=v*256+d[i+k];return v};
const frame=(cmd,b)=>[240,...pack7([0,89,cmd,b.length&255,b.length>>8,0,...b,(~b.reduce((a,x)=>a+x,0))&255]),247];
const ID=text=>[...text.padEnd(27,'\0')].map(c=>c.charCodeAt(0));
const KEY=0x980f,flash=new Uint8Array(0x100000).fill(0x5a),written=[];
let input,installed=false,waiting=null;
const reply=p=>queueMicrotask(()=>input.onmidimessage?.({data:p}));
const ask=(addr,len)=>new Promise(r=>{waiting={addr,len,r};reply(frame(0x30,[0,...[0,8,16,24].map(s=>(addr>>>s)&255),len&255,len>>8,0]))});
async function read(addr,len){let out=[];for(let at=0;at<len;at+=512)out.push(...await ask(addr+at,Math.min(512,len-at)));return Uint8Array.from(out)}
async function boot(){
 const h=await read(0,0x400),head=enc(0xffff,h.slice(0,0x40)),n=w(head,8,2);
 assert.equal(crc16(head.slice(2)),w(head,0,2),'package header');assert.equal(crc16(h.slice(0x40,0x40+n*0x50)),w(head,2,2),'package list');
 let e;for(let i=0;i<n;i++){const x=enc(0xffff,h.slice(0x40+i*0x50,0x90+i*0x50));if(!w(x,0,2)){e=x;break}}
 const crc=w(e,4,2),off=w(e,8),size=w(e,12);assert(size>0x4000&&size<=0xff000&&size%4096===0,'flash.bin size');
 const line=enc(KEY,await read(off+0x4000,32));assert.equal(crc16(line.slice(2)),w(line,0,2),'chip key');
 const body=await read(off,size);assert.equal(crc16(body),crc,'flash.bin checksum');
 for(let at=0x5000;at<size;at+=4096)put(at,body);
 put(0x4000,body);await ask(0xf0000000,16).catch(()=>0);installed=true;
}
function put(at,body){const s=body.slice(at,at+4096);if(s.every((v,i)=>flash[at+i]===v))return;flash.set(s,at);written.push(at)}
input={id:'i',name:'FM-1 Update',state:'connected',async open(){},onmidimessage:null};
const output={id:'o',name:'FM-1 Update',state:'connected',async open(){},send(p){
 if(p[1]===0x22){assert.equal(p[4],0x7f);boot();return}
 const d=unpack7(p.slice(1,-1));
 if(d[2]===0x11){reply(frame(0x11,ID(installed?'FM-1_900':'ota-FM-1_900')));return}
 if(d[2]===0x30&&waiting){const {addr,len,r}=waiting;assert.equal(w(d,7),addr);if(addr<0xf0000000)assert.equal(w(d,11,2),len);waiting=null;r(d.slice(14,14+w(d,11,2)))}
}};
const access={inputs:new Map([['i',input]]),outputs:new Map([['o',output]])};
const steps=new Set(),up=new Updater(access);
const found=await up.find();assert.equal(found.id.text,'ota-FM-1_900');
assert(erasesSamples(found));assert(!erasesSamples({id:found.id,name:'Felucca Update'}));assert(!erasesSamples({id:{model:'FM-1'},name:'PIGEON FM-1'}));found.link.close();
assert(await up.resume(image,s=>steps.add(s),'FM-1_900'));
assert(installed&&steps.has('write')&&steps.has('done'));assert.equal(written.at(-1),0x4000,'0x4000 comes last');
const bank=written.filter(a=>(a>=0x5f000&&a<0x76000)||(a>=0x78000&&a<0x92000)).length;
assert.equal(bank,49,'the installer warns because this mode clears 49 sectors of the sample bank');
console.log(`m-bootloader MIDI mode PASS: complete install, ${bank} sample sectors cleared, warning shown`);
