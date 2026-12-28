// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import {pack7,unpack7,parseIdentity,handshake,Updater} from '../web/fm1ota.js';
function identity(text,flash=0) {
 const body=Array.from(text.padEnd(27,'\0'),c=>c.charCodeAt(0));
 body[24]=(flash>>16)&255;body[25]=(flash>>8)&255;body[26]=flash&255;
 return [240,...pack7([0,89,17,27,0,0,...body,(~body.reduce((a,b)=>a+b,0))&255]),247];
}
for(const full of [false,true]) {
 const q=[],sent=[];
 const link={drain(){q.length=0},send(p){sent.push(p);const d=unpack7(p.slice(1,-1));
  if(d[3]===0)q.push(identity('FM-1_901',0xB36014));
  else if(full)q.push(identity('FM-1_9010203',0xB36014));return true},async read(){return q.shift()||null}};
 const id=await handshake(link);
 assert.equal(id.text,full?'FM-1_9010203':'FM-1_901');assert.equal(id.flashId,0xB36014);
 assert.equal(sent.length,2);assert(sent.every(p=>p[1]!==34));
}
const pkt=identity('FM-1_900',0x856014);
assert.equal(parseIdentity(pkt).text,'FM-1_900');assert.equal(parseIdentity(pkt).flashId,0x856014);
pkt[pkt.length-2]^=1;assert.equal(parseIdentity(pkt),null);
assert.equal(parseIdentity([240,247]),null);
console.log('Web handshake PASS: short/full, legacy fallback, chip ID and malformed reply rejection');

const legacy=[240,...pack7([0,89,17,0,0,0,...Array.from('FM-1_015'.padEnd(28,'\0'),c=>c.charCodeAt(0))]),247];
assert.equal(parseIdentity(legacy).text,'FM-1_015');
for(const flashId of [0x856014,0xB36014])new Updater({}).checkFlash({id:{flashId}});
let closed=false;
assert.throws(()=>new Updater({}).checkFlash({id:{flashId:0x123456},link:{close(){closed=true}}}),e=>e.code==='chip');
assert(closed);
console.log('Legacy identity accepted; both known chips accepted; unknown chip refused');

function frame(cmd,body){return [240,...pack7([0,89,cmd,body.length,0,0,...body,(~body.reduce((a,b)=>a+b,0))&255]),247]}
const q=[frame(0x32,[5,0,4,0]),frame(0x32,[2,0,4,0]),frame(0x32,[1,0,4,0]),frame(0x30,[0,0,0,0,240,8,0,0])],progress=[];
const link={async read(){return q.shift()||null},send(){return true}};
const result=await new Updater({}).serve(link,new Uint8Array(),0xF0000000,100,()=>{},v=>progress.push(v));
assert(result.finished);assert.equal(result.served,0);assert.deepEqual(progress,[50]);
console.log('Device progress validated; loader confirmation still required');
