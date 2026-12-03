/* Browser entrypoint for Garbage Galaxy. Mirrors jank's generated static AOT
 * main (aot/processor.cpp gen_entrypoint), except that the blocking -main
 * loop is replaced by one web/frame! call per animation frame. The collector
 * is the ordinary between-frame one: GC stays disabled while jank code runs,
 * and collect_if_needed() runs at the frame boundary where only static data
 * (roots, Var slots, constants) is reachable. No patched Binaryen pass is
 * involved; the default page builds without EM_BINARYEN_ROOT. */
#include <emscripten.h>
#include <emscripten/heap.h>
#include <raylib.h>
#include <gc/gc.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using jank_object_ref = void *;
extern "C" int jank_init_static(int, char const **, char, int (*)(int, char const **));
extern "C" void jank_load_clojure_core();
extern "C" void jank_module_set_loaded(char const *);
extern "C" void jank_module_register(char const *, void (*)());
EM_JS(int, gg_touch_count, (), { return Module.ggTouches.length; });
/* One pending page request (Monolith buttons), consumed by the next step. */
EM_JS(int, gg_take_request, (), { const r = Module.ggRequest | 0; Module.ggRequest = 0; return r; });
EM_JS(int, gg_touch_x, (int i), { return Module.ggTouches[i] ? Module.ggTouches[i][0] : -1; });
EM_JS(int, gg_touch_y, (int i), { return Module.ggTouches[i] ? Module.ggTouches[i][1] : -1; });

EM_JS(void, gg_user_agent, (char *out, int size), {
  stringToUTF8(navigator.userAgent.split(String.fromCharCode(34)).join("").split(String.fromCharCode(92)).join(""), Number(out), size);
});

extern "C" jank_object_ref jank_var_intern_c(char const *, char const *);
extern "C" jank_object_ref jank_deref(jank_object_ref);
extern "C" jank_object_ref jank_call0(jank_object_ref);
extern "C" void jank_load_org_jank_lang_garbage_galaxy_model();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_simulation();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_render();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_attract();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_monolith();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_web();
extern "C" char __global_base, __heap_base;
namespace jank::util { void print_current_exception(); }

#ifndef GC_THRESHOLD
  #define GC_THRESHOLD (16u << 20)
#endif

/* Collector ships (link-time, never an in-game switch; see ARCHITECTURE.md):
 *   GG_GATEKEEPER  default: GC disabled while jank runs, full collection at
 *                  the frame boundary once GC_THRESHOLD bytes were allocated.
 *   GG_STOPWATCH   needs Binaryen --spill-pointers: BDWGC collects whenever it
 *                  decides to, also inside step!/draw!, stop-the-world.
 *   GG_PHASER      spill + default-VDB incremental marking. Only the stopped
 *                  phases (GC_EVENT_MARK_START..END) are observable; marking
 *                  increments between them are not exposed by BDWGC and are
 *                  not estimated here. */
#if defined(GG_PHASER)
  #define GG_SPILL 1
  #define GG_COLLECTOR "phaser"
  #define GG_COLLECTOR_LABEL "PHASER \xc2\xb7 incremental, stopped phases only"
#elif defined(GG_STOPWATCH)
  #define GG_SPILL 1
  #define GG_COLLECTOR "stopwatch"
  #define GG_COLLECTOR_LABEL "STOPWATCH \xc2\xb7 full GC at any allocation"
#else
  #define GG_GATEKEEPER 1
  #define GG_COLLECTOR "between-frame"
  #define GG_COLLECTOR_LABEL "GATEKEEPER \xc2\xb7 full GC between frames"
#endif

extern "C" char const *gg_collector_label()
{
  return GG_COLLECTOR_LABEL;
}

namespace
{
  constexpr auto web_ns{ "org.jank-lang.garbage-galaxy.web" };

  double gc_ms{}, gc_max_ms{};
  unsigned gcs{};

  bool force_next_gc{};
  /* Per-frame event accumulator, folded into the next telemetry sample. If a
   * frame has several events their durations add up and the most significant
   * kind wins (full > stopped phase > slice). */
  double last_event_ms{}, last_event_max_ms{};
  int last_event_kind{}; /* 0 none, 1 full collection, 2 stopped phase, 3 slice */
  int last_event_count{};

