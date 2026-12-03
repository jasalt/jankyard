# Garbage Galaxy — game design

## High concept

**Survive the allocation storm.**

Garbage Galaxy is a top-down neon arcade game set inside a living memory city.
The player pilots a reclaimer drone through waves of data-creatures. Every
enemy, projectile and collision update is real persistent Jank data. The heap
forms a glowing skyline behind the arena, and actual collections send
shockwaves through it.

The game should be enjoyable before it is read as a benchmark. Collector modes
change how the same workload behaves; they do not change enemy health, random
seeds, scoring rules or the final simulation result.

## Design pillars

1. **Real Jank pressure.** Persistent collections and ordinary idiomatic code
   produce the workload. No JavaScript gameplay simulator or meaningless busy
   loop.
2. **Visible trade-offs.** Memory growth, stopped phases and frame overruns are
   part of the spectacle, never hidden by presentation.
3. **Game first, lab second.** Casual players see an arcade game. A telemetry
   drawer turns it into a reproducible GC observatory.
4. **Honest failure.** A memory-limit loss is reported as such. Known-corrupt
   collector configurations are not presented as normal options.
5. **Same game, same seed.** Collector comparisons preserve deterministic input,
   gameplay rules and final checksums.

## Core loop

1. Move, aim and fire; dash through dangerous gaps.
2. Destroy enemies to survive and increase score.
3. Destroyed entities leave unreachable persistent data, increasing garbage.
4. Surviving enemies and retained archives increase the live set and marking
   cost.
5. Real collection reclaims unreachable data and lowers the heap skyline.
6. Collect energy to increase an **Overclock** multiplier: more enemies, more
   allocation and more score.
7. Defeat the wave boss, inspect results and choose the next challenge.

Killing enemies is necessary but creates churn; retaining history is useful for
score but increases live-heap pressure. These are the two primary resource
trade-offs.

## Controls

| Action | Desktop | Touch |
|---|---|---|
| Move | WASD / arrows | left virtual stick or drag region |
| Aim / fire | mouse / hold primary button | hold right side toward target |
| Dash | Shift / right button | dash button |
| Overclock | E | overclock button |
| Pause | P / Escape | pause button |
| Telemetry | Tab | graph button |

Input is sampled once per simulation frame. Touch controls must not depend on
hover, right-click or keyboard events.

## Collector ships

The ship name is presentation; the UI always includes the actual collector mode.

| Ship | Collector configuration | Intended character |
|---|---|---|
| **Gatekeeper** | Current default: full collection between frames | Small, fast-starting build; safe while work returns to frame boundaries |
| **Stopwatch** | Patched Binaryen spill + stop-the-world BDWGC | Can collect during a long Jank call, with potentially long stops |
| **Phaser** | Patched spill + default-VDB incremental BDWGC | Short stopped phases, while reclamation may lag allocation |

Laboratory-only variants:

- **Slicer:** no-spill incremental slices between frames. Existing tests found
  no pause/memory advantage; it is a comparison, not a recommended ship.
- **Adrift:** GC disabled until a controlled memory limit. A ceiling probe, not
  a sustainable mode.

Unsafe explicit-dirty-bit collection without write barriers is excluded from
normal play. Asyncify is an optional later comparison, not an initial ship.

## Enemies

Initial enemy set:

- **Churnling:** numerous, short-lived, allocation-heavy swarm unit.
- **Anchor:** survives for a long time and contributes to the retained set.
- **Splitter:** divides into new persistent entities when destroyed, creating a
  burst of both live objects and garbage.
- **Archivist:** links defeated units into an optional historical index,
  increasing future marking work until that archive is released.

Enemy behavior must be deterministic from the run seed and input stream.

## Bosses and scenarios

### The Monolith — allocation burst

The Monolith generates a large temporary procedural world in one Jank call and
retains only a small core. This is the central long-frame encounter.

Two player strategies produce the same final world and checksum:

- **Overcharge:** monolithic generation. Gatekeeper cannot collect until the
  call returns; Stopwatch and Phaser can collect during allocation.
- **Partition:** rooted batches across frames. This lets the lightweight default
  collector operate at safe boundaries and may be the best overall strategy.

A capped memory arena turns failure into a quick, understandable `bad_alloc`
result instead of pushing a browser toward its real memory limit.

### The Archive — live-set pressure

The Archive retains a configurable history while allocation rate stays
constant. The player chooses when to release historical indexes. The encounter
shows that garbage production controls collection frequency, while live data
strongly influences marking cost.

### The Regex Hydra — native-resource pressure

An advanced laboratory boss creates regex-backed Jank objects. GC heap and
native malloc usage are displayed separately, with destructor finalizers on or
off. This demonstrates native ownership rather than ordinary GC churn.

### The Exception Warden — exceptional lifetime

An expected-failure laboratory encounter exercises thrown Jank values through
`catch` and `finally` under collection pressure. Only exception-rooted builds
are candidates for a survivable version. The unprotected variant is explicitly
labeled and isolated.

## Visual and audio direction

- Deep-space background with a parallax memory grid.
- Cyan, magenta and amber additive trails with restrained bloom.
- A pseudo-3D heap skyline whose height follows measured heap usage.
- Distinct silhouettes and motion patterns for each enemy type.
- Collection shockwaves that dissolve schematic unreachable structures.
- Chromatic glitch after a measured stopped phase; the real browser pause is
  not smoothed over or concealed.
- Screen shake and hit-stop only for gameplay events, never used to disguise GC
  latency.
- Optional synthesized Web Audio layer; gameplay and measurements remain usable
  with sound disabled.

Per-object mark/sweep animation is schematic. BDWGC does not expose that level
of detail, so the UI must not imply that an effect represents a particular real
object unless an actual probe supplied that information.

## Scoring and results

Gameplay score uses survival, kills, combos and overclock level. It is not a
performance score.

The results screen separately reports:

- run seed, duration and final state checksum;
- completion or memory-limit failure;
- maximum heap and cumulative allocated bytes;
- frame-time p50/p95/max and longest rAF interval;
- collection count appropriate to the driver;
- full-collection time, stopped-phase time or complete slice time, clearly
  labeled;
- total run time and time spent in the simulation.

Attract mode uses deterministic autopilot input for repeatable comparisons.
Manual runs and benchmark runs are exported with different labels.

## Scope boundaries

The initial release does not attempt a new collector, a WasmGC object model,
JIT/eval support, threads, networked play, native-versus-wasm performance claims
or per-object collector introspection. WasmGC host-handle and cross-heap-cycle
visualizations are possible later laboratory features, not core gameplay.
