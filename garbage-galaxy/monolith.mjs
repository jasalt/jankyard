// GG-025 Monolith measurement: for each page and strategy, start a fresh
// page, begin play, trigger the encounter from the page button path, wait for
// completion and report the core checksum, peak GC heap, wasm memory, longest
// frame, elapsed encounter time and collections during the encounter.
//
//   [PAGES=index.html,stopwatch.html,phaser.html ROUNDS=3] node monolith.mjs /path/to/chromium
//
// Rounds are interleaved (page x strategy order rotates per round). All runs
// must produce the same core checksum.
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir, loadavg } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const browser = process.argv[2] || 'chromium';
const pages = (process.env.PAGES || 'index.html').split(',');
const rounds = Number(process.env.ROUNDS || 3);
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function measure(page, strategy) {
  const profile = await mkdtemp(`${tmpdir()}/gg-mono-`);
  const chrome = spawn(browser, ['--headless', '--no-sandbox',
    '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-dev-shm-usage',
    `--user-data-dir=${profile}`, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
  let ws;
  try {
    let port;
    for (let n = 0; n < 200 && !port; n++)
      port = await readFile(`${profile}/DevToolsActivePort`, 'utf8').then(s => s.split('\n')[0], () => sleep(50));
    const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
    ws = new WebSocket(targets.find(p => p.type === 'page').webSocketDebuggerUrl);
    await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
    const pending = new Map(); let id = 0; const errors = [];
    ws.onmessage = e => {
      const m = JSON.parse(e.data); pending.get(m.id)?.(m);
      if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.text);
      if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error')
        errors.push(m.params.args.map(a => a.value).join(' '));
    };
    const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
    const js = async expression => {
      const r = (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result;
      if (r.exceptionDetails) throw Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text);
      return r.result?.value;
    };
    const until = async (expression, what, limit = 4000) => {
      for (let n = 0; n < limit; n++) { if (await js(expression).catch(() => false)) return; await sleep(25); }
      throw Error(`${page} ${strategy}: timed out: ${what}\n${errors.join('\n')}`);
    };
    await send('Runtime.enable');
    await send('Page.navigate', { url: new URL(page, import.meta.url).href });
    await until(`typeof Module !== 'undefined' && typeof Module._jank_gg_debug === 'function' && Module._jank_gg_sample_count() > 0`, 'boot');
    // Deterministic attract run (collects and resets the telemetry ring at
    // start) with the encounter scheduled at tick 60. The window covers the
    // whole run: 60 frames before, the encounter, and the frames after.
    const frames = 240;
    await js(`Module._jank_gg_start_monolith(20261203, ${frames}, ${strategy === 'overcharge' ? 1 : 2}, 60)`);
    await until('Module._jank_gg_debug(10) > 0', 'attract started');
    await until('Module._jank_gg_debug(10) === 0', 'attract finished', 20000);
    const s0 = 0;
    if (await js('Module._jank_gg_debug(11)') < 6000) throw Error(`${page} ${strategy}: encounter incomplete`);
    const r = await js(`(() => {
      const n = Module._jank_gg_sample_count(), f = (i, k) => Module._jank_gg_sample(i, k);
      const rows = [];
      for (let i = ${s0}; i < n; i++) rows.push([f(i, 12), f(i, 0), f(i, 1), f(i, 2), f(i, 5), f(i, 6), f(i, 7), f(i, 11), f(i, 10), f(i, 13), f(i, 14)]);
      return { rows, checksum: Module.UTF8ToString(Number(Module._jank_gg_checksum())), core: Module._jank_gg_debug(13), steps: Module._jank_gg_debug(12), world: Module._jank_gg_debug(15) };
    })()`);
    // Encounter window: from the first frame with a long step or the request
    // frame to the frame where the folded count reached the total.
    const rows = r.rows;
    const raf = rows.map(x => x[0]);
    const dts = raf.slice(1).map((x, i) => x - raf[i]);
    const work = rows.map(x => x[3]);
    const events = rows.filter(x => x[5]);
    return {
      page, strategy, core: r.core, checksum: r.checksum, steps: r.steps, world_live: r.world,
      peak_heap_mb: +(Math.max(...rows.map(x => x[1])) / 2 ** 20).toFixed(1),
      peak_used_mb: +(Math.max(...rows.map(x => x[1] - x[2])) / 2 ** 20).toFixed(1),
      peak_wasm_mb: +(Math.max(...rows.map(x => x[7])) / 2 ** 20).toFixed(1),
      allocated_mb: +((rows.at(-1)[8] - rows[0][8]) / 2 ** 20).toFixed(1),
      longest_work_ms: +Math.max(...work).toFixed(1),
      longest_raf_ms: +Math.max(...dts).toFixed(1),
      encounter_work_ms: +work.reduce((a, b) => a + b, 0).toFixed(1),
      gc_cycles: rows.at(-1)[4] - rows[0][4],
      gc_events: events.reduce((a, x) => a + x[9], 0),
      gc_event_ms_max: +Math.max(0, ...events.map(x => x[10])).toFixed(1),
      gc_frame_ms_max: +Math.max(0, ...events.map(x => x[6])).toFixed(1),
      gc_event_ms_total: +events.reduce((a, x) => a + x[6], 0).toFixed(1),
      errors
    };
  } finally {
    ws?.close(); chrome.kill(); await sleep(300);
    await rm(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
}

const combos = pages.flatMap(p => ['overcharge', 'partition'].map(s => [p, s]));
const results = [];
for (let round = 0; round < rounds; round++) {
  for (let k = 0; k < combos.length; k++) {
    const [page, strategy] = combos[(k + round) % combos.length];
    const load1 = +loadavg()[0].toFixed(2);
    const r = { round, load1, ...await measure(page, strategy) };
    results.push(r);
    console.log(JSON.stringify(r));
  }
}
const median = xs => [...xs].sort((a, b) => a - b)[xs.length >> 1];
const keys = ['steps', 'world_live', 'peak_heap_mb', 'peak_used_mb', 'peak_wasm_mb', 'allocated_mb', 'longest_work_ms',
  'longest_raf_ms', 'encounter_work_ms', 'gc_cycles', 'gc_events', 'gc_event_ms_max', 'gc_frame_ms_max', 'gc_event_ms_total'];
console.log(`\nbrowser=${browser} rounds=${rounds} cells=6000 batch=200 order=rotating`);
console.log(['page', 'strategy', ...keys].join('\t'));
for (const [page, strategy] of combos) {
  const rs = results.filter(r => r.page === page && r.strategy === strategy);
  console.log([page, strategy, ...keys.map(k => {
    const v = rs.map(r => r[k]); return `${median(v)} [${Math.min(...v)}-${Math.max(...v)}]`; })].join('\t'));
}
const cores = new Set(results.map(r => r.core));
console.log(`core checksums=${[...cores].join(',')} load1 ${Math.min(...results.map(r => r.load1))}-${Math.max(...results.map(r => r.load1))}`);
if (cores.size !== 1) { console.error('FAIL: strategies/pages disagree on the core checksum'); process.exitCode = 1; }
if (results.some(r => r.errors.length)) { console.error('FAIL: console errors'); process.exitCode = 1; }
await writeFile(`${here}/target/monolith-summary.json`, JSON.stringify({ browser, rounds, results }, null, 2));
