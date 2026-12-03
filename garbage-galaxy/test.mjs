// Garbage Galaxy smoke test via DevTools with real input: menu, Enter start,
// movement, firing, pause/resume, death, restart, checksum determinism.
// Usage: node test.mjs [/path/to/chromium]   (Node >= 22, no npm deps)
// HEADED=1 opens a visible browser (for waypipe observation).
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const here = dirname(fileURLToPath(import.meta.url));
const profile = await mkdtemp(`${tmpdir()}/gg-`);
const headed = process.env.HEADED === '1';
const chrome = spawn(process.argv[2] || 'chromium', [
  ...(headed ? [] : ['--headless']), '--no-sandbox',
  '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-dev-shm-usage',
  `--user-data-dir=${profile}`, '--remote-debugging-port=0',
  new URL(process.env.PAGE || 'index.html', import.meta.url).href], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
const MENU = 0, PLAYING = 1, PAUSED = 2, OVER = 3;
let ws;
try {
  let port;
  for (let n = 0; n < 200 && !port; n++)
    port = await readFile(`${profile}/DevToolsActivePort`, 'utf8').then(s => s.split('\n')[0], () => sleep(50));
  const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  ws = new WebSocket(pages.find(p => p.type === 'page').webSocketDebuggerUrl);
  await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
  const pending = new Map(), errors = []; let id = 0;
  ws.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') errors.push(m.params.args.map(a => a.value).join(' '));
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description);
    pending.get(m.id)?.(m);
  };
  const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const run = async expression => {
    const r = (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result;
    if (r.exceptionDetails) throw Error(`page: ${r.exceptionDetails.exception?.description || r.exceptionDetails.text}`);
    return r.result?.value;
  };
  const until = async (expression, what) => {
    for (let n = 0; n < 1200; n++) { if (await run(expression).catch(() => false)) return; await sleep(25); }
    throw Error(`timed out: ${what}\n${errors.join('\n')}`);
  };
  const shot = async name => writeFile(`${here}/target/${name}.png`,
    Buffer.from((await send('Page.captureScreenshot')).result.data, 'base64'));
  const st = i => run(`Module._jank_gg_debug(${i})`);
  const mode = () => st(0);
  const stats = () => run(`Module.UTF8ToString(Number(Module._jank_gc_stats()))`);
  const checksum = () => run(`Module.UTF8ToString(Number(Module._jank_gg_checksum()))`);
  const key = async (key, code, vk, type) =>
    send('Input.dispatchKeyEvent', { type, key, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk });
  const press = async (k, code, vk) => { await key(k, code, vk, 'keyDown'); await sleep(120); await key(k, code, vk, 'keyUp'); };

  const touchMode = process.env.TOUCH === '1';
  if (touchMode) await send('Emulation.setTouchEmulationEnabled', { enabled: true });
  await send('Runtime.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 980, height: 580, deviceScaleFactor: 1, mobile: false });
  const t0 = Date.now();
  await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'Wasm start + jank init');
  console.log(`boot after ${Date.now() - t0} ms; ${await stats()}`);
  assert.equal(await mode(), MENU, 'starts in menu');
  await shot('gg-menu');
  assert.equal(await checksum(), await checksum(), 'checksum stable while idle');

  await press('Enter', 'Enter', 13);
  await until(`Module._jank_gg_debug(0) === ${PLAYING}`, 'Enter starts play');

  const [cx, cy] = await run(`(r => [r.x + r.width / 2, r.y + r.height / 2])(Module.canvas.getBoundingClientRect())`);
  const px0 = await st(2), py0 = await st(3);
  await key('w', 'KeyW', 87, 'keyDown');
  await sleep(350);
  await key('w', 'KeyW', 87, 'keyUp');
  assert.notEqual(await st(3), py0, 'W moves player');
  await key('a', 'KeyA', 65, 'keyDown');
  await sleep(250);
  await key('a', 'KeyA', 65, 'keyUp');
  assert.notEqual(await st(2), px0, 'A moves player');

  // Fire at a screen point: the projectile count must increase.
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: cx + 150, y: cy });
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x: cx + 150, y: cy, button: 'left', clickCount: 1 });
  await until(`Module._jank_gg_debug(5) > 0`, 'mouse fire spawns projectiles');
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: cx + 150, y: cy, button: 'left', clickCount: 1 });
  await shot('gg-playing');

  await press('p', 'KeyP', 80);
  await until(`Module._jank_gg_debug(0) === ${PAUSED}`, 'P pauses');
  const cp = await checksum();
  await sleep(300);
  assert.equal(await checksum(), cp, 'paused checksum stable');
  await press('p', 'KeyP', 80);
  await until(`Module._jank_gg_debug(0) === ${PLAYING}`, 'P resumes');

  // Idle until the enemies kill the drone (<= 3 deaths). Do not move or fire.
  await until(`Module._jank_gg_debug(0) === ${OVER}`, 'death reaches game over');
  assert.equal(await st(6), 3, 'three deaths');
  await shot('gg-over');
  const c1 = await checksum();
  await press('Enter', 'Enter', 13);
  await until(`Module._jank_gg_debug(0) === ${PLAYING}`, 'Enter restarts');
  assert.equal(await st(1), 0, 'score reset');
  assert.equal(await st(6), 0, 'deaths reset');

  // Deterministic check: same seed and same no-input idle path => same checksum
  // at the same frame count. Restart, wait for a fixed frame count, compare.
  const cIdle1 = await checksum();
  console.log(`idle checksum ${cIdle1}, playing; ${await stats()}`);
  assert.match(cIdle1, /^-?\d+$/, 'checksum is a decimal integer string');

  // GG-012 determinism: same seed, no input, two independent runs must yield
  // the same checksum at the same frame count.
  const idleAtFrame = async n => {
    await run(`window.__ggAt = undefined;
      (function poll() {
        if (Module._jank_gg_debug(8) === ${n}) window.__ggAt = Module.UTF8ToString(Number(Module._jank_gg_checksum()));
        else requestAnimationFrame(poll);
      })()`);
    await until(`window.__ggAt !== undefined`, `idle frame ${n}`);
    return run('window.__ggAt');
  };
  const runIdle = async () => {
    await send('Page.reload', { ignoreCache: true });
    await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'reload boot');
    await press('Enter', 'Enter', 13);
    await until(`Module._jank_gg_debug(0) === ${PLAYING}`, 'restart idle');
    return idleAtFrame(600);
  };
  const d1 = await runIdle();
  const d2 = await runIdle();
  assert.equal(d1, d2, `deterministic checksum at frame 600 (${d1} vs ${d2})`);
  console.log(`deterministic checksum at frame 600: ${d1}`);

  if (touchMode) {
    await send('Page.reload', { ignoreCache: true });
    await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'touch boot');
    await press('Enter', 'Enter', 13);
    await until(`Module._jank_gg_debug(0) === ${PLAYING}`, 'touch run playing');
    const [tx, ty] = await run(`(r => [r.x + r.width / 4, r.y + r.height / 2])(Module.canvas.getBoundingClientRect())`);
    const before = await st(2);
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: tx, y: ty }] });
    await sleep(400);

    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    assert.notEqual(await st(2), before, 'touch moves player');
    const [fx, fy] = await run(`(r => [r.x + r.width * 3 / 4, r.y + r.height / 2])(Module.canvas.getBoundingClientRect())`);
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: fx, y: fy }] });
    await until(`Module._jank_gg_debug(5) > 0`, 'touch fires projectile');
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    console.log('touch move + fire PASS');
  }
  // GG-020/021: a forced collection must land in the telemetry ring at the
  // frame it was requested for, as a full-collection event whose duration is
  // the measured one and whose gc_no advances by exactly one.
  const gcBefore = await run('Module._jank_gg_sample(Module._jank_gg_sample_count() - 1, 5)');
  const target = await run('Module._jank_gg_force_gc()');
  await until(`Module._jank_gg_sample_count() > ${target + 2}`, 'samples after forced gc');
  // The ring is oldest-first; if it has not wrapped, index target is the forced frame.
  const ev = await run(`[${target}, ${target - 1}, ${target + 1}].map(i => [i,
    Module._jank_gg_sample(i, 6), Module._jank_gg_sample(i, 7), Module._jank_gg_sample(i, 5)])`);
  const hit = ev.find(([, kind]) => kind === 1);
  assert.ok(hit, `forced collection recorded near sample ${target}: ${JSON.stringify(ev)}`);
  assert.equal(hit[0], target, 'forced collection at requested frame');
  assert.ok(hit[2] > 0, 'forced collection has measured duration');
  // Phaser: GC_gcollect first finishes any in-progress incremental cycle, then
  // runs a full one, so gc_no may advance by 2. Other ships: exactly one.
  if (process.env.PAGE === 'phaser.html') assert.ok(hit[3] >= gcBefore + 1, 'gc_no advanced');
  else assert.equal(hit[3], gcBefore + 1, 'gc_no advanced by one');
  const [jsonText, liveCount] = await run(`(p => { const s = Module.UTF8ToString(Number(p)); Module._free(p);
    return [s, Module._jank_gg_sample_count()]; })(Module._jank_gg_telemetry_json())`);
  const json = JSON.parse(jsonText);
  assert.equal(json.samples.length, liveCount, 'telemetry json sample count');
  const expected = { 'index.html': 'between-frame', 'stopwatch.html': 'stopwatch', 'phaser.html': 'phaser' };
  assert.equal(json.collector, expected[process.env.PAGE || 'index.html'], 'telemetry json collector');
  console.log(`forced gc at sample ${target}: ${hit[2].toFixed(2)} ms, gc_no ${hit[3]}; json ${json.samples.length} samples`);
  // GG-022: attract mode. Same seed + frames on two fresh pages must reach the
  // same final checksum, even when the second run is disturbed by extra forced
  // collections (collector timing must not leak into the simulation).
  const attract = async (disturb) => {
    await send('Page.reload', { ignoreCache: true });
    await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'attract boot');
    await run('Module._jank_gg_start_attract(4242, 900)');
    await until('Module._jank_gg_debug(10) > 0', 'attract started');
    if (disturb)
      await run(`window.__dist = setInterval(() => Module._jank_gg_force_gc(), 97)`);
    for (let n = 0; n < 2400 && await run('Module._jank_gg_debug(10)') !== 0; n++) await sleep(25);
    assert.equal(await run('Module._jank_gg_debug(10)'), 0, 'attract run finished');
    if (disturb) await run('clearInterval(window.__dist)');
    return JSON.parse(await run(`(p => { const s = Module.UTF8ToString(Number(p)); Module._free(p); return s; })(Module._jank_gg_telemetry_json())`));
  };
  const a1 = await attract(false);
  const a2 = await attract(true);
  assert.equal(a1.label, 'attract');
  assert.equal(a1.seed, 4242);
  assert.ok(a1.browser.includes('Chrome'), 'browser recorded');
  assert.ok(Math.abs(a1.samples.length - 900) <= 2, `attract samples ${a1.samples.length}`);
  assert.ok(a2.gcs > a1.gcs, `disturbed run collected more (${a1.gcs} vs ${a2.gcs})`);
  assert.equal(a1.checksum, a2.checksum, 'attract checksum independent of collection timing');
  const finalScore = a1.samples.at(-1)[10];
  assert.ok(finalScore > 0, 'autopilot scores');
  // Leaving the finished run returns to manual play with a live ring again.
  await press('Enter', 'Enter', 13);
  await until('Module._jank_gg_debug(10) === -1 && Module._jank_gg_debug(0) === 0', 'back to menu');
  const c0 = await run('Module._jank_gg_sample_count()');
  await sleep(300);
  assert.ok(await run('Module._jank_gg_sample_count()') > c0, 'manual telemetry resumes');
  // GG-025: both Monolith strategies fold the same world into the same core
  // and leave the same final game checksum.
  const monolith = async strategy => {
    await send('Page.reload', { ignoreCache: true });
    await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'monolith boot');
    await run(`Module._jank_gg_start_monolith(7, 120, ${strategy}, 10)`);
    await until('Module._jank_gg_debug(10) > 0', 'monolith started');
    for (let n = 0; n < 2400 && await run('Module._jank_gg_debug(10)') !== 0; n++) await sleep(25);
    return run(`[Module._jank_gg_debug(11), Module._jank_gg_debug(12), Module._jank_gg_debug(13),
                 Module.UTF8ToString(Number(Module._jank_gg_checksum()))]`);
  };
  const [oc, pa] = [await monolith(1), await monolith(2)];
  assert.equal(oc[0], 6000, 'overcharge folded all cells');
  assert.equal(oc[1], 1, 'overcharge is one step');
  assert.equal(pa[0], 6000, 'partition folded all cells');
  assert.ok(pa[1] > 1, 'partition spans frames');
  assert.equal(oc[2], pa[2], 'same Monolith core');
  assert.equal(oc[3], pa[3], 'same final checksum');
  console.log(`monolith core ${oc[2]} (overcharge 1 step, partition ${pa[1]} steps), checksum ${oc[3]}`);
  console.log(`attract seed 4242 x 900: checksum ${a1.checksum} (gcs ${a1.gcs} vs disturbed ${a2.gcs}), score ${finalScore}`);
  console.log('PASS: menu, start, movement, fire, pause/resume, death, restart, checksum, determinism, telemetry, attract, monolith.');
  assert.deepEqual(errors, [], 'no console errors');
} finally {
  ws?.close();
  chrome.kill();
  await sleep(300);
  await rm(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
}
