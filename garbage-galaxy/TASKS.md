# Garbage Galaxy — tasks

## How to use this file

- `[ ]` is pending and `[x]` is complete.
- Tasks have stable **GG-nnn** IDs; reference them in commits and test notes.
- Move completed items to **Done** with the commit hash and measured evidence.
- Keep one next playable milestone in **Now**. **Next** is required follow-up;
  **Later** is deliberately out of the current critical path.
- Update the relevant design/architecture document if a task changes scope.
- Performance completion requires configuration, browser and run counts. A
  visual effect or a single successful run is not a performance result.

## Now — playable default vertical slice

- [ ] **GG-016 — Publish the first playable static page.**  
  Add deployment instructions and a live/source link only after deployment.
  Acceptance: self-contained default page works from `file://` and the deployed
  HTTPS URL.

## Next — observatory and collector fleet

- [ ] **GG-026 — Add the Archive encounter.**  
  Vary retained history while holding allocation rate approximately constant.
  Acceptance: measurements distinguish live-set pressure from churn frequency.

- [ ] **GG-027 — Add a controlled ceiling arena.**  
  Use a small maximum-memory build and report completion or `bad_alloc` without
  risking a multi-gigabyte browser allocation. Keep this outside normal play.

- [ ] **GG-028 — Add laboratory collector variants.**  
  Expose no-spill incremental slices and GC-off only in a clearly labeled lab.
  Document the no-spill slice regression; do not offer unsafe manual VDB without
  barriers.

## Next — visual polish and release hardening

- [ ] **GG-030 — Add the complete initial enemy roster.**  
  Churnling, Anchor, Splitter and Archivist with deterministic distinct behavior
  and readable silhouettes.

- [ ] **GG-031 — Add overclock and wave progression.**  
  Tie allocation pressure and score multiplier to a player-controlled risk
  decision without changing rules between collector builds.

- [ ] **GG-032 — Implement collection effects.**  
  Add schematic shockwaves, dissolving unreachable structures and measured
  pause glitches. Never claim per-object collector introspection or conceal real
  frame stalls.

- [ ] **GG-033 — Add neon presentation.**  
  Parallax memory grid, additive trails, restrained bloom, screen shake and
  optional audio. Profile to ensure rendering does not hide the Jank/GC workload.

- [ ] **GG-034 — Add menus, results and accessibility controls.**  
  Include independent gameplay and performance results, reduced flash/shake,
  sound toggle and readable plain-text collector names.

- [ ] **GG-035 — Validate browser and input targets.**  
  Record Chromium and available Safari/iOS results separately. Check touch,
  WebGL failure messages, native64 gating and orphaned browser cleanup.

- [ ] **GG-036 — Run the reproducible benchmark matrix.**  
  Interleave at least three runs per selected mode after warm-up and host-load
  checks. Publish raw JSON and avoid unsupported cross-browser or native claims.

## Later — advanced laboratories

- [ ] **GG-040 — Regex Hydra native-resource encounter.**  
  Compare GC heap with native malloc for regex/ex-info churn, with and without
  destructor finalizers. Keep failure variants isolated.

- [ ] **GG-041 — Exception Warden lifetime encounter.**  
  Exercise thrown values under GC with exception roots linked. Keep unprotected
  runs explicitly expected-failure and out of normal gameplay.

- [ ] **GG-042 — WasmGC host-handle playground.**  
  Visualize rooted slots, generations and real WasmGC struct survival. Test
  `FinalizationRegistry` cleanup and cross-heap cycles without presenting JS
  cleanup as deterministic Jank destruction.

- [ ] **GG-043 — Investigate write-barrier-driven manual VDB.**  
  Only after a probe covers pointer stores, `memory.copy`, partial stores, libc
  and collector recursion. Do not enable a known-corrupt configuration merely
  to create a dramatic game mode.

- [ ] **GG-044 — Investigate precise compiler shadow roots.**  
  Compare code size, retention and release controls against conservative Binaryen
  spilling. Preserve the default build unless the result is a clear improvement.

## Done

