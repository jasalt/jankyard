// Chromium smoke test via DevTools: falls, restarts on click, scores with Space.
// Usage: node test.mjs [/path/to/chromium]   (Node >= 22, no npm dependencies)
import { readFile, writeFile, mkdtemp } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const here = dirname(fileURLToPath(import.meta.url));
const profile = await mkdtemp(`${tmpdir()}/flappy-`);
const chrome = spawn(process.argv[2] || 'chromium', ['--headless', '--no-sandbox',
  '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-dev-shm-usage',
  `--user-data-dir=${profile}`, '--remote-debugging-port=0', `file://${here}/index.html`], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let ws;
try {
  let port;
  for (let n = 0; n < 100 && !port; n++) {
    port = await readFile(`${profile}/DevToolsActivePort`, 'utf8').then(s => s.split('\n')[0], () => sleep(50));
  }
  const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  ws = new WebSocket(pages.find(p => p.type === 'page').webSocketDebuggerUrl);
  await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
  const pending = new Map(); let id = 0;
  ws.onmessage = e => { const m = JSON.parse(e.data); pending.get(m.id)?.(m); };
  const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const run = async expression => {
    const { result } = await send('Runtime.evaluate', { expression, returnByValue: true });
    if (result.exceptionDetails) throw Error(JSON.stringify(result.exceptionDetails));
    return result.result.value;
  };
  const until = async (expression, what) => {
    for (let n = 0; n < 200; n++) { if (await run(expression)) return; await sleep(25); }
    throw Error(`timed out: ${what}`);
  };
  // Raylib detects presses by polling once per frame, so hold inputs across a slow headless frame.
  const key = async () => {
    for (const type of ['keyDown', 'keyUp']) {
      await send('Input.dispatchKeyEvent', { type, key: ' ', code: 'Space', windowsVirtualKeyCode: 32 });
      if (type === 'keyDown') await sleep(150);
    }
  };

  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 640, deviceScaleFactor: 1, mobile: false });
  await until(`typeof Module?._over === 'function' && !!Module.ctx`, 'Wasm start');
  await until(`Module._over()`, 'bird falls to game over');
  const shot = async name => writeFile(`${here}/target/${name}.png`,
    Buffer.from((await send('Page.captureScreenshot')).result.data, 'base64'));
  await shot('game-over');
  const box = await run(`(r => [r.x + r.width / 2, r.y + r.height / 2])(Module.canvas.getBoundingClientRect())`);
  for (const type of ['mousePressed', 'mouseReleased']) {
    await send('Input.dispatchMouseEvent', { type, x: box[0], y: box[1], button: 'left', clickCount: 1 });
    if (type === 'mousePressed') await sleep(150);
  }
  await until(`!Module._over()`, 'click restarts');

  // Autopilot: real Space key events whenever the bird sinks below the next gap's center.
  for (let n = 0; n < 400 && !(await run('Module._score() >= 2')); n++) {
    if (await run('Module._over()')) throw Error(`crashed at score ${await run('Module._score()')}`);
    const low = await run(`(() => { let next = [0,1,2].filter(i => Module._pipe_x(i) + 70 > 136)
      .sort((a, b) => Module._pipe_x(a) - Module._pipe_x(b))[0];
      return Module._bird_y() > Module._pipe_gap(next) + 85 })()`);
    if (low) await key();
    await sleep(16);
  }
  const score = await run('Module._score()');
  assert.ok(score >= 2, `score ${score}`);
  assert.equal(await run(`document.getElementById('error').textContent`), '');
  await shot('playing');
  console.log(`Browser test passed: fall → game over, click restart, Space flaps to score ${score}; screenshots in target/`);
} finally { ws?.close(); chrome.kill(); }
