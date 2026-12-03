/* Browser entrypoint for Garbage Galaxy. Mirrors jank's generated static AOT
 * main (aot/processor.cpp gen_entrypoint), except that the blocking -main
 * loop is replaced by one web/frame! call per animation frame. The collector
 * is the ordinary between-frame one: GC stays disabled while jank code runs,
 * and collect_if_needed() runs at the frame boundary where only static data
 * (roots, Var slots, constants) is reachable. No patched Binaryen pass is
 * involved; the default page builds without EM_BINARYEN_ROOT. */
#include <emscripten.h>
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
EM_JS(int, gg_touch_x, (int i), { return Module.ggTouches[i] ? Module.ggTouches[i][0] : -1; });
EM_JS(int, gg_touch_y, (int i), { return Module.ggTouches[i] ? Module.ggTouches[i][1] : -1; });

extern "C" jank_object_ref jank_var_intern_c(char const *, char const *);
extern "C" jank_object_ref jank_deref(jank_object_ref);
extern "C" jank_object_ref jank_call0(jank_object_ref);
extern "C" void jank_load_org_jank_lang_garbage_galaxy_model();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_simulation();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_render();
extern "C" void jank_load_org_jank_lang_garbage_galaxy_web();
extern "C" char __global_base, __heap_base;
namespace jank::util { void print_current_exception(); }

#ifndef GC_THRESHOLD
  #define GC_THRESHOLD (16u << 20)
#endif

namespace
{
  constexpr auto web_ns{ "org.jank-lang.garbage-galaxy.web" };

  double gc_ms{}, gc_max_ms{};
  unsigned gcs{};

  /* Optimized wasm keeps pointers in locals that BDWGC cannot scan, so the
   * collector stays disabled while jank code runs. Between frames no jank
   * frame is live: everything reachable hangs off static data (__rt_ctx, Var
   * slots, constants), which is registered as a root. */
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

/* Read-only debug vector published by web/debug-vec: 0 mode (0 menu, 1
 * playing, 2 paused, 3 game-over), 1 score, 2 player x, 3 player y,
 * 4 enemy count, 5 projectile count, 6 deaths, 7 run seed, 8 frame count, 9 touch count. It never writes
 * game state. */
extern "C" jank_object_ref jank_call2(jank_object_ref, jank_object_ref, jank_object_ref);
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
  return jank_init_static(argc, argv, true, [](int const argc, char const **argv) {
    (void)argc;
    (void)argv;
    jank_load_clojure_core();
    jank_module_set_loaded("clojure.core");
    jank_module_register("org.jank-lang.garbage-galaxy.model",
                         &jank_load_org_jank_lang_garbage_galaxy_model);
    jank_module_register("org.jank-lang.garbage-galaxy.simulation",
                         &jank_load_org_jank_lang_garbage_galaxy_simulation);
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
