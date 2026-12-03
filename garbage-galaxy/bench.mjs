// Deterministic 30-second GC baseline: autopilot input, rAF frame intervals,
// heap/collection counters. Usage: node bench.mjs /path/to/chromium [runs]
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const runs = Number(process.argv[3] || 3);
const seconds = Number(process.env.SECONDS || 30);
const browser = process.argv[2] || 'chromium';
const results = [];
for (let run = 0; run < runs; run++) {
  const profile = await mkdtemp(`${tmpdir()}/gg-bench-`);
  const chrome = spawn(browser, ['--headless', '--no-sandbox',
    '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-dev-shm-usage',
    `--user-data-dir=${profile}`, '--remote-debugging-port=0',
    new URL('index.html', import.meta.url).href], { stdio: 'ignore' });
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  let ws;
  try {
    let port;
    for (let n = 0; n < 200 && !port; n++)
      port = await readFile(`${profile}/DevToolsActivePort`, 'utf8').then(s => s.split('\n')[0], () => sleep(50));
    const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
    ws = new WebSocket(pages.find(p => p.type === 'page').webSocketDebuggerUrl);
    await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
    const pending = new Map(); let id = 0;
    ws.onmessage = e => { const m = JSON.parse(e.data); pending.get(m.id)?.(m); };
    const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
    const runJs = async expression =>
      (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result.result?.value;
    const until = async (expression, what) => {
      for (let n = 0; n < 1200; n++) { if (await runJs(expression)) return; await sleep(25); }
      throw Error(`timed out: ${what}`);
    };
    const key = async (key, code, vk, type) =>
      send('Input.dispatchKeyEvent', { type, key, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk });
    await send('Runtime.enable');
    await until(`typeof Module._jank_gg_debug === 'function' && Module.ctx`, 'boot');
    await key('Enter', 'Enter', 13, 'keyDown'); await sleep(120); await key('Enter', 'Enter', 13, 'keyUp');
    await until(`Module._jank_gg_debug(0) === 1`, 'playing');
    // Deterministic autopilot: a left-stick circle and a rotating aim point.
    // Both derive from the frame counter, so every run sees the same input.
    await runJs(`window.__b = {dts: [], last: 0, start: performance.now()};
      (function loop(t) {
        const b = window.__b;
        if (b.last) b.dts.push(t - b.last);
        b.last = t;
        const f = Module._jank_gg_debug(8);
        const px = Module._jank_gg_debug(2), py = Module._jank_gg_debug(3);
        const a = f / 20;
        Module.ggTouches = [
          [px + 80 * Math.cos(f / 45), py + 80 * Math.sin(f / 45)],
          [px + 220 * Math.cos(a), py + 220 * Math.sin(a)]];
        if (Module._jank_gg_debug(0) === 3) {
          Module.ggTouches = [];
          window.__restart = true;
        }
        requestAnimationFrame(loop);
      })(performance.now());`);
    const t0 = Date.now();
    while (Date.now() - t0 < seconds * 1000) {
      if (await runJs('window.__restart')) {
        await runJs('window.__restart = false');
        await key('Enter', 'Enter', 13, 'keyDown'); await sleep(120); await key('Enter', 'Enter', 13, 'keyUp');
      }
      await sleep(250);
    }
    const dts = await runJs('window.__b.dts.slice(2)');
    const stats = await runJs('Module.UTF8ToString(Number(Module._jank_gc_stats()))');
    const allocated = await runJs('Number(Module._jank_gc_allocated())');
    const checksum = await runJs('Module.UTF8ToString(Number(Module._jank_gg_checksum()))');
    const sorted = [...dts].sort((a, b) => a - b);
    const q = p => sorted[Math.floor(sorted.length * p)];
    const result = {
      run, frames: dts.length, allocated_bytes: allocated, checksum,
      p50: q(0.5), p95: q(0.95), max: sorted[sorted.length - 1],
      over16: dts.filter(x => x > 16.9).length, over33: dts.filter(x => x > 33.4).length,
      stats
    };
    results.push(result);
    console.log(JSON.stringify(result));
    await writeFile(`${here}/target/bench-${run}.json`, JSON.stringify({ result, dts }, null, 2));
  } finally {
    ws?.close(); chrome.kill(); await sleep(300);
    await rm(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
}
console.log(`browser=${browser} seconds=${seconds} runs=${runs}`);
