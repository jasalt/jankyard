/* Browser entrypoint. Mirrors jank's generated static AOT main (aot/processor.cpp
 * gen_entrypoint), except that the blocking -main loop is replaced by one
 * web/frame! call per animation frame. With -DDESKTOP_MAIN (MAIN=desktop ./build,
 * linked with -sASYNCIFY) it calls the example's own -main instead, which yields
 * to the browser inside WindowShouldClose. */
#include <emscripten.h>
#include <raylib.h>
#include <gc/gc.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Adapt the example's two keyboard actions, not its game state. Enter is
// polled only at game over: require a fresh touch, not one held at the crash.
extern "C" bool __real_IsKeyDown(int);
extern "C" bool __real_IsKeyPressed(int);
EM_JS(bool, canvas_touch_down, (), { return Module.canvasTouchDown === true; });
extern "C" bool __wrap_IsKeyDown(int key) {
  return __real_IsKeyDown(key) || (key == KEY_SPACE && canvas_touch_down());
}
extern "C" bool __wrap_IsKeyPressed(int key) {
  return __real_IsKeyPressed(key) || (key == KEY_ENTER && canvas_touch_down() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
}

using jank_object_ref = void *;
extern "C" int jank_init_static(int, char const **, char, int (*)(int, char const **));
extern "C" void jank_load_clojure_core();
extern "C" void jank_module_set_loaded(char const *);
extern "C" void jank_module_register(char const *, void (*)());
extern "C" jank_object_ref jank_var_intern_c(char const *, char const *);
extern "C" jank_object_ref jank_deref(jank_object_ref);
extern "C" jank_object_ref jank_call0(jank_object_ref);
extern "C" void jank_load_org_jank_lang_example_flappy_bird();
extern "C" void jank_load_org_jank_lang_example_flappy_bird_web();
extern "C" char __global_base, __heap_base;
namespace jank::util { void print_current_exception(); }

#ifndef GC_THRESHOLD
  #define GC_THRESHOLD (16u << 20)
#endif

namespace
{
  constexpr auto web_ns{ "org.jank-lang.example.flappy-bird.web" };
  double gc_ms{}, gc_max_ms{};
  unsigned gcs{};

#ifdef SLICE_GC
  unsigned gc_slices{}, gc_cycles{}, gc_slice_in_cycle{};
  double gc_slice_ms{}, gc_slice_max_ms{};
  bool gc_in_progress{};
#endif

  /* Optimized wasm keeps pointers in locals that BDWGC cannot scan, so the
   * collector stays disabled while jank code runs. Between frames no jank frame
   * is live: everything reachable hangs off static data (__rt_ctx, Var slots,
   * constants), which is registered as a root. */
  void collect_if_needed()
  {
#ifdef SPILL_MAIN
    return; /* BDWGC collects on its own */
#elif defined(SLICE_GC)
    if(!gc_in_progress && GC_get_bytes_since_gc() < GC_THRESHOLD)
    {
      return;
    }
    auto const t0{ emscripten_get_now() };
    auto const gc_no_before{ GC_get_gc_no() };
    if(!gc_in_progress)
    {
      /* Start needs GC enabled. With the 1 ms initial-mark limit this normally
       * leaves a cycle in progress; a small cycle may finish immediately. */
      GC_enable();
      GC_start_incremental_collection();
      GC_disable();
      gc_in_progress = GC_get_gc_no() == gc_no_before;
      gc_slice_in_cycle = 0;
    }
    else
    {
      ++gc_slice_in_cycle;
      if(gc_slice_in_cycle < GC_SLICE_FINISH)
      {
        /* GC_dont_gc suppresses the stopped-mark phase: this call only advances
         * incremental marking. Enabling every frame would repeatedly restart
         * stopped marking and either finish the whole cycle or make no progress. */
        (void)GC_collect_a_little();
      }
      else
      {
        /* Attempts=0 makes the stopped phase finish rather than time out. If
         * mark_some still has work, this returns in progress and we retry the
         * next frame. Until then, earlier slices have reduced the final mark. */
        GC_enable();
        gc_in_progress = GC_collect_a_little() != 0;
        GC_disable();
        if(!gc_in_progress)
        {
          gc_slice_in_cycle = 0;
        }
      }
    }
    gc_cycles += GC_get_gc_no() - gc_no_before;
    auto const dt{ emscripten_get_now() - t0 };
    gc_slice_ms += dt;
    gc_slice_max_ms = dt > gc_slice_max_ms ? dt : gc_slice_max_ms;
    ++gc_slices;
#else
    if(GC_get_bytes_since_gc() < GC_THRESHOLD)
    {
      return;
    }
    auto const t0{ emscripten_get_now() };
    GC_enable();
    GC_gcollect();
    GC_disable();
    auto const dt{ emscripten_get_now() - t0 };
    gc_ms += dt;
    gc_max_ms = dt > gc_max_ms ? dt : gc_max_ms;
    ++gcs;
#endif
  }

#ifdef SPILL_MAIN
  /* Binaryen --spill-pointers stores live pointer locals on the C stack around
   * every call, so BDWGC may collect at any allocation, also inside frame!.
   * These events do not cover ordinary incremental cycles; SLICE_GC therefore
   * counts GC_get_gc_no transitions and times its complete calls instead. */
  double gc_t0{};
  void GC_CALLBACK on_gc(GC_EventType e)
  {
    if(e == GC_EVENT_START)
    {
      gc_t0 = emscripten_get_now();
    }
    else if(e == GC_EVENT_END)
    {
      auto const dt{ emscripten_get_now() - gc_t0 };
      gc_ms += dt;
      gc_max_ms = dt > gc_max_ms ? dt : gc_max_ms;
      ++gcs;
    }
  }
#endif

#ifdef DESKTOP_MAIN
  /* -main is suspended inside WindowShouldClose, so its wasm locals hold live
   * objects (between draw-frame! and the (def global-state ...), the new state
   * is held only there). emscripten_scan_registers unwinds the wasm stack with
   * Asyncify and passes the spilled locals as a linear-memory range. Asyncify
   * packs them at 4-byte alignment, but BDWGC reads 8-byte words, so half of the
   * pointers would be missed. Two copies, one shifted by 4 bytes, put every
   * pointer on a word boundary; the buffers are static data, already a root. */
  alignas(8) char spill[2][64 << 10];

  void collect_with_locals(void *begin, void *end)
  {
    auto const n{ static_cast<size_t>(static_cast<char *>(end) - static_cast<char *>(begin)) };
    if(n + 4 > sizeof(spill[0]))
    {
      std::fprintf(stderr, "spilled locals too large: %zu bytes\n", n);
      std::abort();
    }
    std::memcpy(spill[0], begin, n);
    std::memcpy(spill[1] + 4, begin, n);
    asm volatile("" : : "r"(spill) : "memory"); /* only the collector reads them */
    collect_if_needed();
    std::memset(spill[0], 0, n);
    std::memset(spill[1] + 4, 0, n);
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

  void frame()
  {
    call_web("frame!");
    collect_if_needed();
  }
}

/* Test-only, read-only view of global-state via clojure.core: 0 bird y, 1 score,
 * 2 gap centre y of the next column ahead of the bird, 3 mode as an index into
 * [:main-menu :playing :paused :game-over]. */
extern "C" jank_object_ref jank_call2(jank_object_ref, jank_object_ref, jank_object_ref);
extern "C" jank_object_ref jank_call1(jank_object_ref, jank_object_ref);
extern "C" jank_object_ref jank_integer_create(long long);
extern "C" jank_object_ref jank_keyword_intern(jank_object_ref, jank_object_ref);
extern "C" jank_object_ref jank_string_create(char const *);
extern "C" long long jank_to_integer(jank_object_ref);
extern "C" char jank_equal(jank_object_ref, jank_object_ref);

extern "C" EMSCRIPTEN_KEEPALIVE double jank_test_state(int what)
{
  auto const core{ [](char const *n) { return jank_deref(jank_var_intern_c("clojure.core", n)); } };
  auto const kw{ [](char const *n) { return jank_keyword_intern(jank_string_create(""), jank_string_create(n)); } };
  auto const state{ jank_deref(jank_var_intern_c("org.jank-lang.example.flappy-bird", "global-state")) };
  auto const vec2{ [&](jank_object_ref a, jank_object_ref b) { return jank_call2(core("vector"), a, b); } };
  auto const get_in{ [&](jank_object_ref m, jank_object_ref path) {
    return jank_to_integer(jank_call2(core("get-in"), m, path));
  } };
  if(what == 0)
  {
    return get_in(state, vec2(kw("bird"), kw("y")));
  }
  if(what == 3)
  {
    auto const mode{ jank_call2(core("get"), state, kw("mode")) };
    char const *modes[]{ "main-menu", "playing", "paused", "game-over" };
    for(int i{}; i < 4; ++i)
    {
      if(jank_equal(mode, kw(modes[i])))
      {
        return i;
      }
    }
    return -1;
  }
  if(what == 1)
  {
    return get_in(state, jank_call1(core("vector"), kw("score")));
  }
  auto const cols{ jank_call2(core("get"), state, kw("columns")) };
  for(long long i{}; i < 100; ++i)
  {
    auto const col{ jank_call2(core("nth"), cols, jank_integer_create(i)) };
    auto const x{ get_in(col, vec2(kw("bottom"), kw("x"))) };
    if(x + 80 > 80 - 20) /* tube-width, bird x, bird-size */
    {
      return get_in(col, vec2(kw("bottom"), kw("y"))) + 300; /* gap is y+255 .. y+345 */
    }
  }
  return 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE GC_word jank_gc_allocated()
{
  return GC_get_total_bytes();
}

extern "C" EMSCRIPTEN_KEEPALIVE char const *jank_gc_stats()
{
#ifdef SLICE_GC
  static char buf[256];
  std::snprintf(buf,
                sizeof(buf),
                "heap=%zu free=%zu cycles=%u slices=%u slice_avg_ms=%.2f slice_max_ms=%.2f slice_total_ms=%.1f",
                GC_get_heap_size(),
                GC_get_free_bytes(),
                gc_cycles,
                gc_slices,
                gc_slices ? gc_slice_ms / gc_slices : 0.0,
                gc_slice_max_ms,
                gc_slice_ms);
#else
  static char buf[160];
  std::snprintf(buf,
                sizeof(buf),
                "heap=%zu free=%zu gcs=%u avg_ms=%.2f max_ms=%.2f",
                GC_get_heap_size(),
                GC_get_free_bytes(),
                gcs,
                gcs ? gc_ms / gcs : 0.0,
                gc_max_ms);
#endif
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

#ifdef DESKTOP_MAIN
EM_ASYNC_JS(void, next_animation_frame, (), { await new Promise(requestAnimationFrame); });

/* Linked with --wrap=WindowShouldClose: -main's loop condition, once per frame.
 * raylib's web version yields with emscripten_sleep(12), a timer; waiting for
 * the next animation frame paces the loop like emscripten_set_main_loop does. */
extern "C" bool __wrap_WindowShouldClose()
{
  if(GC_get_bytes_since_gc() >= GC_THRESHOLD)
  {
    emscripten_scan_registers(collect_with_locals);
  }
  next_animation_frame();
  return false;
}

extern "C" jank_object_ref jank_parse_command_line_args(int, char const * const *);
extern "C" jank_object_ref jank_call2(jank_object_ref, jank_object_ref, jank_object_ref);
#endif

int main(int argc, char const **argv)
{
  /* Emscripten BDWGC has DATASTART == DATAEND; desktop finds the data segment itself. */
  GC_init();
  GC_set_warn_proc(quiet_warn);
  GC_add_roots(&__global_base, &__heap_base);
#ifdef SPILL_MAIN
  GC_set_on_collection_event(on_gc);
#endif
#ifdef INCREMENTAL_GC
  /* DEFAULT_VDB incremental: correct without write barriers because every
   * heap page is considered dirty. SPILL_MAIN slices at allocations;
   * SLICE_GC advances a cycle explicitly at frame boundaries. */
  GC_enable_incremental();
  #ifdef SLICE_GC
    /* The default 15 ms limit lets a 3-5 ms stopped mark finish the whole
     * cycle in one slice. Cap it and defer the forced final attempt, or this
     * mode degenerates to ordinary between-frame collection. Not a hard
     * real-time bound: BDWGC checks the clock periodically. */
    GC_set_time_limit(GC_SLICE_TIME_LIMIT);
    GC_set_rate(GC_SLICE_RATE);
    GC_set_max_prior_attempts(0); /* finish when the driver enables a slice */
  #endif
#endif
#ifndef SPILL_MAIN
  GC_disable();
#endif
  return jank_init_static(argc, argv, true, [](int const argc, char const **argv) {
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    jank_module_register("org.jank-lang.example.flappy-bird",
                         &jank_load_org_jank_lang_example_flappy_bird);
    jank_module_register(web_ns, &jank_load_org_jank_lang_example_flappy_bird_web);
    jank_load_org_jank_lang_example_flappy_bird_web();
#ifdef DESKTOP_MAIN
    /* Same as jank's generated main: (apply -main args), after the metadata trim. */
    call_web("minimize-var-meta!");
    collect_if_needed();
    try
    {
      jank_call2(jank_deref(jank_var_intern_c("clojure.core", "apply")),
                 jank_deref(jank_var_intern_c("org.jank-lang.example.flappy-bird", "-main")),
                 jank_parse_command_line_args(argc, argv));
    }
    catch(...)
    {
      jank::util::print_current_exception();
    }
#else
    (void)argc;
    (void)argv;
    call_web("init!");
    collect_if_needed();
    emscripten_set_main_loop(frame, 0, false);
#endif
    return 0;
  });
}