  void note_event(int kind, double dt)
  {
    gc_ms += dt;
    gc_max_ms = dt > gc_max_ms ? dt : gc_max_ms;
    ++gcs;
    last_event_ms += dt;
    last_event_max_ms = dt > last_event_max_ms ? dt : last_event_max_ms;
    ++last_event_count;
    if(!last_event_kind || kind < last_event_kind)
    {
      last_event_kind = kind;
    }
  }

#ifdef GG_SPILL
  /* Spill builds: BDWGC is never disabled. Full collections are timed from
   * GC_EVENT_START to GC_EVENT_END. In Phaser, a cycle finished by
   * incremental marking does not emit START/END, so stopped phases are timed
   * from MARK_START to MARK_END instead and cycles are counted via gc_no. */
  double event_t0{}, mark_t0{};
  bool in_full{};

  void GC_CALLBACK on_gc(GC_EventType e)
  {
    auto const now{ emscripten_get_now() };
    switch(e)
    {
      case GC_EVENT_START:
        in_full = true;
        event_t0 = now;
        break;
      case GC_EVENT_END:
        in_full = false;
        note_event(1, now - event_t0);
        break;
      case GC_EVENT_MARK_START:
        mark_t0 = now;
        break;
      case GC_EVENT_MARK_END:
        if(!in_full)
        {
          note_event(2, now - mark_t0);
        }
        break;
      default:
        break;
    }
  }

  /* Only the test hook and attract start force a collection here. */
  void collect_if_needed()
  {
    if(!force_next_gc)
    {
      return;
    }
    force_next_gc = false;
    GC_gcollect();
  }
#else
  /* Optimized wasm keeps pointers in locals that BDWGC cannot scan, so the
   * collector stays disabled while jank code runs. Between frames no jank
   * frame is live: everything reachable hangs off static data (__rt_ctx, Var
   * slots, constants), which is registered as a root. */
  void collect_if_needed()
  {
    if(!force_next_gc && GC_get_bytes_since_gc() < GC_THRESHOLD)
    {
      return;
    }
    force_next_gc = false;
    auto const t0{ emscripten_get_now() };
    GC_enable();
    GC_gcollect();
    GC_disable();
    note_event(1, emscripten_get_now() - t0);
  }
#endif

  void call_web(char const *name)
  {
    try
    {
      jank_call0(jank_deref(jank_var_intern_c(web_ns, name)));
    }
    catch(...)
    {
      jank::util::print_current_exception();
      emscripten_cancel_main_loop();
    }
  }

  /* GG-020: bounded native telemetry ring. Samples are plain POD written in
   * place; no jank allocation happens per frame. Fields exported to jank and
   * JS through jank_gg_sample(i, field) and jank_gg_telemetry_json(). */
  struct sample
  {
    double raf_ms, frame_ms, sim_ms, render_ms;
    double heap, free_bytes, wasm_bytes, allocated;
    double gc_no, event_kind, event_ms, entities, score;
    double event_count, event_max_ms;
  };
  int gg_entities{}, gg_score{}, gg_seed{};
  constexpr size_t max_samples{ 1 << 14 };
  sample samples[max_samples];
  size_t sample_count{};
  unsigned frame_index{};

  void reset_telemetry()
  {
    sample_count = 0;
    frame_index = 0;
    gc_ms = gc_max_ms = 0;
    gcs = 0;
    /* Do not carry a setup collection into the first recorded sample. */
    last_event_kind = 0;
    last_event_ms = 0;
    last_event_max_ms = 0;
    last_event_count = 0;
  }

  void record_frame(double raf, double frame_ms, double sim_ms, double render_ms)
  {
    auto &s{ samples[sample_count % max_samples] };
    s.raf_ms = raf;
    s.frame_ms = frame_ms;
    s.sim_ms = sim_ms;
    s.render_ms = render_ms;
    s.heap = GC_get_heap_size();
    s.free_bytes = GC_get_free_bytes();
    s.wasm_bytes = emscripten_get_heap_size();
    s.allocated = GC_get_total_bytes();
    s.gc_no = GC_get_gc_no();
    s.event_kind = last_event_kind;
    s.event_ms = last_event_ms;
    s.event_count = last_event_count;
    s.event_max_ms = last_event_max_ms;
    s.entities = gg_entities;
    s.score = gg_score;
    ++sample_count;
    last_event_kind = 0;
    last_event_ms = 0;
    last_event_max_ms = 0;
    last_event_count = 0;
  }

