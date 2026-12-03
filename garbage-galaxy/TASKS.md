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

- [ ] **GG-010 — Bootstrap the full-runtime AOT project.**  
  Add the build, host entrypoint, shell and dependency pins by adapting the
  flappy-bird recipe. Produce a self-contained `index.html` using lowered memory
  and the ordinary between-frame collector. Acceptance: clean and incremental
  builds succeed without `EM_BINARYEN_ROOT`; no upstream Jank checkout changes.

- [ ] **GG-011 — Render the empty arena.**  
  Initialize raylib, draw the memory-grid background, player drone and basic
  HUD, and return cleanly to the browser each frame. Acceptance: menu and arena
  open from `file://` with no unexpected console errors.

- [ ] **GG-012 — Implement the deterministic model.**  
  Add seeded PRNG, persistent player/enemy/projectile maps, fixed-step movement
  and a stable state checksum. Acceptance: identical seed + input stream yields
  identical checksums across repeated runs.

- [ ] **GG-013 — Add core gameplay.**  
  Implement shooting, collisions, enemy removal, score, death and reset using
  persistent Jank state. Acceptance: CDP keyboard/mouse test can start, move,
  fire, score, die and restart.

- [ ] **GG-014 — Add touch input.**  
  Implement movement, aiming/fire, dash and pause without keyboard-dependent
  behavior. Acceptance: automated touch path completes the core gameplay flow.

- [ ] **GG-015 — Establish the default GC baseline.**  
  Register roots, trim Var metadata and record a deterministic 30-second run.
  Report allocated bytes, heap, collections, frame-time distribution and slowest
  frame. Acceptance: at least three runs, with configuration and run counts in
  the commit message.

- [ ] **GG-016 — Publish the first playable static page.**  
  Add deployment instructions and a live/source link only after deployment.
  Acceptance: self-contained default page works from `file://` and the deployed
  HTTPS URL.

## Next — observatory and collector fleet

- [ ] **GG-020 — Add native frame telemetry.**  
  Implement bounded native sample storage and a telemetry snapshot export with
  no per-frame Jank telemetry allocation. Include simulation, render, rAF,
  heap, free bytes, total allocation and `gc_no`.

- [ ] **GG-021 — Build the heap skyline and frame graph.**  
  Drive both from real samples. Label full collections, stopped phases and
  complete slices distinctly. Acceptance: a known forced collection appears at
  the correct frame with the measured duration.

- [ ] **GG-022 — Add deterministic attract mode and JSON export.**  
  Implement seeded autopilot input, fixed-duration runs and raw-sample download.
  Export commit, browser, collector mode, memory mode, seed and final checksum.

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

- [x] **GG-001 — Choose the game concept and name.**  
  Garbage Galaxy: neon arcade survival plus a real GC observatory.

- [x] **GG-002 — Record the initial design, architecture and task plan.**  
  See `DESIGN.md` and `ARCHITECTURE.md`; project is documentation-only at this
  stage.
