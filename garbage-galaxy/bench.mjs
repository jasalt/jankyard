// Interleaved collector comparison over a deterministic jank attract run.
//
//   [SEED=n FRAMES=n PAGES=index.html,stopwatch.html WARMUP=1] \
//     node bench.mjs /path/to/chromium [rounds]
//
// Each round opens every page once in a fresh browser profile (order rotates
// per round), runs the same seed/frame count, and exports the native
// telemetry. Runs are interleaved, never all-of-one-then-all-of-other. One
// unrecorded warm-up round runs first. All pages must reach the same final
// checksum, otherwise the comparison is invalid and the script fails.
import { readFile, writeFile, mkdtemp, rm, stat } from 'node:fs/promises';
import { spawn } from 'node:child_process';
import { tmpdir, loadavg } from 'node:os';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const browser = process.argv[2] || 'chromium';
const rounds = Number(process.argv[3] || 3);
const frames = Number(process.env.FRAMES || 1800);
const seed = Number(process.env.SEED || 20261203);
const pages = (process.env.PAGES || 'index.html').split(',');
const warmup = Number(process.env.WARMUP ?? 1);
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function measure(page) {
  const profile = await mkdtemp(`${tmpdir()}/gg-bench-`);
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
    const pending = new Map(); let id = 0;
    ws.onmessage = e => { const m = JSON.parse(e.data); pending.get(m.id)?.(m); };
    const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
    const js = async expression => {
      const r = (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result;
      if (r.exceptionDetails) throw Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text);
      return r.result?.value;
    };
    const until = async (expression, what, limit = 2400) => {
      for (let n = 0; n < limit; n++) { if (await js(expression).catch(() => false)) return; await sleep(25); }
      throw Error(`${page}: timed out: ${what}`);
    };
    await send('Runtime.enable');
    // Startup: navigation start to the first frame boundary with jank loaded.
    const t0 = Date.now();
    await send('Page.navigate', { url: new URL(page, import.meta.url).href });
    await until(`typeof Module !== 'undefined' && typeof Module._jank_gg_sample_count === 'function'
                 && Module._jank_gg_sample_count() > 0`, 'boot');
    const startup_ms = Date.now() - t0;
    await js(`Module._jank_gg_start_attract(${seed}, ${frames})`);
    await until('Module._jank_gg_debug(10) > 0', 'attract started');
    await until('Module._jank_gg_debug(10) === 0', 'attract finished', frames * 8);
    const t = JSON.parse(await js(`(p => { const s = Module.UTF8ToString(Number(p)); Module._free(p); return s; })(Module._jank_gg_telemetry_json())`));
    return { startup_ms, t };
  } finally {
    ws?.close(); chrome.kill(); await sleep(300);
    await rm(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
}

const q = (xs, p) => { const s = [...xs].sort((a, b) => a - b); return s[Math.min(s.length - 1, Math.floor(s.length * p))]; };
const median = xs => q(xs, 0.5);

function summarize(page, startup_ms, t) {
  const S = t.samples;
  const raf = S.map(s => s[0]);
  const dts = raf.slice(1).map((x, i) => x - raf[i]);
  const work = S.map(s => s[3]);
  // Event durations recorded per frame (FULL=1, STOP=2, SLICE=3).
  const evFrames = S.filter(s => s[7]);
  const events = evFrames.map(s => s[8]);
  return {
    page, collector: t.collector, memory: t.memory, commit: t.commit, checksum: t.checksum,
    frames: S.length, startup_ms,
    allocated_mb: +((S.at(-1)[11] - S[0][11]) / 2 ** 20).toFixed(1),
    heap_mb_end: +(S.at(-1)[1] / 2 ** 20).toFixed(1),
    heap_mb_max: +(Math.max(...S.map(s => s[1])) / 2 ** 20).toFixed(1),
    gc_cycles: S.at(-1)[6] - S[0][6],
    events: evFrames.reduce((a, s) => a + s[13], 0), event_kinds: [...new Set(evFrames.map(s => s[7]))],
    event_ms_total: +events.reduce((a, b) => a + b, 0).toFixed(2),
    event_ms_max: +Math.max(0, ...evFrames.map(s => s[14])).toFixed(2),
    work_p50: median(work), work_p99: q(work, 0.99), work_max: Math.max(...work),
    raf_p50: +median(dts).toFixed(1), raf_p95: +q(dts, 0.95).toFixed(1), raf_max: +Math.max(...dts).toFixed(1),
    raf_over_16_9: dts.filter(x => x > 16.9).length, raf_over_33_4: dts.filter(x => x > 33.4).length
  };
}

const sizes = Object.fromEntries(await Promise.all(pages.map(async p =>
  [p, (await stat(new URL(p, import.meta.url))).size])));
const results = [];
const total = rounds + warmup;
for (let round = 0; round < total; round++) {
  const order = pages.map((_, i) => pages[(i + round) % pages.length]);
  for (const page of order) {
    const load = loadavg()[0];
    const { startup_ms, t } = await measure(page);
    if (round < warmup) { console.log(`warm-up ${page}: checksum ${t.checksum}`); continue; }
    const r = { round: round - warmup, load1: +load.toFixed(2), ...summarize(page, startup_ms, t) };
    results.push(r);
    console.log(JSON.stringify(r));
    await writeFile(`${here}/target/bench-${page.replace('.html', '')}-${r.round}.json`, JSON.stringify({ result: r, telemetry: t }));
  }
}

console.log(`\nbrowser=${browser} seed=${seed} frames=${frames} rounds=${rounds} warmup=${warmup} order=rotating`);
const keys = ['startup_ms', 'allocated_mb', 'heap_mb_max', 'gc_cycles', 'events', 'event_ms_total', 'event_ms_max',
  'work_p50', 'work_p99', 'work_max', 'raf_p95', 'raf_max', 'raf_over_16_9'];
console.log(['page', 'size_mb', ...keys].join('\t'));
for (const page of pages) {
  const rs = results.filter(r => r.page === page);
  console.log([page, (sizes[page] / 2 ** 20).toFixed(1),
    ...keys.map(k => { const v = rs.map(r => r[k]); return `${median(v)} [${Math.min(...v)}-${Math.max(...v)}]`; })].join('\t'));
}
const sums = new Set(results.map(r => r.checksum));
console.log(`checksums=${[...sums].join(',')} host load1 ${Math.min(...results.map(r => r.load1))}-${Math.max(...results.map(r => r.load1))}`);
if (sums.size !== 1) { console.error('FAIL: attract checksum differs between pages/runs'); process.exitCode = 1; }
await writeFile(`${here}/target/bench-summary.json`, JSON.stringify({ browser, seed, frames, rounds, warmup, sizes, results }, null, 2));
