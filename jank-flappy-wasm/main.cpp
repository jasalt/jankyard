/* Browser entrypoint. Mirrors jank's generated static AOT main (aot/processor.cpp
 * gen_entrypoint), except that the blocking -main loop is replaced by one
 * web/frame! call per animation frame. */
#include <emscripten.h>
#include <gc/gc.h>
#include <cstdio>
#include <cstring>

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

  /* Optimized wasm keeps pointers in locals that BDWGC cannot scan, so the
   * collector stays disabled while jank code runs. Between frames no jank frame
   * is live: everything reachable hangs off static data (__rt_ctx, Var slots,
   * constants), which is registered as a root. */
  void collect_if_needed()
  {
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
  }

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
  GC_disable();
  return jank_init_static(argc, argv, true, [](int, char const **) {
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    jank_module_register("org.jank-lang.example.flappy-bird",
                         &jank_load_org_jank_lang_example_flappy_bird);
    jank_module_register(web_ns, &jank_load_org_jank_lang_example_flappy_bird_web);
    jank_load_org_jank_lang_example_flappy_bird_web();
    call_web("init!");
    collect_if_needed();
    emscripten_set_main_loop(frame, 0, false);
    return 0;
  });
}