  void start_pending_attract();
  /* Attract frames still to record; -1 when not in an attract run. Once it
   * reaches 0 the ring is frozen so the export covers exactly the run. */
  int attract_frames_left{ -1 };

  void frame()
  {
    start_pending_attract();
    bool const recording{ attract_frames_left != 0 };
    auto const t0{ emscripten_get_now() };
    call_web("step!");
    auto const t1{ emscripten_get_now() };
    call_web("draw!");
    auto const t2{ emscripten_get_now() };
    collect_if_needed();
    auto const t3{ emscripten_get_now() };
    if(recording)
    {
      record_frame(t0, t3 - t0, t1 - t0, t2 - t1);
      if(attract_frames_left > 0)
      {
        --attract_frames_left;
      }
    }
    ++frame_index;
  }
}

/* Read-only debug vector published by web/debug-vec: 0 mode (0 menu, 1
 * playing, 2 paused, 3 game-over), 1 score, 2 player x, 3 player y,
 * 4 enemy count, 5 projectile count, 6 deaths, 7 run seed, 8 frame count, 9 touch count, 10 attract frames left (-1 = manual), 11-15 Monolith (see web/debug-vec). It never writes
 * game state. */
extern "C" jank_object_ref jank_call2(jank_object_ref, jank_object_ref, jank_object_ref);
extern "C" jank_object_ref
jank_call4(jank_object_ref, jank_object_ref, jank_object_ref, jank_object_ref, jank_object_ref);
extern "C" jank_object_ref jank_integer_create(long long);
extern "C" long long jank_to_integer(jank_object_ref);

extern "C" EMSCRIPTEN_KEEPALIVE double jank_gg_debug(int what)
{
  auto const core{ [](char const *n) { return jank_deref(jank_var_intern_c("clojure.core", n)); } };
  auto const vec{ jank_call0(jank_deref(jank_var_intern_c(web_ns, "debug-vec"))) };
  return jank_to_integer(jank_call2(core("nth"), vec, jank_integer_create(what)));
}

/* JS receives the checksum as a decimal string: 64-bit integers do not fit
 * in a double. The model keeps all intermediates in fixnum range. */
extern "C" EMSCRIPTEN_KEEPALIVE char const *jank_gg_checksum()
{
  try
  {
    static char buf[32];
    auto const v{ jank_to_integer(jank_call0(jank_deref(jank_var_intern_c(web_ns, "state-checksum")))) };
    std::snprintf(buf, sizeof(buf), "%lld", v);
    return buf;
  }
  catch(...)
  {
    jank::util::print_current_exception();
    return "error";
  }
}

extern "C" void gg_set_entities(int n) { gg_entities = n; }
extern "C" void gg_set_score(int n) { gg_score = n; }
extern "C" void gg_set_seed(int n) { gg_seed = n; }

/* Request a full collection at the next frame boundary; returns the index
 * the resulting sample will have, so tests can check where it lands. */
extern "C" EMSCRIPTEN_KEEPALIVE int jank_gg_force_gc()
{
  force_next_gc = true;
  return sample_count < max_samples ? sample_count : max_samples;
}

/* GG-022: start a deterministic attract run at the next frame boundary.
 * Collect first, then reset the ring, so every collector build starts its
 * measured window from the same post-boot state. */
namespace
{
  int pending_attract_seed{}, pending_attract_frames{}, pending_monolith{}, pending_monolith_at{};
  bool attract_pending{};
  char run_label[16]{ "manual" };
}

extern "C" EMSCRIPTEN_KEEPALIVE void jank_gg_start_attract(int seed, int frames)
{
  pending_attract_seed = seed;
  pending_attract_frames = frames;
  pending_monolith = pending_monolith_at = 0;
  attract_pending = true;
}

/* Attract run with a Monolith encounter (1 overcharge, 2 partition)
 * requested at attract tick `at`. */
