// Deterministic GC baseline over a jank attract run (default 1800 frames,
// i.e. 30 s at 60 Hz). Usage: [SEED=n FRAMES=n] node bench.mjs /path/to/chromium [runs]
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const runs = Number(process.argv[3] || 3);
const frames = Number(process.env.FRAMES || 1800);
const seed = Number(process.env.SEED || 20261203);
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
    // GG-022 attract mode: input is computed in jank from model + tick, so the
    // run replays identically on every collector build. The ring covers
    // exactly the run frames.
    await runJs(`Module._jank_gg_start_attract(${seed}, ${frames})`);
    await until('Module._jank_gg_debug(10) > 0', 'attract started');
    for (let n = 0; n < frames * 4 && await runJs('Module._jank_gg_debug(10)') !== 0; n++) await sleep(50);
    const t = JSON.parse(await runJs(`(p => { const s = Module.UTF8ToString(Number(p)); Module._free(p); return s; })(Module._jank_gg_telemetry_json())`));
    const raf = t.samples.map(s => s[0]);
    const dts = raf.slice(1).map((x, i) => x - raf[i]);
    const work = t.samples.map(s => s[3]);
    const allocated = t.samples.at(-1)[11] - t.samples[0][11];
    const { checksum, gcs, gc_ms, gc_max_ms } = t;
    const stats = `gcs=${gcs} avg_ms=${(gc_ms / Math.max(1, gcs)).toFixed(2)} max_ms=${gc_max_ms.toFixed(2)} heap=${t.samples.at(-1)[1]}`;
    const sorted = [...dts].sort((a, b) => a - b);
    const q = p => sorted[Math.floor(sorted.length * p)];
    const result = {
      run, frames: t.samples.length, allocated_bytes: allocated, checksum,
      work_p50: [...work].sort((a, b) => a - b)[work.length >> 1], work_max: Math.max(...work),
      p50: q(0.5), p95: q(0.95), max: sorted[sorted.length - 1],
      over16: dts.filter(x => x > 16.9).length, over33: dts.filter(x => x > 33.4).length,
      stats
    };
    results.push(result);
    console.log(JSON.stringify(result));
    await writeFile(`${here}/target/bench-${run}.json`, JSON.stringify({ result, telemetry: t }));
  } finally {
    ws?.close(); chrome.kill(); await sleep(300);
    await rm(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
}
const sums = new Set(results.map(r => r.checksum));
console.log(`browser=${browser} seed=${seed} frames=${frames} runs=${runs} checksums=${[...sums].join(',')}`);
if (sums.size !== 1) { console.error('FAIL: attract checksum differs between runs'); process.exitCode = 1; }
