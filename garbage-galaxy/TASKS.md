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

- [ ] **GG-023 — Add Stopwatch.**  
  Build the patched spill stop-the-world page with the same game AOT input.
  Acceptance: identical attract-mode checksum and at least three interleaved
  runs against Gatekeeper; report size, startup, heap, pause and frame metrics.

- [ ] **GG-024 — Add Phaser.**  
  Build spill + default-VDB incremental collection. Clearly label stopped-phase
  observability limits. Acceptance: same checksum and interleaved measurements;
  do not compare event counts as if they were complete cycle counts.

- [ ] **GG-025 — Add the Monolith encounter.**  
  Implement deterministic temporary-world generation and a small retained core.
  Add monolithic and rooted multi-frame strategies with identical checksums.
  Acceptance: results show peak heap, elapsed time and collection behavior for
  each available collector.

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