extern "C" EMSCRIPTEN_KEEPALIVE void jank_gg_start_monolith(int seed, int frames, int strategy, int at)
{
  jank_gg_start_attract(seed, frames);
  pending_monolith = strategy;
  pending_monolith_at = at;
}

namespace
{
  void start_pending_attract()
  {
    if(!attract_pending)
    {
      return;
    }
    attract_pending = false;
    try
    {
      jank_call4(jank_deref(jank_var_intern_c(web_ns, "start-attract!")),
                 jank_integer_create(pending_attract_seed),
                 jank_integer_create(pending_attract_frames),
                 jank_integer_create(pending_monolith),
                 jank_integer_create(pending_monolith_at));
    }
    catch(...)
    {
      jank::util::print_current_exception();
      return;
    }
    force_next_gc = true;
    collect_if_needed();
    reset_telemetry();
    attract_frames_left = pending_attract_frames;
    std::snprintf(run_label, sizeof(run_label), "attract");
  }
}

/* Called from web/step! when the player leaves a finished attract run:
 * resume recording a fresh manual window. */
extern "C" void gg_end_attract()
{
  attract_frames_left = -1;
  reset_telemetry();
  std::snprintf(run_label, sizeof(run_label), "manual");
}

extern "C" EMSCRIPTEN_KEEPALIVE void jank_gg_reset_telemetry()
{
  reset_telemetry();
}

extern "C" EMSCRIPTEN_KEEPALIVE int jank_gg_sample_count()
{
  return sample_count < max_samples ? sample_count : max_samples;
}

/* field: 0 heap, 1 free, 2 frame_ms, 3 sim_ms, 4 render_ms, 5 gc_no,
 * 6 event_kind, 7 event_ms, 8 entities, 9 score, 10 allocated, 11 wasm_bytes,
 * 12 raf_ms, 13 event_count, 14 event_max_ms. event_ms is the sum of all
 * events folded into that frame; event_max_ms is the longest single one.
 * Oldest retained sample first. */
extern "C" EMSCRIPTEN_KEEPALIVE double jank_gg_sample(int i, int field)
{
  auto const n{ jank_gg_sample_count() };
  if(i < 0 || i >= n)
  {
    return 0;
  }
  auto const &s{ samples[(sample_count - n + i) % max_samples] };
  switch(field)
  {
    case 0: return s.heap;
    case 1: return s.free_bytes;
    case 2: return s.frame_ms;
    case 3: return s.sim_ms;
    case 4: return s.render_ms;
    case 5: return s.gc_no;
    case 6: return s.event_kind;
    case 7: return s.event_ms;
    case 8: return s.entities;
    case 9: return s.score;
    case 10: return s.allocated;
    case 11: return s.wasm_bytes;
    case 12: return s.raf_ms;
    case 13: return s.event_count;
    case 14: return s.event_max_ms;
    default: return 0;
  }
}

