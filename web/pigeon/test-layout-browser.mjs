// SPDX-License-Identifier: GPL-3.0-only
// The sample tool's pages, and the bar that keeps connect, save and send on screen. The FM1 is simulated; nothing is written.
import {fileURLToPath} from 'node:url';import assert from 'node:assert/strict';import http from 'node:http';import fs from 'node:fs/promises';import path from 'node:path';
const {chromium}=await import(process.env.PIGEON_PLAYWRIGHT_MODULE||new URL('../../repositories/pigeon-tool/node_modules/playwright/index.mjs',import.meta.url).href);
const root=fileURLToPath(new URL('../',import.meta.url)),types={'.js':'text/javascript','.html':'text/html','.css':'text/css'};
const server=http.createServer(async(req,res)=>{try{let name=decodeURIComponent(new URL(req.url,'http://localhost').pathname);if(name.endsWith('/'))name+='index.html';
 const file=path.resolve(root,'.'+name);if(!file.startsWith(root))throw Error('Invalid path');res.setHeader('Content-Type',types[path.extname(file)]||'application/octet-stream');res.end(await fs.readFile(file));}catch{res.writeHead(404);res.end();}});
await new Promise(r=>server.listen(0,'127.0.0.1',r));
const b=await chromium.launch({headless:true,executablePath:process.env.PIGEON_CHROMIUM}),errors=[];
function fm1(){
 window.writes=0;const enc=n=>[n&127,(n>>7)&127,(n>>14)&127],text=s=>[...s].map(c=>c.charCodeAt(0));
 const input={id:'i',name:'PIGEON FM-1',state:'connected',async open(){}};
 const output={id:'o',name:'PIGEON FM-1',state:'connected',async open(){},send(m){const c=m[4];let r=[];
  if(c===1)r=[...text('PIGEON v1.0.0-beta.1'),0];else if(c===90)r=[0x4B,2,...enc(512000),...enc(4096),0,3];else window.writes++;
  queueMicrotask(()=>input.onmidimessage?.({data:new Uint8Array([240,125,70,76,c,...r,247])}));}};
 Object.defineProperty(navigator,'requestMIDIAccess',{value:async()=>({inputs:new Map([['i',input]]),outputs:new Map([['o',output]])})});
}
try{
 for(const [width,height] of [[1280,800],[375,740]]){
  const p=await b.newPage({viewport:{width,height}});p.setDefaultTimeout(15000);p.on('pageerror',e=>errors.push(e.message));p.on('dialog',d=>d.accept());await p.addInitScript(fm1);
  await p.goto(`http://127.0.0.1:${server.address().port}/pigeon/`);await p.waitForFunction(()=>!document.querySelector('#connect').disabled);
  const said=t=>p.waitForFunction(t=>document.querySelector('#status').textContent.includes(t),t),at=()=>p.evaluate(()=>scrollY);
  const onScreen=async(...ids)=>{for(const id of ids)assert(await p.evaluate(id=>{const r=document.querySelector(id).getBoundingClientRect();return r.height>0&&r.top>=0&&r.bottom<=innerHeight+1;},id),`${width}: ${id} on screen`);};
  await p.locator('#open').setInputFiles(fileURLToPath(new URL('../../build/ko-fixtures/minute-mp3.kob',import.meta.url)));await said('opened locally');
  for(const page of ['chops','drums','patterns','library','fm1','help','songs']){
   await p.locator('#tab-'+page).click();assert.equal(await p.locator('[role=tabpanel]:visible').count(),1);assert(await p.locator('#page-'+page).isVisible());
   for(const part of [0,.5,1]){await p.evaluate(n=>scrollTo(0,(document.querySelector('main').offsetHeight-innerHeight)*n),part);await onScreen('#connect','#save','#upload','#status');}
   if(page==='chops')await p.waitForFunction(()=>{const c=document.querySelector('#chop-wave'),d=c.getContext('2d').getImageData(0,0,c.width,c.height).data;let n=0;for(let i=1;i<d.length;i+=4)n+=d[i]>150;return n>500;});
  }
  await p.locator('#tab-help').focus();await p.keyboard.press('Home');assert.equal(await p.locator('#tab-songs').getAttribute('aria-selected'),'true');
  await p.keyboard.press('ArrowLeft');assert.equal(await p.locator('#tab-help').getAttribute('aria-selected'),'true');await p.locator('#tab-songs').click();
  assert(await p.locator('#upload').isDisabled(),'nothing to send to yet');
  await p.evaluate(()=>scrollTo(0,300));const y=await at(),file=p.waitForEvent('download');await p.locator('#save').click();assert.match((await file).suggestedFilename(),/\.kob$/);
  await p.locator('#connect').click();await said('PIGEON connected');
  await p.locator('#upload').click();await onScreen('#send-summary','#send-confirm','#send-cancel');assert(!await p.locator('#send-unapplied').isVisible());
  await p.locator('#send-cancel').click();assert(!await p.locator('#send-review').isVisible());assert(Math.abs(await at()-y)<5,'the page must not jump');
  // An edited song that was not applied is not in the bank: the review says so.
  await p.locator('#draft-stored0').click();await said('Stored song opened');await p.locator('#upload').click();assert(!await p.locator('#send-unapplied').isVisible());await p.locator('#send-cancel').click();
  await p.locator('#draft-split0').click();await said('Audio draft updated');await p.locator('#upload').click();assert.match(await p.locator('#send-unapplied').textContent(),/Song 1 has edits/);await onScreen('#send-unapplied');await p.locator('#send-cancel').click();
  // Undo belongs to the song draft on the Songs page only.
  assert(await p.locator('#undo').isEnabled());await p.locator('#tab-drums').click();await p.locator('#undo').click();await said('Local edit undone');
  assert.equal(await p.evaluate(()=>window.writes),0);assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'no sideways scrolling');await p.close();
 }
 assert.deepEqual(errors,[]);console.log('PIGEON layout: pages, keyboard, waveform, connect/save/send in reach, send review and unapplied warning passed');
}finally{await b.close();server.close();}
