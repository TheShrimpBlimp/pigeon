// SPDX-License-Identifier: GPL-3.0-only
// Run the actual bundled installer with read-only fake MIDI devices. Never flash.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import fs from 'node:fs/promises';
import http from 'node:http';
import path from 'node:path';
import {chromium} from '../build/gui-deps/testing/node_modules/playwright/index.mjs';
import {productOf} from '../web/fm1pkg.js';
import {pack7} from '../web/fm1ota.js';

const bytes=await fs.readFile('build/pigeon.fwsc');
const lib=execFileSync(process.env.PYTHON||'python3',['-c',
 "import runpy,pathlib; m=runpy.run_path('web/make_site.py'); print('\\n'.join(m['strip_module'](pathlib.Path('web',n).read_text()) for n in ('fm1pkg.js','fm1ota.js','fm1backup.js')))"],{encoding:'utf8'});
const meta={version:'1.0-hardware-dev',product:productOf(bytes),pkg:'/firmware/candidate.fwsc',
 sha256:createHash('sha256').update(bytes).digest('hex'),releaseStatus:'Development candidate — physical chip checks pending'};
const html=(await fs.readFile('web/pigeon-installer.html','utf8')).replace('/*LIB*/',lib).replace('/*META*/',JSON.stringify(meta));
assert(!html.includes('The maintainer reports physical interrupted-update recovery tested.'));
const server=http.createServer(async(req,res)=>{
 try{
  const url=new URL(req.url,'http://localhost');
  if(url.pathname==='/webapp/installer/'){res.setHeader('Content-Type','text/html');res.end(html);return}
  if(url.pathname==='/firmware/candidate.fwsc'){res.end(bytes);return}
  const target=path.resolve('web','.'+url.pathname.replace(/^\/webapp/,''));
  if(!target.startsWith(path.resolve('web')+path.sep))throw Error('Invalid path');
  res.setHeader('Content-Type',target.endsWith('.js')?'text/javascript':'application/octet-stream');
  res.end(await fs.readFile(target));
 }catch{res.writeHead(404);res.end()}
});
await new Promise(r=>server.listen(0,'127.0.0.1',r));
let browser;
try{
 browser=await chromium.launch({headless:true,...(process.env.PIGEON_TEST_BROWSER?{executablePath:process.env.PIGEON_TEST_BROWSER}:{})});
 for(const flash of [0x856014,0xB36014,0x123456]){
  const body=Array.from('FM-1_900'.padEnd(27,'\0'),c=>c.charCodeAt(0));
  body[24]=flash>>16;body[25]=(flash>>8)&255;body[26]=flash&255;
  const identity=[240,...pack7([0,89,17,27,0,0,...body,(~body.reduce((a,b)=>a+b,0))&255]),247];
  const info=[240,125,70,76,1,...Array.from('PIGEON development'.padEnd(24,'\0'),c=>c.charCodeAt(0)),247];
  const page=await browser.newPage(),errors=[];page.on('pageerror',e=>errors.push(e.message));
  await page.addInitScript(({identity,info})=>{
   window.upgrades=0;
   const input={name:'PIGEON FM-1',state:'connected',async open(){},onmidimessage:null};
   const output={name:input.name,state:'connected',async open(){},send(p){
    if(p[1]===34){window.upgrades++;throw Error('Unexpected write in read-only test')}
    const reply=p[1]===125?info:identity;
    queueMicrotask(()=>input.onmidimessage?.({data:new Uint8Array(reply)}));
   }};
   Object.defineProperty(navigator,'requestMIDIAccess',{value:async()=>({inputs:new Map([['in',input]]),outputs:new Map([['out',output]])})});
  },{identity,info});
  await page.goto(`http://127.0.0.1:${server.address().port}/webapp/installer/`);
  await page.waitForFunction(()=>document.querySelector('#package-status').textContent.includes('checksum verified'));
  await page.locator('#connect').click();
  await page.waitForFunction(()=>!document.querySelector('#connect').disabled);
  const status=await page.locator('#device-status').textContent();
  await page.locator('#backup').check();
  if(flash===0x123456){assert.match(status,/Unknown flash chip/);assert(await page.locator('#go').isDisabled())}
  else{assert(status.includes(flash.toString(16).toUpperCase()));assert(await page.locator('#go').isEnabled())}
  assert.equal(await page.evaluate(()=>window.upgrades),0);assert.deepEqual(errors,[]);
  await page.close();
 }
 console.log('Bundled installer browser PASS: package verification, both chip IDs, unknown-chip refusal and no writes');
}finally{await browser?.close();await new Promise(r=>server.close(r))}
