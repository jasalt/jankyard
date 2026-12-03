// Chromium smoke test via DevTools with real input: menu click, Space, P, ENTER.
// Usage: [PAGE=desktop-main.html] node test.mjs [/path/to/chromium]   (Node >= 22, no npm dependencies)
import { readFile, writeFile, mkdtemp } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const here = dirname(fileURLToPath(import.meta.url));
const profile = await mkdtemp(`${tmpdir()}/janky-`);
const chrome = spawn(process.argv[2] || 'chromium', ['--headless', '--no-sandbox',
  '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-dev-shm-usage',
  `--user-data-dir=${profile}`, '--remote-debugging-port=0', new URL(process.env.PAGE || 'index.html', import.meta.url).href], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
const MENU = 0, PLAYING = 1, PAUSED = 2, OVER = 3;
let ws;
try {
  let port;
  for (let n = 0; n < 100 && !port; n++)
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
  const run = async expression =>
    (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result.result?.value;
  const until = async (expression, what) => {
    for (let n = 0; n < 400; n++) { if (await run(expression)) return; await sleep(25); }
    throw Error(`timed out: ${what}\n${errors.join('\n')}`);
  };
  const shot = async name => writeFile(`${here}/target/${name}.png`,
    Buffer.from((await send('Page.captureScreenshot')).result.data, 'base64'));
  // Read-only probes of the jank state (main.cpp jank_test_state) and collector counters.
  const st = i => run(`Module._jank_test_state(${i})`);
  const stats = () => run(`Module.UTF8ToString(Number(Module._jank_gc_stats()))`);
  // Raylib polls input once per frame, so hold presses across a slow headless frame.
  const key = async (key, code, vk, type) =>
    send('Input.dispatchKeyEvent', { type, key, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk });
  const press = async (k, code, vk) => { await key(k, code, vk, 'keyDown'); await sleep(150); await key(k, code, vk, 'keyUp'); };

  const touchMode = process.env.TOUCH === '1';
  if (touchMode) await send('Emulation.setTouchEmulationEnabled', { enabled: true });
  await send('Runtime.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 820, height: 480, deviceScaleFactor: 1, mobile: false });
  const t0 = Date.now();
  const tStart = Date.now();
  await until(`!!Module.ctx && typeof Module._jank_test_state === 'function'`, 'Wasm start + jank init');
  await until(`Module._jank_test_state(3) === ${MENU}`, 'main menu');
  console.log(`menu after ${Date.now() - t0} ms; ${await stats()}`);
  await shot('web-menu');

  const [x, y] = await run(`(r => [r.x + r.width / 2, r.y + r.height / 2])(Module.canvas.getBoundingClientRect())`);
  const touch = down => send('Input.dispatchTouchEvent', {
    type: down ? 'touchStart' : 'touchEnd', touchPoints: down ? [{ x, y }] : [] });
  if (!touchMode) await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
  for (const type of ['mousePressed', 'mouseReleased']) {
    if (touchMode) await touch(type === 'mousePressed');
    else await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
    await sleep(150);
  }
  await until(`Module._jank_test_state(3) === ${PLAYING}`, 'raygui "New game" click starts play');

  // Autopilot: hold real Space while the bird is below the next gap's centre.
  // Frames are counted while the autopilot plays, so the rate covers real gameplay frames.
  await run(`window.frames_ = 0; window.dts_ = []; window.last_ = 0;
    (function f(t) { frames_++; if (last_) dts_.push(t - last_); last_ = t; requestAnimationFrame(f); })(performance.now())`);
  const tPlay = await run('performance.now()');
  let down = false;
  const lift = async want => {
    if (want === down) return;
    down = want;
    if (touchMode) await touch(want);
    else await key(' ', 'Space', 32, want ? 'keyDown' : 'keyUp');
  };
  for (let n = 0; n < 3000 && (await st(1)) < 300; n++) {
    assert.equal(await st(3), PLAYING, `crashed at score ${await st(1)}`);
    await lift((await st(0)) > (await st(2)) + 5);
    await sleep(8);
  }
  await lift(false);
  const score = await st(1);
  assert.ok(score >= 300, `score ${score}`);
  await shot('web-playing');
  const fps = await run(`1000 * frames_ / (performance.now() - ${tPlay})`);
  const slowest = await run('Math.max(...dts_)');

  await press('p', 'KeyP', 80);
  await until(`Module._jank_test_state(3) === ${PAUSED}`, 'P pauses');
  const y0 = await st(0); await sleep(300);
  assert.equal(await st(0), y0, 'bird frozen while paused');
  await shot('web-paused');
  await press('p', 'KeyP', 80);
  await until(`Module._jank_test_state(3) === ${PLAYING}`, 'P resumes');

  await until(`Module._jank_test_state(3) === ${OVER}`, 'bird falls to game over');
  await shot('web-game-over');
  if (touchMode) { await touch(true); await sleep(150); await touch(false); }
  else await press('Enter', 'Enter', 13);
  await until(`Module._jank_test_state(3) === ${MENU}`, 'ENTER returns to the menu');
  await shot('web-restarted');
  assert.deepEqual(errors, []);
  const secs = (Date.now() - tStart) / 1000;
  console.log(`passed in ${secs.toFixed(1)} s, allocated ${(await run('Number(Module._jank_gc_allocated())') / 2 ** 20).toFixed(1)} MiB: ${touchMode ? 'touch' : 'keyboard/mouse'} to score ${score}, P pause/resume, game over, return to menu; `
    + `${fps.toFixed(1)} fps, slowest frame ${slowest.toFixed(1)} ms; ${await stats()}; screenshots in target/`);
} finally { ws?.close(); chrome.kill(); }