- [x] **GG-025 — Monolith encounter.**  
  `monolith.jank` generates 6000 procedural cells (tile vectors, link maps,
  strings; ~250 MB allocated in total) and folds them into a small core (FNV
  hash, ore count, top-8 cells). Overcharge builds the whole world as one
  vector in a single step, then folds it. Partition generates and folds 200
  cells per step over 30 frames, keeping only the core in the model between
  frames. Triggers: in-game keys 1/2 and page buttons. Attract runs schedule
  it through `jank_gg_start_monolith(seed, frames, strategy, tick)` so it is
  part of the replayable input. `test.mjs` asserts the same core and final
  checksum for both strategies on all three ships (core 338789117, checksum
  1790520356 for seed 7). The telemetry samples gained `event_count` and
  `event_max_ms`, so a frame with several collections reports its longest
  single pause separately from the sum.

  `monolith.mjs`: 3 interleaved rounds (rotating page×strategy order, fresh
  profile per run), seed 20261203, encounter at tick 60 of 240, Chromium 158
  headless SwiftShader, host load1 2.8–5.2 (8 vCPU). Every one of the 18 runs
  gave core 3572055771 and game checksum 1776545386. Medians [min–max]:

  | ship / strategy | peak GC heap | wasm memory | longest frame | encounter work | GCs | longest single pause |
  |---|---|---|---|---|---|---|
  | Gatekeeper overcharge | 250.2 MB | 299.8 MB | 399.6 ms (394.9–500.1) | 646 ms | 1 | 5.3 ms (after the step) |
  | Gatekeeper partition | 66.2 MB | 83.6 MB | 33.3 ms (28.7–43.7) | 629 ms | 15 | 3.3 ms |
  | Stopwatch overcharge | 34.2 MB | 48.3 MB | 474.5 ms (469.9–479.4) | 743 ms | 13 | 15.2 ms (145 ms in that frame) |
  | Stopwatch partition | 26.2 MB | 40.3 MB | 33.3 ms (30.5–38.1) | 639 ms | 10 | 3.6 ms |
  | Phaser overcharge | 24.4 MB | 40.0 MB | 676.5 ms (655.3–728.9) | 968 ms | 61 stopped | 11.9 ms stopped (347 ms in that frame) |
  | Phaser partition | 17.6 MB | 27.8 MB | 48.4 ms (41.4–52.2) | 911 ms | 161 stopped | 4.2 ms stopped |

  Findings:
  - Under Gatekeeper, overcharge has no collector to blame for its long
    frame, but it grows wasm memory to 300 MB because nothing is reclaimed
    until the step returns.
  - The spill ships bound the heap during the same step but make it longer.
  - Partition is the best overall on every ship: frames stay near 30 ms,
    with total work similar to overcharge.
  - Phaser's stopped-phase figures exclude its unexposed marking increments,
    which the higher work totals include.
  - The capped-arena `bad_alloc` outcome is GG-027 and is not covered here.

- [x] **GG-023 — Stopwatch.**  
  `COLLECTOR=stopwatch ./build` links the same objects with patched
  `--spill-pointers` (`./build-binaryen`: Binaryen ec93a4a plus the flappy
  wasm64 patch, built privately under `target/`; the scratch checkout is not
  touched). BDWGC stays enabled and collects at any allocation, including
  inside `step!`/`draw!`; full collections are timed START→END with
  `GC_set_on_collection_event`. `test.mjs` passes with the same checksums
  (3791396932 idle at frame 600, 1739581390 for attract seed 4242 × 900).
  `bench.mjs`, 3 interleaved rounds with rotating order after a warm-up
  round, seed 20261203 × 1800 frames, Chromium 158 headless SwiftShader,
  host load1 3.0–6.1 (8 vCPU; not a quiet host). Checksum 3502606543 on
  every run:

  | | Gatekeeper | Stopwatch |
  |---|---|---|
  | page size | 7.1 MB | 13.4 MB |
  | startup | 738 ms (710–741) | 1014 ms (991–1077) |
  | allocated | 74 MB | 74 MB |
  | max GC heap | 66.2 MB | 26.2 MB |
  | full collections | 4 | 3 |
  | total pause | 17.4 ms (16.1–18.8) | 17.0 ms (15.9–19.0) |
  | max pause | 5.6 ms (5.1–6.8) | 7.9 ms (6.4–9.6) |
  | work p50 / p99 / max | 1.1 / 3.5 / 10.9 ms | 1.1 / 1.9 / 14.7 ms |
  | rAF p95 / max | 17.0 / 39.6 ms | 17.0 / 41.3 ms |

  Stopwatch keeps a 2.5× smaller heap for +89% page size and +37% startup.
  Its pauses land inside a frame. Frame-time differences are within host
  noise.

- [x] **GG-024 — Phaser.**  
  `COLLECTOR=phaser ./build`: spill plus `GC_enable_incremental()` with
  default VDB (no write barriers). Observability limit, also stated in the
  in-game label: only stopped phases are visible (`GC_EVENT_MARK_START`→
  `MARK_END`, drawn as STOP). The incremental marking work between them
  (`GC_mark_some` inside allocations) emits no event and is not estimated;
  `work_ms` per frame includes it. Same checksums in `test.mjs` and the bench
  (3502606543). Same 3-round interleaved bench: 13.4 MB page, startup
  1033 ms, max heap 17.3 MB, 48 cycles each ending in one stopped phase,
  stopped total 228 ms (201–239), stopped max 8.2 ms (8.1–8.6), work
  p50/p99/max 1.2/6.4/16.3 ms, rAF p95 17.0 ms. The 48 stopped phases are
  not comparable to Gatekeeper's 4 full collections: they are cycles under a
  much smaller heap, and their total excludes the unexposed marking
  increments. Compare whole-run work instead: p99 6.4 ms vs 3.5 ms.

