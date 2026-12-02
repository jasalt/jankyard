// Node >= 22 and Chromium; no npm dependencies. Usage: node web/test.mjs [/path/to/chromium]
import { readFile, mkdtemp } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const binary = process.argv[2] || 'chromium';
const profile = await mkdtemp(`${tmpdir()}/feedback-`);
const webgl=process.argv[3]==='webgl';
const urlSuffix='web/index.html'+(webgl?'#webgl':'');
const flags=webgl?['--use-angle=swiftshader','--enable-unsafe-swiftshader']:['--disable-gpu'];
const chrome = spawn(binary, ['--headless','--no-sandbox',...flags,'--disable-dev-shm-usage',
  `--user-data-dir=${profile}`,'--remote-debugging-port=0',`file://${root}/${urlSuffix}`],
  { stdio: 'ignore' });
let ws;
try {
  for (let n=0;n<100;n++) {
    try { if (await readFile(`${profile}/DevToolsActivePort`,'utf8')) break; } catch { await new Promise(r=>setTimeout(r,50)); }
  }
  const port=(await readFile(`${profile}/DevToolsActivePort`,'utf8')).split('\n')[0];
  const pages=await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  const url=pages.find(p=>p.type==='page' && p.url.endsWith(urlSuffix)).webSocketDebuggerUrl;
  ws=new WebSocket(url); await new Promise((ok,fail)=>{ws.onopen=ok;ws.onerror=fail});
  const pending=new Map();let id=0;
  ws.onmessage=e=>{const m=JSON.parse(e.data);if(m.id){pending.get(m.id)(m);pending.delete(m.id)}};
  async function evaluate(expression) {
    const n=++id,result=new Promise(r=>pending.set(n,r));
    ws.send(JSON.stringify({id:n,method:'Runtime.evaluate',params:{expression,returnByValue:true,awaitPromise:true}}));
    const response=await result;
    if(response.result.exceptionDetails) throw Error(JSON.stringify(response.result.exceptionDetails));
    return response.result.result.value;
  }
  async function text(id) {return evaluate(`document.querySelector('#${id}').textContent`)}
  for(let n=0;n<100;n++) {if((await text('status')).match(/[0-9.]+ FPS/))break;await new Promise(r=>setTimeout(r,50))}
  assert.match(await text('status'),/LIVE \/ [0-9.]+ FPS/);
  assert.equal(await text('error'),''); assert.equal(await text('depth'),'tail 48');
  await evaluate(`document.querySelector('[data-action="1"]').click();document.querySelector('[data-action="3"]').click()`);
  await new Promise(r=>setTimeout(r,100));
  assert.match(await text('status'),/PAUSED/); assert.equal(await text('depth'),'tail 58');
  assert.equal(await evaluate(`document.querySelector('canvas').dataset.renderer`),webgl?'webgl':'canvas2d');
  // Read before WebGL discards its drawing buffer after compositing.
  const capture=()=>evaluate(`new Promise(ok=>requestAnimationFrame(()=>ok(document.querySelector('canvas').toDataURL().split(',')[1])))`);
  const screenshot=await capture();
  await evaluate(`document.querySelector('[data-action="2"]').click()`);
  await new Promise(r=>setTimeout(r,80));
  assert.equal(await text('depth'),'tail 48');
  const restarted=await capture();
  assert.notEqual(screenshot,restarted);
  console.log(`Browser smoke passed (${await text('status')}, ${Buffer.byteLength(screenshot,'base64')} byte PNG)`);
} finally {ws?.close();chrome.kill();}