/* On-demand JSON export. Allocates only when asked, never per frame. */
extern "C" EMSCRIPTEN_KEEPALIVE char *jank_gg_telemetry_json()
{
  auto const n{ jank_gg_sample_count() };
  size_t cap{ 4096 + static_cast<size_t>(n) * 300 };
  auto *buf{ static_cast<char *>(std::malloc(cap)) };
  /* navigator.userAgent, with JSON-breaking characters dropped. */
  char browser[256];
  gg_user_agent(browser, sizeof(browser));
  size_t off{ (size_t)std::snprintf(buf, cap,
                            "{\"commit\":\"%s\",\"collector\":\"%s\",\"memory\":\"%s\","
                            "\"threshold\":%u,\"seed\":%d,\"label\":\"%s\",\"frames\":%d,"
                            "\"checksum\":\"%s\",\"browser\":\"%s\",\"gcs\":%u,\"gc_ms\":%.3f,"
                            "\"gc_max_ms\":%.3f,\"fields\":[\"raf_ms\",\"heap\",\"free\",\"frame_ms\","
                            "\"sim_ms\",\"render_ms\",\"gc_no\",\"event_kind\",\"event_ms\","
                            "\"entities\",\"score\",\"allocated\",\"wasm_bytes\",\"event_count\","
                            "\"event_max_ms\"],\"samples\":[",
#ifdef GG_COMMIT
                            GG_COMMIT,
#else
                            "dev",
#endif
                            GG_COLLECTOR,
#ifdef GG_MEMORY
                            GG_MEMORY,
#else
                            "lowered",
#endif
                            GC_THRESHOLD,
                            gg_seed,
                            run_label,
                            n,
                            jank_gg_checksum(),
                            browser,
                            gcs,
                            gc_ms,
                            gc_max_ms) };
  for(int i{}; i < n && off + 300 < cap; ++i)
  {
    off += (size_t)std::snprintf(buf + off, cap - off,
                         "%s[%.3f,%.0f,%.0f,%.3f,%.3f,%.3f,%.0f,%.0f,%.3f,%.0f,%.0f,%.0f,%.0f,%.0f,%.3f]",
                         i ? "," : "",
                         jank_gg_sample(i, 12),
                         jank_gg_sample(i, 0),
                         jank_gg_sample(i, 1),
                         jank_gg_sample(i, 2),
                         jank_gg_sample(i, 3),
                         jank_gg_sample(i, 4),
                         jank_gg_sample(i, 5),
                         jank_gg_sample(i, 6),
                         jank_gg_sample(i, 7),
                         jank_gg_sample(i, 8),
                         jank_gg_sample(i, 9),
                         jank_gg_sample(i, 10),
                         jank_gg_sample(i, 11),
                         jank_gg_sample(i, 13),
                         jank_gg_sample(i, 14));
  }
  std::snprintf(buf + off, cap - off, "]}");
  return buf;
}

extern "C" EMSCRIPTEN_KEEPALIVE GC_word jank_gc_allocated()
{
  return GC_get_total_bytes();
}

extern "C" EMSCRIPTEN_KEEPALIVE char const *jank_gc_stats()
{
  static char buf[160];
  std::snprintf(buf,
                sizeof(buf),
                "heap=%zu free=%zu gcs=%u avg_ms=%.2f max_ms=%.2f",
                GC_get_heap_size(),
                GC_get_free_bytes(),
                gcs,
                gcs ? gc_ms / gcs : 0.0,
                gc_max_ms);
  return buf;
}

/* GC_disable is deliberate, so its heap-growth warnings are noise. */
void GC_CALLBACK quiet_warn(char const *msg, GC_word arg)
{
  if(!std::strstr(msg, "while GC was disabled"))
  {
    std::fprintf(stderr, msg, arg);
  }
}

int main(int argc, char const **argv)
{
  /* Emscripten BDWGC has DATASTART == DATAEND; desktop finds the data segment itself. */
  GC_init();
  GC_set_warn_proc(quiet_warn);
  GC_add_roots(&__global_base, &__heap_base);
#ifdef GG_SPILL
  GC_set_on_collection_event(on_gc);
  #ifdef GG_PHASER
  /* DEFAULT_VDB: every page counts as dirty, so no write barriers needed. */
  GC_enable_incremental();
  #endif
#else
  GC_disable();
#endif
  return jank_init_static(argc, argv, true, [](int const argc, char const **argv) {
    (void)argc;
    (void)argv;
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    jank_module_register("org.jank-lang.garbage-galaxy.model",
                         &jank_load_org_jank_lang_garbage_galaxy_model);
    jank_module_register("org.jank-lang.garbage-galaxy.simulation",
                         &jank_load_org_jank_lang_garbage_galaxy_simulation);
    jank_module_register("org.jank-lang.garbage-galaxy.monolith",
                         &jank_load_org_jank_lang_garbage_galaxy_monolith);
    jank_module_register("org.jank-lang.garbage-galaxy.attract",
                         &jank_load_org_jank_lang_garbage_galaxy_attract);
    jank_module_register("org.jank-lang.garbage-galaxy.render",
                         &jank_load_org_jank_lang_garbage_galaxy_render);
    jank_module_register(web_ns, &jank_load_org_jank_lang_garbage_galaxy_web);
    jank_load_org_jank_lang_garbage_galaxy_web();
    call_web("init!");
    collect_if_needed();
    emscripten_set_main_loop(frame, 0, false);
    return 0;
  });
}