- [x] **GG-022 — Deterministic attract mode and JSON export.**  
  `attract.jank` computes autopilot input in jank from the model and the
  tick: it aims at the nearest enemy, backs off when close, orbits otherwise and
  restarts after game over. `jank_gg_start_attract(seed, frames)` starts a run
  at a frame boundary: collect, reset the ring, then record exactly `frames`
  samples. The page's attract button and "Download telemetry JSON" export
  commit, browser UA, collector, memory mode, threshold, seed, label, frame
  count, final checksum, GC totals and the raw samples. `test.mjs`: seed 4242
  × 900 frames gives checksum 1739581390 both undisturbed (2 GCs) and with a
  forced collection every 97 ms (154 GCs), so collection timing does not
  leak into the simulation. `bench.mjs` now uses attract runs:
  3 × 1800 frames, seed 20261203, all checksum 3502606543. Work
  (step+draw+collect) median 1.0 ms, max 12.1–15 ms; rAF p50 16.7 ms,
  p95 17.0–17.1 ms; 4 full collections of 2.8–3.4 ms avg (max 3.5–4.1 ms);
  ~76.8 MB allocated per run (Chromium 158 headless SwiftShader).

- [x] **GG-020 — Native frame telemetry.**  
  `main.cpp` keeps a fixed 16384-sample POD ring written at the frame
  boundary (no jank allocation): rAF timestamp, frame/step/draw ms, GC heap,
  free bytes, wasm memory, total allocation, `gc_no`, event kind/duration,
  entities and score. `jank_gg_sample(i, field)` reads it;
  `jank_gg_telemetry_json()` builds JSON only on demand. The checksum at frame
  600 is unchanged (3791396932), so the step/draw split did not alter the
  simulation.

- [x] **GG-021 — Heap skyline and frame graph.**  
  Native `gg_draw_telemetry` reads the ring directly (Tab toggles). The
  skyline shows used bytes (heap minus free); the frame graph shows the rAF
  interval with step+draw+collect work overlaid. FULL, STOP and SLICE events
  get distinct colors and labels. `test.mjs` forces a collection, checks that
  it lands at the returned sample index as a FULL event with a measured
  duration (2.2–4.6 ms) and that `gc_no` goes up by one. Passes keyboard and
  touch runs (Chromium 158 headless, 2 runs each); also checked by eye in
  headed agent-browser.

- [x] **GG-010 — Bootstrap the full-runtime AOT project.**  
  `build` adapts the flappy-bird recipe (same pins and `jank-wasm.patch`),
  `main.cpp` is the frame-boundary host, `shell.html` is self-contained.
  Clean build compiled 170 objects; incremental relink is seconds. No
  `EM_BINARYEN_ROOT`, no upstream jank changes. Headed `agent-browser` run on
  Chromium 158 via waypipe renders the arena from `file://`.

- [x] **GG-011 — Render the arena.**  
  raylib gradient + memory grid, player triangle, enemy squares, projectiles,
  HUD (score, seed, kills, entities, lives). No console errors in the CDP test.

- [x] **GG-012 — Deterministic model.**  
  32-bit LCG, persistent player/enemy/projectile maps, fixed-step movement and
  a 32-bit FNV checksum. `test.mjs` reloads twice and asserts the same checksum
  at frame 600 (3791396932 on seed 20261203, idle input).

- [x] **GG-013 — Core gameplay.**  
  Shooting, collisions, enemy removal, score, three deaths -> game over, Enter
  reset. CDP test: menu, Enter start, WASD movement, mouse fire, P pause/resume,
  death, restart, all with no console errors.

- [x] **GG-014 — Touch input.**  
  Touch state is tracked in `shell.html` (raylib's emscripten touch callbacks
  did not fire for synthetic CDP touches) and read through `gg_touch_*` EM_JS.
  Left half moves toward the touch, right half aims/fires, top-right pauses.
  `TOUCH=1 node test.mjs` passes move + fire with real CDP touch events.

- [x] **GG-015 — Default GC baseline.**  
  Roots registered in `main.cpp`, Var metadata trimmed in `web.jank`.
  `bench.mjs`: deterministic autopilot, 30 s, 3 runs, Chromium 158 headless
  SwiftShader, lowered memory, GC threshold 16 MiB. ~1800 frames/run,
  ~156 MB allocated, 5 collections of 3.1-3.6 ms avg (max 4.9-6.2 ms),
  p50/p95 16.7 ms, slowest frame 33.4 ms, 3-4 frames > 16.9 ms per run.
  Raw samples in `target/bench-*.json` (regenerate with `node bench.mjs ... 3`).
  Caveat (found with GG-020 telemetry, fixed in 98f6dab): this baseline ran
  with raylib's `SetTargetFPS` busy-wait inside `EndDrawing`, and its
  autopilot lived in JS. GG-022 below supersedes these numbers.


- [x] **GG-001 — Choose the game concept and name.**  
  Garbage Galaxy: neon arcade survival plus a real GC observatory.

- [x] **GG-002 — Record the initial design, architecture and task plan.**  
  See `DESIGN.md` and `ARCHITECTURE.md`; project is documentation-only at this
  stage.
