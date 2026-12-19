/*
 * tests/test_libretro_frontend.c -- strict mock libretro frontend for the
 * nano_j2me libretro core.
 *
 * This program dlopen()s the core and drives it the way RetroArch would:
 * set_environment, callbacks, init, load_game, run frames, serialize checks,
 * unload_game, deinit.  It asserts the core's ABI/behaviour contract so the
 * core can be validated on a machine without RetroArch installed.
 *
 * Build (from the repository root):
 *   cc -std=c99 -O2 -Wall -Wextra -I src/port/libretro \
 *      -o build/test_libretro_frontend tests/test_libretro_frontend.c -ldl
 *
 * Usage:
 *   build/test_libretro_frontend --core CORE.so --jar GAME.jar [options]
 *
 * Options:
 *   --core PATH        libretro core shared object (required)
 *   --jar PATH         game file passed to retro_load_game (required)
 *   --frames N         frames to run per cycle (default 180)
 *   --pace-us N        real-time pause before each retro_run in microseconds
 *                      (default 0 = maximally tight loop).  The nano_j2me core
 *                      advances its J2ME VM on a helper thread; --pace-us 16667
 *                      models a RetroArch 60 Hz loop, while the tight default
 *                      is the stricter, faster starvation check.
 *   --audio-required   fail unless the core emits at least one nonzero sample
 *   --input-check      drive joypad/keyboard/pointer and require the core to poll
 *   --expect-load-fail fail unless retro_load_game rejects the --jar file
 *   --cycle            load/run/unload twice in the same process
 *   --rotation N       expect SET_ROTATION for N degrees (0/90/180/270) or the
 *                      raw rotation code (0..3); N>3 must be a multiple of 90
 *   --set k=v          core option override, repeatable (frontend value)
 *   --save-dir PATH    directory reported as system/save directory
 *   --visual-required  enforce non-black + animated frame content
 *   --static-ok        with --visual-required, accept a static (non-animated) frame
 *   --min-nonblack N   non-black pixel threshold for --visual-required (default 1)
 *   --serialize-timing N
 *                      after the frame run, measure N save+restore pairs and
 *                      print min/median milliseconds (frontend rewind/runahead
 *                      cost); does not affect pass/fail
 *   --timeout N        watchdog seconds (default 30, 0 disables)
 *   -h, --help         this help
 *
 * Exit codes: 0 pass, 1 check failure, 2 usage/setup error, 3 core load error,
 *             4 watchdog timeout, 5 fatal signal from the core.
 *
 * Notes on deliberate leniency (echoed to the Lead):
 *   * Frame content is only *enforced* with --visual-required.  tests/fixtures/
 *     alphademo.jar has a single MIDlet that paints black and calls
 *     notifyDestroyed() during load, so a correct core presents black frames;
 *     tools/check_libretro_frontend.sh enforces content with loopdemo.jar and
 *     uses alphademo as a present/load smoke test.
 *   * Audio size is reported (expected ~735 stereo frames per 60 Hz run) but
 *     not asserted: the libretro API permits variable-size and silent batches.
 *     --audio-required only demands at least one nonzero sample.
 *   * Pointer input is exercised but never required; a core may map touch
 *     through joypad buttons instead.
 *   * retro_get_region and the cheat/memory/controller-port entry points are
 *     reported when absent, not failed: RetroArch may require some of them
 *     (retro_get_region in particular) even though the core ABI does not.
 *   * Frames are not paced by default (--pace-us 0): a tight retro_run loop is
 *     the stricter check for the core's helper-thread frame production.  Use
 *     --pace-us 16667 to model a real RetroArch 60 Hz display loop.
 */

#define _XOPEN_SOURCE 700

#include <dlfcn.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "libretro.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_OVERRIDES 64
#define MAX_OPTIONS 64
#define MAX_STORED_OPTION_VALUES 24
#define OPT_KEY_MAX 128
#define OPT_VALUE_MAX 256
#define MAX_MISSING_KEYS 8
#define LOG_LINE_LIMIT 2000

/* ------------------------------------------------------------------ */
/* Configuration                                                       */
/* ------------------------------------------------------------------ */

struct config
{
   char core_path[PATH_MAX];
   char jar_path[PATH_MAX];
   char save_dir[PATH_MAX];
   unsigned frames;
   unsigned pace_us;
   int audio_required;
   int input_check;
   int multitouch_check;
   int cheat_check;
   int expect_load_fail;
   int cycle;
   int rotation_expect_set;
   unsigned rotation_expect_code;
   int visual_required;
   int static_ok;
   unsigned min_nonblack;
   int timeout_s;
   char dump_dir[PATH_MAX];
   unsigned dump_every;

   /* Frontend feature negotiation.  These are decided before the core's
    * retro_set_environment() call, because that is when a core asks whether
    * the frontend supports bitmask input and a rumble interface. */
   int input_bitmask;
   int expect_keychars;
   int rumble_check, strong_only, sensor_check, legacy_options;
   unsigned screen_expect_w;
   unsigned screen_expect_h;
   char expect_locale[32];
   char expect_canvas[32];

   /* Optional frame:key script (same syntax as the CLI runner).  The harness
    * turns the named J2ME keys into joypad bits so a libretro probe can reach
    * gameplay instead of stopping on a title menu. */
   char keys_path[PATH_MAX];

   /* --serialize-timing N: after the frame run, measure N save+restore
    * pairs and print min/median milliseconds.  A frontend's rewind buffer
    * and runahead both spend this cost per stored/restored frame, so the
    * number describes what those frontend features can afford. */
   unsigned serialize_timing;
};

static struct config cfg = {
   .frames = 180u,
   .min_nonblack = 1u,
   .timeout_s = 30
};

/* ------------------------------------------------------------------ */
/* Core option / override storage                                      */
/* ------------------------------------------------------------------ */

struct option_override
{
   char key[OPT_KEY_MAX];
   char value[OPT_VALUE_MAX];
};

static struct option_override g_overrides[MAX_OVERRIDES];
static int g_override_count;

struct option_def
{
   char key[OPT_KEY_MAX];
   char default_value[OPT_VALUE_MAX];
   char values[MAX_STORED_OPTION_VALUES][OPT_VALUE_MAX];
   int n_values_stored;
   int n_values_total;
};

static struct option_def g_options[MAX_OPTIONS];
static int g_option_count;

/* ------------------------------------------------------------------ */
/* Environment observations                                            */
/* ------------------------------------------------------------------ */

struct env_state
{
   int pixel_format_set;
   enum retro_pixel_format pixel_format;
   int pixel_format_calls;

   int rotation_set;
   unsigned rotation;
   int rotation_calls;

   int keyboard_cb_set;
   retro_keyboard_event_t keyboard_cb;

   int input_descriptor_count;

   int support_no_game_set;
   bool support_no_game;

   /* RETRO_ENVIRONMENT_SET_MEMORY_MAPS: the core publishes the VM arena as a
    * SYSTEM_RAM descriptor for frontend cheat search / memory views. */
   int memory_maps_calls;
   unsigned memory_maps_descriptors;
   void *memory_maps_ptr;
   size_t memory_maps_len;
   unsigned memory_maps_flags;

   int performance_level_set;
   unsigned performance_level;

   int core_options_version_calls;
   int core_options_v2_calls;
   int core_options_v1_calls;
   int legacy_variables_calls;

   int set_geometry_calls;
   int set_av_info_calls;
   int set_av_info_outside_run;
   struct retro_system_av_info av_info_override;
   struct retro_game_geometry geometry_override;

   int shutdown_requested;
   int log_interface_calls;
   int log_lines;
   int message_count;

   unsigned long long get_variable_queries;
   unsigned long long get_variable_hits;
   unsigned long long get_variable_misses;
   char missing_keys[MAX_MISSING_KEYS][OPT_KEY_MAX];
   int missing_key_count;

   unsigned long long set_rotation_invalid;

   /* RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: the harness answers this before
    * retro_init(); input_state() then serves the mask query when enabled. */
   int bitmask_supported;
   unsigned long long bitmask_calls;

   /* RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE and the callbacks it hands out. */
   unsigned sensor_enabled, sensor_disabled, sensor_reads;
   int rumble_interface_supported;
   unsigned long long rumble_interface_calls;
   retro_set_rumble_state_t rumble_cb;
   unsigned long long rumble_calls;
   unsigned long long rumble_nonzero;
   unsigned long long rumble_stops;
   unsigned rumble_effect_mask;
   unsigned rumble_max_strength;
   unsigned long long rumble_error_lines;

   /* Observations made from the fixture's own log lines. */
   unsigned long long keychar_lines;
   /* Every finger the runtime reports must reach the Java listener and
    * the MIDP Canvas must still be owned by the first one. */
   unsigned long long mpt_finger0_lines;
   unsigned long long mpt_finger1_lines;
   unsigned long long canvas_down_lines;
   char locale_seen[32];
   char canvas_seen[32];
   int feature_lines;
};

/* ------------------------------------------------------------------ */
/* Per-game-session statistics                                         */
/* ------------------------------------------------------------------ */

struct session_stats
{
   unsigned long long runs;

   unsigned long long video_calls;
   unsigned long long video_null;
   unsigned long long video_pitch_bad;
   unsigned long long video_geometry_bad;

   uint64_t *frame_hashes;
   size_t frame_hash_count;
   size_t frame_hash_cap;

   unsigned long long nonblack_max;
   unsigned long long nonblack_min;
   int nonblack_seen;
   unsigned long long frames_with_content;

   unsigned long long audio_batch_calls;
   unsigned long long audio_sample_calls;
   unsigned long long audio_frames;
   unsigned long long audio_nonzero;
   unsigned long long audio_null_batches;
   unsigned long long audio_oversized_batches;
   unsigned long long runs_without_audio;
   int audio_peak;

   unsigned long long poll_calls;
   unsigned long long input_state_calls;
   unsigned long long input_joypad_queries;   /* per-button queries only */
   unsigned long long input_mask_queries;     /* RETRO_DEVICE_ID_JOYPAD_MASK */
   unsigned long long input_pressed_queries;
   unsigned long long input_pointer_queries;
   unsigned long long input_keyboard_queries;
   unsigned long long pressed_frames;
   unsigned long long keyboard_events;

   size_t serialize_size_at_load;
};

/* ------------------------------------------------------------------ */
/* Core API table                                                      */
/* ------------------------------------------------------------------ */

struct core_api
{
   void (*set_environment)(retro_environment_t cb);
   void (*set_video_refresh)(retro_video_refresh_t cb);
   void (*set_audio_sample)(retro_audio_sample_t cb);
   void (*set_audio_sample_batch)(retro_audio_sample_batch_t cb);
   void (*set_input_poll)(retro_input_poll_t cb);
   void (*set_input_state)(retro_input_state_t cb);

   void (*init)(void);
   void (*deinit)(void);
   unsigned (*api_version)(void);
   void (*get_system_info)(struct retro_system_info *info);
   void (*get_system_av_info)(struct retro_system_av_info *info);
   void (*set_controller_port_device)(unsigned port, unsigned device);
   void (*reset)(void);
   void (*run)(void);
   size_t (*serialize_size)(void);
   bool (*serialize)(void *data, size_t size);
   bool (*unserialize)(const void *data, size_t size);
   void (*cheat_reset)(void);
   void (*cheat_set)(unsigned index, bool enabled, const char *code);
   bool (*load_game)(const struct retro_game_info *game);
   bool (*load_game_special)(unsigned type,
                             const struct retro_game_info *info, size_t num_info);
   void (*unload_game)(void);
   unsigned (*get_region)(void);
   void *(*get_memory_data)(unsigned id);
   size_t (*get_memory_size)(unsigned id);
};

static struct core_api api;

static struct
{
   void *lib;
   char core_abs[PATH_MAX];
   char jar_abs[PATH_MAX];
   char *save_dir;
   int save_dir_owned;
   struct env_state env;
   struct session_stats ses;
   int have_geometry;
   int in_retro_run;
   unsigned expected_width;
   unsigned expected_height;
   unsigned long long total_runs;
   unsigned long long total_video_calls;
   unsigned long long total_audio_frames;
   unsigned long long total_audio_nonzero;
} g;

/* Input state driven by the harness. */
static unsigned g_pad_state;
static int g_pointer_pressed;
/* --multitouch-check drives two independent fingers; the legacy single
 * pointer fields stay unused in that mode. */
static int g_multitouch_count;
static int g_multitouch_pressed;

static void check_multitouch_input(void);

/* Single-pointer tap position from a pressed@X,Y script entry (canvas px). */
static int g_pointer_axis_x_px;
static int g_pointer_axis_y_px;

static int pointer_axis_x(int px);
static int pointer_axis_y(int py);

/* Frame:key script loaded by --keys (see the CLI's syntax). */
#define MAX_KEY_EVENTS 1024
#define KEY_EVENT_HOLD_FRAMES 2u
struct key_event
{
   unsigned frame;
   unsigned joy;
   int pointer;              /* 1 = pressed@X,Y entry (single pointer tap) */
   int px, py;               /* tap position in MIDP canvas pixels */
};
static struct key_event g_key_events[MAX_KEY_EVENTS];
static int g_key_event_count;
static unsigned char g_key_down[RETROK_LAST + 1];

/* ------------------------------------------------------------------ */
/* Output helpers                                                      */
/* ------------------------------------------------------------------ */

static int g_checks_run;
static int g_checks_failed;
static int g_checks_skipped;

static void note(const char *fmt, ...)
{
   va_list ap;
   printf("[info] ");
   va_start(ap, fmt);
   vprintf(fmt, ap);
   va_end(ap);
   printf("\n");
}

static void skip_check(const char *name, const char *fmt, ...)
{
   va_list ap;
   g_checks_skipped++;
   printf("SKIP %s: ", name);
   va_start(ap, fmt);
   vprintf(fmt, ap);
   va_end(ap);
   printf("\n");
}

static int check(const char *name, int ok, const char *fmt, ...)
{
   va_list ap;
   g_checks_run++;
   if (!ok)
      g_checks_failed++;
   printf("%s %s: ", ok ? "PASS" : "FAIL", name);
   va_start(ap, fmt);
   vprintf(fmt, ap);
   va_end(ap);
   printf("\n");
   return ok;
}

/* ------------------------------------------------------------------ */
/* Watchdog / fatal signal handlers                                    */
/* ------------------------------------------------------------------ */

static void on_alarm(int sig)
{
   static const char msg[] =
      "FAIL watchdog: core did not finish within the harness time limit\n";
   (void)sig;
   if (write(STDERR_FILENO, msg, sizeof(msg) - 1) < 0) {
      /* nothing sensible to do in a signal handler */
   }
   _exit(4);
}

static void on_fatal_signal(int sig)
{
   static const char msg[] = "FAIL core_crashed: core raised a fatal signal\n";
   (void)sig;
   if (write(STDERR_FILENO, msg, sizeof(msg) - 1) < 0) {
      /* nothing sensible to do in a signal handler */
   }
   _exit(5);
}

static void install_handlers(void)
{
   struct sigaction sa;

   memset(&sa, 0, sizeof(sa));
   sa.sa_handler = on_alarm;
   sigemptyset(&sa.sa_mask);
   sa.sa_flags = 0;
   sigaction(SIGALRM, &sa, NULL);

   sa.sa_handler = on_fatal_signal;
   sigemptyset(&sa.sa_mask);
   sa.sa_flags = SA_RESETHAND;
   sigaction(SIGSEGV, &sa, NULL);
   sigaction(SIGABRT, &sa, NULL);
   sigaction(SIGFPE, &sa, NULL);
   sigaction(SIGBUS, &sa, NULL);

   if (cfg.timeout_s > 0)
      alarm((unsigned)cfg.timeout_s);
}

/* ------------------------------------------------------------------ */
/* Option / override helpers                                           */
/* ------------------------------------------------------------------ */

static void trim_option_value(char *dst, size_t dst_size, const char *src)
{
   size_t i;
   if (!dst || dst_size == 0)
      return;
   dst[0] = '\0';
   if (!src)
      return;
   while (*src == ' ')
      src++;
   for (i = 0; i + 1 < dst_size && src[i]; i++)
      dst[i] = src[i];
   dst[i] = '\0';
   while (i > 0 && (dst[i - 1] == ' ' || dst[i - 1] == '\t'))
      dst[--i] = '\0';
}

static void print_option(const struct option_def *opt)
{
   int i;
   printf("[coreopt] key=%s default=%s values=", opt->key, opt->default_value);
   for (i = 0; i < opt->n_values_stored; i++)
      printf("%s%s", i ? "," : "", opt->values[i]);
   if (opt->n_values_total > opt->n_values_stored)
      printf(",...");
   printf("\n");
}

static void store_option(const char *key, const char *default_value,
                         const char *const *values, int n_values)
{
   struct option_def *opt;
   int i;

   if (!key || !key[0] || g_option_count >= MAX_OPTIONS)
      return;

   opt = &g_options[g_option_count++];
   memset(opt, 0, sizeof(*opt));
   snprintf(opt->key, sizeof(opt->key), "%s", key);
   trim_option_value(opt->default_value, sizeof(opt->default_value),
                     default_value);
   if (!opt->default_value[0] && n_values > 0 && values && values[0])
      trim_option_value(opt->default_value, sizeof(opt->default_value),
                        values[0]);
   for (i = 0; i < n_values && i < MAX_STORED_OPTION_VALUES; i++)
      trim_option_value(opt->values[i], sizeof(opt->values[i]), values[i]);
   opt->n_values_stored = n_values < MAX_STORED_OPTION_VALUES
                             ? n_values
                             : MAX_STORED_OPTION_VALUES;
   opt->n_values_total = n_values;
   print_option(opt);
}

static void register_options_v2(const struct retro_core_options_v2 *opts)
{
   const struct retro_core_option_v2_definition *def;

   g_option_count = 0;
   if (!opts || !opts->definitions)
   {
      note("SET_CORE_OPTIONS_V2: core cleared all options");
      return;
   }
   for (def = opts->definitions; def->key; def++)
   {
      const char *values[RETRO_NUM_CORE_OPTION_VALUES_MAX];
      int n = 0;
      while (n < RETRO_NUM_CORE_OPTION_VALUES_MAX &&
             def->values[n].value)
         values[n] = def->values[n].value, n++;
      store_option(def->key, def->default_value, values, n);
   }
}

static void register_options_v1(const struct retro_core_option_definition *defs)
{
   g_option_count = 0;
   if (!defs)
   {
      note("SET_CORE_OPTIONS: core cleared all options");
      return;
   }
   for (; defs->key; defs++)
   {
      const char *values[RETRO_NUM_CORE_OPTION_VALUES_MAX];
      int n = 0;
      while (n < RETRO_NUM_CORE_OPTION_VALUES_MAX &&
             defs->values[n].value)
         values[n] = defs->values[n].value, n++;
      store_option(defs->key, defs->default_value, values, n);
   }
}

/* Legacy SET_VARIABLES: value is "Description; value1|value2|...". */
static void register_legacy_variables(const struct retro_variable *vars)
{
   g_option_count = 0;
   if (!vars)
      return;
   for (; vars->key; vars++)
   {
      const char *values[RETRO_NUM_CORE_OPTION_VALUES_MAX];
      int n = 0;
      const char *p = vars->value ? strchr(vars->value, ';') : NULL;
      char joined[OPT_VALUE_MAX];
      char *tok;
      char *save = NULL;

      if (!p)
         continue;
      p++;
      while (*p == ' ')
         p++;
      snprintf(joined, sizeof(joined), "%s", p);
      for (tok = strtok_r(joined, "|", &save);
           tok && n < RETRO_NUM_CORE_OPTION_VALUES_MAX;
           tok = strtok_r(NULL, "|", &save))
         values[n++] = tok;
      store_option(vars->key, n > 0 ? values[0] : NULL, values, n);
   }
}

static const char *find_override(const char *key)
{
   int i;
   for (i = 0; i < g_override_count; i++)
      if (strcmp(g_overrides[i].key, key) == 0)
         return g_overrides[i].value;
   return NULL;
}

static const char *find_option_default(const char *key)
{
   int i;
   for (i = 0; i < g_option_count; i++)
      if (strcmp(g_options[i].key, key) == 0)
         return g_options[i].default_value;
   return NULL;
}

/* ------------------------------------------------------------------ */
/* Logging                                                             */
/* ------------------------------------------------------------------ */

static void RETRO_CALLCONV h_log(enum retro_log_level level,
                                 const char *fmt, ...);

/* ------------------------------------------------------------------ */
/* Environment callback                                                */
/* ------------------------------------------------------------------ */

#define MAX_UNKNOWN_COMMANDS 32
static unsigned g_unknown_commands[MAX_UNKNOWN_COMMANDS];
static int g_unknown_command_count;

static void note_unknown_command(unsigned cmd)
{
   int i;
   for (i = 0; i < g_unknown_command_count; i++)
      if (g_unknown_commands[i] == cmd)
         return;
   if (g_unknown_command_count < MAX_UNKNOWN_COMMANDS)
      g_unknown_commands[g_unknown_command_count++] = cmd;
   printf("[env] unsupported environment command %u (returning false)\n",
          cmd);
}

static bool RETRO_CALLCONV h_set_rumble_state(unsigned port,
                                              enum retro_rumble_effect effect,
                                              uint16_t strength)
{
   if (port != 0)
      return false;
   if (cfg.strong_only && effect == RETRO_RUMBLE_WEAK)
      return false;
   g.env.rumble_calls++;
   if (effect == RETRO_RUMBLE_STRONG || effect == RETRO_RUMBLE_WEAK)
      g.env.rumble_effect_mask |= 1u << (unsigned)effect;
   if (strength)
   {
      g.env.rumble_nonzero++;
      if (strength > g.env.rumble_max_strength)
         g.env.rumble_max_strength = strength;
   }
   else
      g.env.rumble_stops++;
   return true;
}

static bool RETRO_CALLCONV h_sensor_state(unsigned port, enum retro_sensor_action action,
                                         unsigned rate)
{
   if (port || action > RETRO_SENSOR_ILLUMINANCE_DISABLE) return false;
   unsigned mask = 1u << ((unsigned)action / 2);
   if ((unsigned)action % 2) g.env.sensor_disabled |= mask;
   else if (rate == 60) g.env.sensor_enabled |= mask;
   else return false;
   return true;
}

static float RETRO_CALLCONV h_sensor_value(unsigned port, unsigned id)
{
   static const float values[] = {1.f, 0.f, -1.f, 0.5f, -0.5f, 0.f, 42.f};
   if (port || id > RETRO_SENSOR_ILLUMINANCE) return 0.f;
   g.env.sensor_reads |= 1u << id;
   return values[id];
}

static bool RETRO_CALLCONV h_environment(unsigned cmd, void *data)
{
   switch (cmd & 0xffffu)
   {
      case (RETRO_ENVIRONMENT_SET_ROTATION & 0xffffu):
         if (!data)
            return false;
         g.env.rotation_set = 1;
         g.env.rotation_calls++;
         g.env.rotation = *(const unsigned *)data;
         if (g.env.rotation > 3)
            g.env.set_rotation_invalid++;
         return true;

      case (RETRO_ENVIRONMENT_GET_OVERSCAN & 0xffffu):
         if (data)
            *(bool *)data = false;
         return true;

      case (RETRO_ENVIRONMENT_GET_CAN_DUPE & 0xffffu):
         if (data)
            *(bool *)data = true;
         return true;

      case (RETRO_ENVIRONMENT_SET_MESSAGE & 0xffffu):
      {
         const struct retro_message *msg = (const struct retro_message *)data;
         g.env.message_count++;
         if (msg && msg->msg)
            printf("[env] SET_MESSAGE (%u frames): %s\n", msg->frames,
                   msg->msg);
         return true;
      }

      case (RETRO_ENVIRONMENT_SHUTDOWN & 0xffffu):
         g.env.shutdown_requested = 1;
         note("core requested SHUTDOWN");
         return true;

      case (RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL & 0xffffu):
         if (!data)
            return false;
         g.env.performance_level_set = 1;
         g.env.performance_level = *(const unsigned *)data;
         return true;

      case (RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY & 0xffffu):
         if (!data)
            return false;
         *(const char **)data = g.save_dir;
         return true;

      case (RETRO_ENVIRONMENT_SET_PIXEL_FORMAT & 0xffffu):
         if (!data)
            return false;
         g.env.pixel_format_set = 1;
         g.env.pixel_format_calls++;
         g.env.pixel_format = *(const enum retro_pixel_format *)data;
         return true;

      case (RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS & 0xffffu):
      {
         const struct retro_input_descriptor *desc =
            (const struct retro_input_descriptor *)data;
         int n = 0;
         if (!desc)
            return false;
         for (; desc->description; desc++)
         {
            if (n < 24)
               printf("[env] input descriptor: port=%u device=%u index=%u "
                      "id=%u desc=%s\n",
                      desc->port, desc->device, desc->index, desc->id,
                      desc->description);
            n++;
         }
         g.env.input_descriptor_count = n;
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK & 0xffffu):
      {
         const struct retro_keyboard_callback *kb =
            (const struct retro_keyboard_callback *)data;
         if (!kb || !kb->callback)
            return false;
         g.env.keyboard_cb = kb->callback;
         g.env.keyboard_cb_set = 1;
         return true;
      }

      case (RETRO_ENVIRONMENT_GET_VARIABLE & 0xffffu):
      {
         struct retro_variable *var = (struct retro_variable *)data;
         const char *value;
         if (!var || !var->key)
            return false;
         g.env.get_variable_queries++;
         value = find_override(var->key);
         if (!value)
         {
            value = find_option_default(var->key);
            if (!value)
            {
               g.env.get_variable_misses++;
               if (g.env.missing_key_count < MAX_MISSING_KEYS)
               {
                  snprintf(g.env.missing_keys[g.env.missing_key_count],
                           OPT_KEY_MAX, "%s", var->key);
                  g.env.missing_key_count++;
               }
            }
         }
         if (value)
            g.env.get_variable_hits++;
         var->value = value;
         /* A frontend supports the call even when the key is unknown. */
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_VARIABLES & 0xffffu):
         g.env.legacy_variables_calls++;
         register_legacy_variables(
            (const struct retro_variable *)data);
         return true;

      case (RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE & 0xffffu):
         if (data)
            *(bool *)data = false;
         return true;

      case (RETRO_ENVIRONMENT_SET_MEMORY_MAPS & 0xffffu):
      {
         const struct retro_memory_map *map = (const struct retro_memory_map *)data;
         g.env.memory_maps_calls++;
         if (!map || map->num_descriptors == 0u)
         {
            g.env.memory_maps_descriptors = 0;
            g.env.memory_maps_ptr = NULL;
            g.env.memory_maps_len = 0;
            g.env.memory_maps_flags = 0;
            return true;
         }
         if (!map->descriptors)
            return false;
         g.env.memory_maps_descriptors = map->num_descriptors;
         g.env.memory_maps_ptr = map->descriptors[0].ptr;
         g.env.memory_maps_len = map->descriptors[0].len;
         g.env.memory_maps_flags = map->descriptors[0].flags;
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME & 0xffffu):
         if (!data)
            return false;
         g.env.support_no_game_set = 1;
         g.env.support_no_game = *(const bool *)data;
         return true;

      case (RETRO_ENVIRONMENT_GET_LIBRETRO_PATH & 0xffffu):
         if (!data)
            return false;
         *(const char **)data = g.core_abs;
         return true;

      case (RETRO_ENVIRONMENT_GET_LOG_INTERFACE & 0xffffu):
      {
         struct retro_log_callback *cb = (struct retro_log_callback *)data;
         if (!cb)
            return false;
         g.env.log_interface_calls++;
         cb->log = h_log;
         return true;
      }

      case (RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY & 0xffffu):
         if (data)
            *(const char **)data = g.save_dir;
         return true;

      case (RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY & 0xffffu):
         if (!data)
            return false;
         *(const char **)data = g.save_dir;
         return true;

      case (RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO & 0xffffu):
         /* libretro.h permits driver reinitialization only inside retro_run.
          * Initial geometry is queried through retro_get_system_av_info. */
         if (!g.in_retro_run)
         {
            g.env.set_av_info_outside_run++;
            return false;
         }
         if (!data)
            return false;
         g.env.set_av_info_calls++;
         g.env.av_info_override =
            *(const struct retro_system_av_info *)data;
         return true;

      case (RETRO_ENVIRONMENT_SET_GEOMETRY & 0xffffu):
         if (!data)
            return false;
         g.env.set_geometry_calls++;
         g.env.geometry_override = *(const struct retro_game_geometry *)data;
         return true;

      case (RETRO_ENVIRONMENT_GET_LANGUAGE & 0xffffu):
         if (data)
            *(unsigned *)data = RETRO_LANGUAGE_ENGLISH;
         return true;

      case (RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION & 0xffffu):
         if (data)
            *(unsigned *)data = cfg.legacy_options ? 0 : 2;
         g.env.core_options_version_calls++;
         return true;

      case (RETRO_ENVIRONMENT_SET_CORE_OPTIONS & 0xffffu):
         g.env.core_options_v1_calls++;
         register_options_v1(
            (const struct retro_core_option_definition *)data);
         return true;

      case (RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL & 0xffffu):
      {
         const struct retro_core_options_intl *intl =
            (const struct retro_core_options_intl *)data;
         g.env.core_options_v1_calls++;
         register_options_v1(intl ? intl->us : NULL);
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2 & 0xffffu):
         g.env.core_options_v2_calls++;
         register_options_v2(
            (const struct retro_core_options_v2 *)data);
         return true;

      case (RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL & 0xffffu):
      {
         const struct retro_core_options_v2_intl *intl =
            (const struct retro_core_options_v2_intl *)data;
         g.env.core_options_v2_calls++;
         register_options_v2(intl ? intl->us : NULL);
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY & 0xffffu):
         return true;

      case (RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION & 0xffffu):
         if (data)
            *(unsigned *)data = 1;
         return true;

      case (RETRO_ENVIRONMENT_SET_MESSAGE_EXT & 0xffffu):
      {
         const struct retro_message_ext *msg =
            (const struct retro_message_ext *)data;
         g.env.message_count++;
         if (msg && msg->msg)
            printf("[env] SET_MESSAGE_EXT: %s\n", msg->msg);
         return true;
      }

      case (RETRO_ENVIRONMENT_SET_CONTROLLER_INFO & 0xffffu):
         return true;

      /* Known commands this simple frontend does not provide.  Cores must
       * tolerate a false return value for these optional interfaces. */
      case (RETRO_ENVIRONMENT_SET_HW_RENDER & 0xffffu):
      case 4:  /* reserved */
      case 5:  /* reserved */
      case (RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK & 0xffffu):
      case (RETRO_ENVIRONMENT_SET_AUDIO_CALLBACK & 0xffffu):
      case (RETRO_ENVIRONMENT_GET_PERF_INTERFACE & 0xffffu):
      case (RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO & 0xffffu):
      case (RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER & 0xffffu):
      case (RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION & 0xffffu):
      case (RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE & 0xffffu):
      case (RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE & 0xffffu):
      case (RETRO_ENVIRONMENT_GET_VFS_INTERFACE & 0xffffu):
         return false;

      case (RETRO_ENVIRONMENT_GET_FASTFORWARDING & 0xffffu):
         if (data)
            *(bool *)data = false;
         return true;

      case (RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE & 0xffffu):
         if (data)
            *(float *)data = 60.0f;
         return true;

      case (RETRO_ENVIRONMENT_GET_INPUT_BITMASKS & 0xffffu):
         /* true => the core may poll one RETRO_DEVICE_ID_JOYPAD_MASK value
          * instead of asking for every button. */
         g.env.bitmask_calls++;
         return g.env.bitmask_supported != 0;

      case (RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE & 0xffffu):
         if (!cfg.sensor_check || !data) return false;
         ((struct retro_sensor_interface *)data)->set_sensor_state = h_sensor_state;
         ((struct retro_sensor_interface *)data)->get_sensor_input = h_sensor_value;
         return true;

      case (RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE & 0xffffu):
         g.env.rumble_interface_calls++;
         if (!g.env.rumble_interface_supported || !data)
            return false;
         ((struct retro_rumble_interface *)data)->set_rumble_state =
            h_set_rumble_state;
         g.env.rumble_cb = h_set_rumble_state;
         return true;

      case (RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE & 0xffffu):
         if (data)
            *(unsigned *)data = 3u; /* video + audio enabled */
         return true;

      default:
         note_unknown_command(cmd);
         return false;
   }
}

/* ------------------------------------------------------------------ */
/* Core log callback                                                   */
/* ------------------------------------------------------------------ */

static void RETRO_CALLCONV h_log(enum retro_log_level level,
                                 const char *fmt, ...)
{
   static const char *const level_names[] = {
      "debug", "info", "warn", "error"
   };
   const char *level_name = "log";
   char buffer[2048];
   va_list ap;

   if (!fmt)
      return;
   va_start(ap, fmt);
   vsnprintf(buffer, sizeof(buffer), fmt, ap);
   va_end(ap);

   g.env.log_lines++;
   if (level >= 0 && level <= RETRO_LOG_ERROR)
      level_name = level_names[(int)level];

   /* The fixtures report through System.out, which the core forwards to the
    * frontend log.  Count the lines a feature check consumes rather than
    * re-parsing the whole log after the fact. */
   if (strstr(buffer, "KEYCHAR code="))
      g.env.keychar_lines++;
   if (strstr(buffer, "MPT id=0 state="))
      g.env.mpt_finger0_lines++;
   if (strstr(buffer, "MPT id=1 state="))
      g.env.mpt_finger1_lines++;
   if (strstr(buffer, "CANVAS down "))
      g.env.canvas_down_lines++;
   if (level >= RETRO_LOG_WARN && strstr(buffer, "rumble"))
      g.env.rumble_error_lines++;
   {
      static const char locale_prefix[] = "FEATURE locale=";
      static const char canvas_prefix[] = "FEATURE canvas=";
      const char *p = strstr(buffer, locale_prefix);
      if (p)
      {
         size_t n = 0;
         p += sizeof(locale_prefix) - 1;
         while (p[n] && !isspace((unsigned char)p[n]) &&
                n + 1 < sizeof(g.env.locale_seen))
         {
            g.env.locale_seen[n] = p[n];
            n++;
         }
         g.env.locale_seen[n] = '\0';
         g.env.feature_lines++;
      }
      p = strstr(buffer, canvas_prefix);
      if (p)
      {
         size_t n = 0;
         p += sizeof(canvas_prefix) - 1;
         while (p[n] && !isspace((unsigned char)p[n]) &&
                n + 1 < sizeof(g.env.canvas_seen))
         {
            g.env.canvas_seen[n] = p[n];
            n++;
         }
         g.env.canvas_seen[n] = '\0';
         g.env.feature_lines++;
      }
   }

   if (g.env.log_lines <= LOG_LINE_LIMIT)
   {
      printf("[core][%s] %s", level_name, buffer);
      if (!buffer[0] || buffer[strlen(buffer) - 1] != '\n')
         printf("\n");
   }
   else if (g.env.log_lines == LOG_LINE_LIMIT + 1)
      printf("[core] (further core log lines suppressed)\n");
}

/* ------------------------------------------------------------------ */
/* Video / audio / input callbacks                                     */
/* ------------------------------------------------------------------ */

static uint64_t fnv1a(uint64_t hash, unsigned char byte)
{
   hash ^= byte;
   hash *= 1099511628211ULL;
   return hash;
}

static void dump_frame_ppm(const char *dir, unsigned long long index,
                           const unsigned char *frame, unsigned width,
                           unsigned height, size_t pitch)
{
   char path[PATH_MAX];
   FILE *f;
   unsigned y, x;
   snprintf(path, sizeof(path), "%s/frame-%05llu.ppm", dir, index);
   f = fopen(path, "wb");
   if (!f)
      return;
   fprintf(f, "P6\n%u %u\n255\n", width, height);
   for (y = 0; y < height; y++)
   {
      const unsigned char *row = frame + (size_t)y * pitch;
      for (x = 0; x < width; x++)
      {
         unsigned v = (unsigned)row[x * 2] | ((unsigned)row[x * 2 + 1] << 8);
         unsigned char rgb[3];
         unsigned r = (v >> 11) & 0x1fu;
         unsigned g = (v >> 5) & 0x3fu;
         unsigned b = v & 0x1fu;
         rgb[0] = (unsigned char)((r * 255u + 15u) / 31u);
         rgb[1] = (unsigned char)((g * 255u + 31u) / 63u);
         rgb[2] = (unsigned char)((b * 255u + 15u) / 31u);
         fwrite(rgb, 1, 3, f);
      }
   }
   fclose(f);
}

static void RETRO_CALLCONV h_video(const void *data, unsigned width,
                                   unsigned height, size_t pitch)
{
   struct session_stats *s = &g.ses;

   s->video_calls++;

   if (!data)
   {
      s->video_null++;
      if (s->video_null == 1)
         printf("[video] retro_run presented a NULL frame (frame duping is "
                "allowed by libretro but the core contract for this test is "
                "non-NULL)\n");
      return;
   }
   if (width == 0 || height == 0 || width > 4096 || height > 4096)
   {
      s->video_geometry_bad++;
      return;
   }
   if (pitch < (size_t)width * 2)
   {
      s->video_pitch_bad++;
      if (s->video_pitch_bad == 1)
         printf("[video] pitch %zu is smaller than width*2=%u\n", pitch,
                width * 2);
      return;
   }
   if (pitch != (size_t)width * 2)
   {
      s->video_pitch_bad++;
      if (s->video_pitch_bad == 1)
         printf("[video] pitch %zu != width*2=%u (RGB565 frames must be "
                "tightly packed per row)\n", pitch, width * 2);
   }
   if (g.have_geometry &&
       (width != g.expected_width || height != g.expected_height))
   {
      s->video_geometry_bad++;
      if (s->video_geometry_bad == 1)
         printf("[video] frame %ux%u does not match av_info %ux%u\n", width,
                height, g.expected_width, g.expected_height);
   }

   {
      const unsigned char *frame = (const unsigned char *)data;
      uint64_t hash = 1469598103934665603ULL;
      unsigned long long nonblack = 0;
      unsigned y, x, row_bytes = width * 2;

      hash = fnv1a(hash, (unsigned char)(width & 0xff));
      hash = fnv1a(hash, (unsigned char)(height & 0xff));

      for (y = 0; y < height; y++)
      {
         const unsigned char *row = frame + (size_t)y * pitch;
         for (x = 0; x < row_bytes; x += 2)
         {
            unsigned char lo = row[x];
            unsigned char hi = row[x + 1];
            if (lo | hi)
               nonblack++;
            hash = fnv1a(hash, lo);
            hash = fnv1a(hash, hi);
         }
      }

      if (!s->nonblack_seen || nonblack < s->nonblack_min)
         s->nonblack_min = nonblack;
      if (!s->nonblack_seen || nonblack > s->nonblack_max)
         s->nonblack_max = nonblack;
      s->nonblack_seen = 1;
      if (nonblack >= cfg.min_nonblack)
         s->frames_with_content++;

      if (s->frame_hash_count < s->frame_hash_cap)
         s->frame_hashes[s->frame_hash_count++] = hash;

      if (cfg.dump_dir[0] &&
          (s->video_calls % (cfg.dump_every ? cfg.dump_every : 1) == 0 ||
           s->video_calls == cfg.frames))
         dump_frame_ppm(cfg.dump_dir, s->video_calls, frame, width, height,
                        pitch);
   }
}

static void RETRO_CALLCONV h_audio_sample(int16_t left, int16_t right)
{
   struct session_stats *s = &g.ses;
   int peak;

   s->audio_sample_calls++;
   s->audio_frames++;
   if (left || right)
      s->audio_nonzero++;
   peak = left < 0 ? -(int)left : (int)left;
   if (peak > s->audio_peak)
      s->audio_peak = peak;
   peak = right < 0 ? -(int)right : (int)right;
   if (peak > s->audio_peak)
      s->audio_peak = peak;
}

static size_t RETRO_CALLCONV h_audio_batch(const int16_t *data,
                                           size_t frames)
{
   struct session_stats *s = &g.ses;
   size_t i;

   s->audio_batch_calls++;
   if (!data)
   {
      if (frames)
         s->audio_null_batches++;
      return frames;
   }
   if (frames > 44100)
      s->audio_oversized_batches++;
   s->audio_frames += frames;
   for (i = 0; i < frames * 2; i++)
   {
      int16_t sample = data[i];
      int peak;
      if (sample)
         s->audio_nonzero++;
      peak = sample < 0 ? -(int)sample : (int)sample;
      if (peak > s->audio_peak)
         s->audio_peak = peak;
   }
   return frames;
}

static void RETRO_CALLCONV h_input_poll(void)
{
   g.ses.poll_calls++;
}

static int16_t RETRO_CALLCONV h_input_state(unsigned port, unsigned device,
                                            unsigned index, unsigned id)
{
   struct session_stats *s = &g.ses;

   s->input_state_calls++;
   if (port != 0)
      return 0;

   switch (device)
   {
      case RETRO_DEVICE_JOYPAD:
         if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
         {
            s->input_mask_queries++;
            if (g_pad_state)
               s->input_pressed_queries++;
            return (int16_t)(g_pad_state & 0xffffu);
         }
         s->input_joypad_queries++;
         if (g_pad_state)
            s->input_pressed_queries++;
         if (g.env.bitmask_supported)
         {
            /* A frontend that advertises bitmasks expects the core to use
             * the mask query.  Answering individual buttons here would hide
             * a core that ignored the negotiation. */
            return 0;
         }
         if (id > 15)
            return 0;
         return (g_pad_state & (1u << id)) ? 1 : 0;

      case RETRO_DEVICE_POINTER:
         s->input_pointer_queries++;
         if (g_multitouch_count > 0)
         {
            /* Two fingers, each on its own index, spread across the screen.
             * The core must read RETRO_DEVICE_ID_POINTER_COUNT and poll every
             * index; pressing only one would leave the second finger unseen. */
            int pressed = g_multitouch_pressed &&
                          (int)index < g_multitouch_count;
            switch (id)
            {
               case RETRO_DEVICE_ID_POINTER_X:
                  return (int16_t)(-16000 + (int)index * 12000);
               case RETRO_DEVICE_ID_POINTER_Y:
                  return (int16_t)(-8000 + (int)index * 8000);
               case RETRO_DEVICE_ID_POINTER_PRESSED:
                  return pressed ? 1 : 0;
               case RETRO_DEVICE_ID_POINTER_COUNT:
                  return (int16_t)g_multitouch_count;
               case RETRO_DEVICE_ID_POINTER_IS_OFFSCREEN:
                  return 0;
               default:
                  return 0;
            }
         }
         switch (id)
         {
            case RETRO_DEVICE_ID_POINTER_X:
               /* Centered, "absolute" coordinates in the -32768..32767 range
                * that the legacy pointer API uses.  A held pressed@X,Y script
                * tap moves the pointer to that canvas position. */
               return (int16_t)pointer_axis_x(g_pointer_axis_x_px);
            case RETRO_DEVICE_ID_POINTER_Y:
               return (int16_t)pointer_axis_y(g_pointer_axis_y_px);
            case RETRO_DEVICE_ID_POINTER_PRESSED:
               return g_pointer_pressed ? 1 : 0;
            case RETRO_DEVICE_ID_POINTER_COUNT:
               return g_pointer_pressed ? 1 : 0;
            case RETRO_DEVICE_ID_POINTER_IS_OFFSCREEN:
               return 0;
            default:
               return 0;
         }

      case RETRO_DEVICE_KEYBOARD:
         s->input_keyboard_queries++;
         if (id <= RETROK_LAST)
            return g_key_down[id] ? 1 : 0;
         return 0;

      default:
         return 0;
   }
}

/* ------------------------------------------------------------------ */
/* dlsym helpers                                                       */
/* ------------------------------------------------------------------ */

static int resolve_required(const char *name, void *target)
{
   void *sym = dlsym(g.lib, name);
   if (!sym)
   {
      check("core_symbol", 0, "missing required symbol %s (%s)", name,
            dlerror());
      return 0;
   }
   memcpy(target, &sym, sizeof(sym));
   return 1;
}

static void resolve_optional(const char *name, void *target)
{
   void *sym = dlsym(g.lib, name);
   if (sym)
      memcpy(target, &sym, sizeof(sym));
}

static int load_core_symbols(void)
{
   int missing = 0;

   missing += !resolve_required("retro_set_environment",
                                &api.set_environment);
   missing += !resolve_required("retro_set_video_refresh",
                                &api.set_video_refresh);
   missing += !resolve_required("retro_set_audio_sample",
                                &api.set_audio_sample);
   missing += !resolve_required("retro_set_audio_sample_batch",
                                &api.set_audio_sample_batch);
   missing += !resolve_required("retro_set_input_poll",
                                &api.set_input_poll);
   missing += !resolve_required("retro_set_input_state",
                                &api.set_input_state);
   missing += !resolve_required("retro_init", &api.init);
   missing += !resolve_required("retro_deinit", &api.deinit);
   missing += !resolve_required("retro_api_version", &api.api_version);
   missing += !resolve_required("retro_get_system_info",
                                &api.get_system_info);
   missing += !resolve_required("retro_get_system_av_info",
                                &api.get_system_av_info);
   missing += !resolve_required("retro_reset", &api.reset);
   missing += !resolve_required("retro_run", &api.run);
   missing += !resolve_required("retro_serialize_size",
                                &api.serialize_size);
   missing += !resolve_required("retro_serialize", &api.serialize);
   missing += !resolve_required("retro_unserialize", &api.unserialize);
   missing += !resolve_required("retro_load_game", &api.load_game);
   missing += !resolve_required("retro_unload_game", &api.unload_game);

   resolve_optional("retro_set_controller_port_device",
                    &api.set_controller_port_device);
   resolve_optional("retro_cheat_reset", &api.cheat_reset);
   resolve_optional("retro_cheat_set", &api.cheat_set);
   resolve_optional("retro_load_game_special", &api.load_game_special);
   resolve_optional("retro_get_region", &api.get_region);
   resolve_optional("retro_get_memory_data", &api.get_memory_data);
   resolve_optional("retro_get_memory_size", &api.get_memory_size);

   {
      static const char *optional_names[] = {
         "retro_set_controller_port_device", "retro_cheat_reset",
         "retro_cheat_set", "retro_load_game_special", "retro_get_region",
         "retro_get_memory_data", "retro_get_memory_size", NULL
      };
      const char *absent[8];
      int absent_count = 0, i;
      for (i = 0; optional_names[i]; i++)
         if (!dlsym(g.lib, optional_names[i]))
            absent[absent_count++] = optional_names[i];
      if (absent_count > 0)
      {
         note("optional libretro symbols absent (%d); RetroArch may still "
              "require some (e.g. retro_get_region):", absent_count);
         for (i = 0; i < absent_count; i++)
            note("  missing optional symbol %s", absent[i]);
      }
   }

   return check("required_symbols", missing == 0,
                "%d required libretro symbol(s) missing", missing);
}

/* ------------------------------------------------------------------ */
/* Session helpers                                                     */
/* ------------------------------------------------------------------ */

static void session_reset(void)
{
   struct session_stats *s = &g.ses;
   size_t cap = (size_t)cfg.frames + 64u;

   free(s->frame_hashes);
   memset(s, 0, sizeof(*s));
   s->nonblack_min = ~0ULL;
   s->frame_hashes = (uint64_t *)calloc(cap, sizeof(uint64_t));
   if (s->frame_hashes)
      s->frame_hash_cap = cap;
   else
      note("out of memory allocating frame hash buffer");

   g_pad_state = 0;
   g_pointer_pressed = 0;
   memset(g_key_down, 0, sizeof(g_key_down));
   g.env.locale_seen[0] = '\0';
   g.env.canvas_seen[0] = '\0';
   g.env.feature_lines = 0;
}

static void session_teardown(void)
{
   free(g.ses.frame_hashes);
   g.ses.frame_hashes = NULL;
   g.ses.frame_hash_cap = 0;
   g.ses.frame_hash_count = 0;
}

static int cmp_u64(const void *a, const void *b)
{
   uint64_t x = *(const uint64_t *)a;
   uint64_t y = *(const uint64_t *)b;
   return (x < y) ? -1 : (x > y);
}

static int count_distinct(uint64_t *values, size_t count)
{
   size_t i;
   int distinct = 1;

   if (count == 0)
      return 0;
   if (count == 1)
      return 1;
   qsort(values, count, sizeof(*values), cmp_u64);
   for (i = 1; i < count; i++)
      if (values[i] != values[i - 1])
         distinct++;
   return distinct;
}

static void press_key(unsigned code, bool down)
{
   if (code > RETROK_LAST)
      return;
   if (!g.env.keyboard_cb)
      return;
   g.env.keyboard_cb(down, code, 0, 0);
   g_key_down[code] = down ? 1 : 0;
   g.ses.keyboard_events++;
}

static void release_all_keys(void)
{
   unsigned code;
   for (code = 0; code <= RETROK_LAST; code++)
      if (g_key_down[code])
         press_key(code, false);
}

/* Maps the CLI corpus key names to the joypad buttons the core binds by
 * default (A=FIRE, X=SOFT_LEFT, B=SOFT_RIGHT, arrows=arrows, Select=0,
 * Start=5).  Keys without a joypad default (digits 1-4/6-9, star, pound) are
 * skipped; corpus scripts for those titles still get the mapped keys, and the
 * headless CLI (which has the complete key set) remains authoritative. */
/* Canvas-pixel tap position -> libretro's centered pointer axis. */
static int pointer_axis_x(int px)
{
   return (int)(((long)px * 65534L) / 240L - 32767L);
}

static int pointer_axis_y(int py)
{
   return (int)(((long)py * 65534L) / 320L - 32767L);
}

static unsigned key_name_to_joypad(const char *name)
{
   if (strcmp(name, "fire") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_A;
   if (strcmp(name, "soft1") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_X;
   if (strcmp(name, "soft2") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_B;
   if (strcmp(name, "left") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
   if (strcmp(name, "right") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
   if (strcmp(name, "up") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_UP;
   if (strcmp(name, "down") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
   if (strcmp(name, "0") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
   if (strcmp(name, "5") == 0)
      return 1u << RETRO_DEVICE_ID_JOYPAD_START;
   return 0u;
}

static int load_key_script(const char *path)
{
   FILE *f;
   char field[96];
   unsigned ignored = 0;
   int c;

   f = fopen(path, "r");
   if (!f)
      return 0;
   g_key_event_count = 0;
   for (;;)
   {
      size_t n = 0;
      char *field_end;
      while ((c = fgetc(f)) != EOF &&
             (c == ' ' || c == '\t' || c == '\r' || c == '\n'))
         ;
      if (c == EOF)
         break;
      do
      {
         if (n + 1 < sizeof(field))
            field[n++] = (char)c;
      } while ((c = fgetc(f)) != EOF && c != ' ' && c != '\t' &&
               c != '\r' && c != '\n');
      field[n] = '\0';
      field_end = field + n;
      if (strncmp(field, "keys:", 5) == 0) /* keys.txt marker line */
         continue;
      /*
       * A field is either "frame:key[,frame:key...]" or a single
       * "frame:pressed@X,Y" pointer tap. A pointer tap carries a comma
       * between its two coordinates, so only split on commas when the
       * field is not a pointer tap.
       */
      /*
       * Find entry boundaries: a comma starts the next entry only when it
       * is followed by a number and a colon ("...,120:fire"). The comma in
       * a pointer tap's coordinates ("pressed@40,50") is followed by a
       * number but no colon, so it stays inside the entry.
       */
      {
         char *entry = field;
         for (;;)
         {
            char *comma = entry;
            char *stop = NULL;
            char *colon;
            unsigned frame;
            while ((comma = strchr(comma, ',')) != NULL)
            {
               char *q = comma + 1;
               while (*q >= '0' && *q <= '9')
                  q++;
               if (*q == ':')
               {
                  stop = comma;
                  break;
               }
               comma++;
            }
            if (stop)
               *stop = '\0';
            colon = strchr(entry, ':');
            if (!colon)
            {
               ignored++;
            }
            else
            {
               *colon = '\0';
               frame = (unsigned)strtoul(entry, NULL, 10);
               if (strncmp(colon + 1, "pressed@", 8) == 0)
               {
                  int px = 0, py = 0;
                  if (sscanf(colon + 1, "pressed@%d,%d", &px, &py) == 2 &&
                      g_key_event_count < MAX_KEY_EVENTS)
                  {
                     struct key_event *ev =
                        &g_key_events[g_key_event_count++];
                     memset(ev, 0, sizeof(*ev));
                     ev->frame = frame;
                     ev->pointer = 1;
                     ev->px = px;
                     ev->py = py;
                  }
                  else
                     ignored++;
               }
               else
               {
                  unsigned joy = key_name_to_joypad(colon + 1);
                  if (joy == 0u)
                     ignored++;
                  else if (g_key_event_count < MAX_KEY_EVENTS)
                  {
                     memset(&g_key_events[g_key_event_count], 0,
                            sizeof(g_key_events[0]));
                     g_key_events[g_key_event_count].frame = frame;
                     g_key_events[g_key_event_count].joy = joy;
                     g_key_event_count++;
                  }
               }
            }
            if (!stop)
               break;
            entry = stop + 1;
         }
      }
   }
   fclose(f);
   if (ignored > 0)
      note("key script: %d entr(ies) use keys without a default joypad "
           "binding and were skipped", (int)ignored);
   return g_key_event_count > 0;
}

/* Input schedule used by --input-check.  The state is applied before each
 * retro_run() so the core polls it from inside the run like RetroArch does. */
static void input_apply(unsigned frame, unsigned total)
{
   static const unsigned joy_ids[] = {
      RETRO_DEVICE_ID_JOYPAD_B,     RETRO_DEVICE_ID_JOYPAD_UP,
      RETRO_DEVICE_ID_JOYPAD_DOWN,  RETRO_DEVICE_ID_JOYPAD_LEFT,
      RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_A,
      RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_SELECT
   };
   static const unsigned key_codes[] = {
      RETROK_RETURN, RETROK_ESCAPE, RETROK_LEFT, RETROK_RIGHT,
      RETROK_UP,     RETROK_DOWN,   RETROK_0,    RETROK_1,
      RETROK_2,      RETROK_9
   };
   unsigned start, k, slot;

   if (g_key_event_count > 0)
   {
      unsigned bits = 0u;
      int i;
      int tap = 0;
      for (i = 0; i < g_key_event_count; i++)
      {
         if (frame < g_key_events[i].frame ||
             frame >= g_key_events[i].frame + KEY_EVENT_HOLD_FRAMES)
            continue;
         if (g_key_events[i].pointer)
         {
            tap = 1;
            g_pointer_axis_x_px = g_key_events[i].px;
            g_pointer_axis_y_px = g_key_events[i].py;
         }
         else
            bits |= g_key_events[i].joy;
      }
      if (bits != 0u)
         g.ses.pressed_frames++;
      g_pad_state = bits;
      g_pointer_pressed = tap;
      return;
   }

   if (cfg.multitouch_check)
   {
      /* Hold two fingers for a few frames so the listener sees press events,
       * then release both so the runtime also exercises the up path. */
      g_multitouch_count = 2;
      g_multitouch_pressed = (frame >= 20u && frame < 60u) ? 1 : 0;
      g_pad_state = 0;
      g_pointer_pressed = 0;
      return;
   }

   if (!cfg.input_check)
      return;

   /* --expect-keychars asks for a sparse, easy-to-count schedule: one press
    * of each of the eight bound buttons, two frames on and six off.  The
    * bitmask path and the per-button fallback path drive the same schedule,
    * so the KEYCHAR line count proves "exactly once" in both. */
   if (cfg.expect_keychars > 0)
   {
      unsigned step;
      if (frame < 20)
      {
         g_pad_state = 0;
         g_pointer_pressed = 0;
         return;
      }
      step = frame - 20;
      slot = step / 8;
      if (slot < 8 && (step % 8) < 2)
      {
         g_pad_state = 1u << joy_ids[slot];
         g.ses.pressed_frames++;
      }
      else
         g_pad_state = 0;
      g_pointer_pressed = 0;
      return;
   }
   start = total > 8 ? total / 4 : 0;
   if (frame < start)
      return;
   k = frame - start;
   if (k >= 60)
   {
      g_pad_state = 0;
      g_pointer_pressed = 0;
      return;
   }

   slot = k / 3;
   if (slot < 8)
   {
      g_pad_state = 1u << joy_ids[slot];
      g.ses.pressed_frames++;
   }
   else
      g_pad_state = 0;

   g_pointer_pressed = (k >= 24 && k < 30) ? 1 : 0;

   if (k < 20)
   {
      unsigned index = k / 2;
      press_key(key_codes[index], (k % 2) == 0);
   }
}

/* Pause between retro_run() calls.  A real libretro frontend calls retro_run
 * once per display frame; nano_j2me's J2ME VM runs on a helper thread, so an
 * unpaced tight loop mostly measures how fast the main thread can spin.
 * --pace-us 0 keeps the old maximally tight behaviour. */
static void sleep_us(unsigned usec)
{
   struct timespec req, rem;

   if (!usec)
      return;
   req.tv_sec = (time_t)(usec / 1000000u);
   req.tv_nsec = (long)(usec % 1000000u) * 1000L;
   while (nanosleep(&req, &rem) == -1 && errno == EINTR)
      req = rem;
}

static void run_frames(unsigned count)
{
   unsigned i;

   for (i = 0; i < count; i++)
   {
      unsigned long long audio_mark;
      input_apply(i, count);
      if (cfg.pace_us)
         sleep_us(cfg.pace_us);
      audio_mark = g.ses.audio_batch_calls + g.ses.audio_sample_calls;
      g.in_retro_run = 1;
      api.run();
      g.in_retro_run = 0;
      g.ses.runs++;
      if (g.ses.audio_batch_calls + g.ses.audio_sample_calls == audio_mark)
         g.ses.runs_without_audio++;
   }

   g_pad_state = 0;
   g_pointer_pressed = 0;
   release_all_keys();
}

/* ------------------------------------------------------------------ */
/* Checks                                                              */
/* ------------------------------------------------------------------ */

static void print_env_summary(void)
{
   note("env summary: pixel_format_set=%d(%d) rotation=%d(%u) keyboard_cb=%d "
        "input_descriptors=%d support_no_game=%d perf_level=%d "
        "core_options_v2=%d variable_queries=%llu hits=%llu misses=%llu "
        "set_geometry=%d set_av_info=%d shutdown=%d log_lines=%d",
        g.env.pixel_format_set, (int)g.env.pixel_format,
        g.env.rotation_set, g.env.rotation, g.env.keyboard_cb_set,
        g.env.input_descriptor_count, g.env.support_no_game_set,
        g.env.performance_level_set, g.env.core_options_v2_calls,
        g.env.get_variable_queries, g.env.get_variable_hits,
        g.env.get_variable_misses, g.env.set_geometry_calls,
        g.env.set_av_info_calls, g.env.shutdown_requested, g.env.log_lines);

   if (g.env.missing_key_count > 0)
   {
      int i;
      printf("[info] core queried undefined options:");
      for (i = 0; i < g.env.missing_key_count; i++)
         printf(" %s", g.env.missing_keys[i]);
      printf("%s\n", g.env.missing_key_count == MAX_MISSING_KEYS ? " ..." : "");
   }
}

static void check_after_load(int cycle)
{
   struct retro_system_av_info av;
   const struct retro_game_geometry *geom;
   unsigned want_w = cfg.screen_expect_w ? cfg.screen_expect_w : 240u;
   unsigned want_h = cfg.screen_expect_h ? cfg.screen_expect_h : 320u;
   unsigned rot_w = want_h, rot_h = want_w;
   int portrait, rotated_ok, base_ok;
   int rot_swaps = cfg.rotation_expect_set &&
                   (cfg.rotation_expect_code == 1 ||
                    cfg.rotation_expect_code == 3);

   memset(&av, 0, sizeof(av));
   api.get_system_av_info(&av);
   check("av_info_load_lifecycle", g.env.set_av_info_outside_run == 0,
         "cycle=%d SET_SYSTEM_AV_INFO outside retro_run=%d (initial A/V "
         "must use retro_get_system_av_info)",
         cycle, g.env.set_av_info_outside_run);

   g.expected_width = av.geometry.base_width;
   g.expected_height = av.geometry.base_height;
   g.have_geometry = (g.expected_width > 0 && g.expected_height > 0);

   printf("[info] av_info: base=%ux%u max=%ux%u fps=%.6f sample_rate=%.3f "
          "aspect_ratio=%.6f\n",
          av.geometry.base_width, av.geometry.base_height,
          av.geometry.max_width, av.geometry.max_height,
          av.timing.fps, av.timing.sample_rate, av.geometry.aspect_ratio);

   portrait = (av.geometry.base_width == want_w &&
               av.geometry.base_height == want_h);
   rotated_ok = rot_swaps &&
                av.geometry.base_width == rot_w &&
                av.geometry.base_height == rot_h;
   base_ok = portrait || rotated_ok;

   check(cfg.screen_expect_w ? "av_screen_option_geometry"
                             : "av_base_geometry_240x320",
         base_ok,
         "base=%ux%u expected %ux%u (rotated %ux%u accepted when the core "
         "rotates internally for --rotation 90/270)",
         av.geometry.base_width, av.geometry.base_height, want_w, want_h,
         rot_w, rot_h);

   check("av_max_geometry_at_least_base",
         av.geometry.max_width >= av.geometry.base_width &&
            av.geometry.max_height >= av.geometry.base_height,
         "max=%ux%u base=%ux%u", av.geometry.max_width,
         av.geometry.max_height, av.geometry.base_width,
         av.geometry.base_height);

   check("av_fps_positive", av.timing.fps > 0.0, "fps=%.6f",
         av.timing.fps);
   if (av.timing.fps > 0.0 && (av.timing.fps < 59.0 || av.timing.fps > 61.0))
      note("av_info fps=%.3f is not ~60.0, which the nano_j2me core is "
           "designed to report", av.timing.fps);

   check("av_sample_rate_44100", av.timing.sample_rate == 44100.0,
         "sample_rate=%.3f expected 44100", av.timing.sample_rate);

   check("env_pixel_format_rgb565",
         g.env.pixel_format_set &&
            g.env.pixel_format == RETRO_PIXEL_FORMAT_RGB565,
         "SET_PIXEL_FORMAT called=%d value=%d (RGB565=%d)",
         g.env.pixel_format_set, (int)g.env.pixel_format,
         (int)RETRO_PIXEL_FORMAT_RGB565);

   if (g.env.set_geometry_calls || g.env.set_av_info_calls)
   {
      geom = &g.env.geometry_override;
      note("core adjusted geometry at runtime: set_geometry=%d set_av_info=%d "
           "last=%ux%u",
           g.env.set_geometry_calls, g.env.set_av_info_calls,
           geom->base_width, geom->base_height);
      g.expected_width = av.geometry.base_width;
      g.expected_height = av.geometry.base_height;
      g.have_geometry = (g.expected_width > 0 && g.expected_height > 0);
   }

   if (g.env.rotation_set)
      check("env_rotation_valid", g.env.rotation <= 3,
            "SET_ROTATION value=%u (must be 0..3)", g.env.rotation);

   if (cfg.rotation_expect_set)
   {
      if (cfg.rotation_expect_code == 0)
      {
         if (g.env.rotation_set)
            check("env_set_rotation_value", g.env.rotation == 0,
                  "SET_ROTATION value=%u expected 0", g.env.rotation);
         else
            note("--rotation 0: core did not call SET_ROTATION (acceptable; "
                 "no rotation requested)");
      }
      else if (!g.env.rotation_set && cfg.rotation_expect_code == 2 && portrait)
      {
         /* Internal half-turns preserve dimensions; geometry cannot prove
          * pixel orientation, but they do not require SET_ROTATION. */
         note("--rotation 180: internal rotation accepted with 240x320 "
              "geometry; pixel orientation is not checked");
      }
      else if (!g.env.rotation_set &&
               av.geometry.base_width == rot_w &&
               av.geometry.base_height == rot_h)
      {
         /* Some cores implement --rotation by swapping the reported output
          * geometry themselves instead of asking the frontend to rotate.  That
          * is a legitimate alternative to SET_ROTATION, so accept it. */
         note("--rotation %u: core did not call SET_ROTATION but reports "
              "rotated %ux%u geometry (internal rotation accepted)",
              cfg.rotation_expect_code * 90u, rot_w, rot_h);
      }
      else
      {
         check("env_set_rotation_called", g.env.rotation_set,
               "expected SET_ROTATION(%u) for %u degrees",
               cfg.rotation_expect_code, cfg.rotation_expect_code * 90u);
         if (g.env.rotation_set)
            check("env_set_rotation_value",
                  g.env.rotation == cfg.rotation_expect_code,
                  "SET_ROTATION value=%u expected %u (%u degrees)",
                  g.env.rotation, cfg.rotation_expect_code,
                  cfg.rotation_expect_code * 90u);
      }
   }

   if (cycle == 1)
      print_env_summary();
}

static void check_session(int cycle)
{
   struct session_stats *s = &g.ses;
   unsigned long long total_pixels =
      (unsigned long long)g.expected_width * g.expected_height;

   printf("[info] session %d: runs=%llu video_calls=%llu\n", cycle, s->runs,
          s->video_calls);

   check("video_one_frame_per_run", s->runs == s->video_calls,
         "runs=%llu video_calls=%llu (exactly one non-NULL presentation per "
         "retro_run expected)",
         s->runs, s->video_calls);

   check("video_frame_nonnull", s->video_null == 0,
         "%llu NULL frame callback(s)", s->video_null);

   check("video_pitch_width_times_2", s->video_pitch_bad == 0,
         "%llu frame(s) with pitch != width*2 for RGB565", s->video_pitch_bad);

   if (s->video_calls > 0 && g.have_geometry)
      check("video_frame_geometry", s->video_geometry_bad == 0,
            "%llu frame(s) did not match av_info %ux%u",
            s->video_geometry_bad, g.expected_width, g.expected_height);

   if (s->runs > 0 && s->video_calls > 0)
   {
      int distinct = count_distinct(s->frame_hashes, s->frame_hash_count);

      note("content: non-black pixels per frame in [%llu, %llu] of %llu; "
           "frames_with_content=%llu/%llu; distinct_frame_hashes=%d/%zu",
           s->nonblack_min == ~0ULL ? 0ULL : s->nonblack_min,
           s->nonblack_max, total_pixels, s->frames_with_content, s->runs,
           distinct, s->frame_hash_count);
       if (s->frame_hash_count)
          note("last sampled frame hash=%016llx",
               (unsigned long long)s->frame_hashes[s->frame_hash_count - 1]);

      if (cfg.visual_required)
      {
         check("visual_nonblack", s->nonblack_max >= cfg.min_nonblack,
               "max non-black pixels=%llu (threshold %u, frame is %llu px)",
               s->nonblack_max, cfg.min_nonblack, total_pixels);
         if (cfg.static_ok)
            skip_check("visual_animation", "static frames accepted "
                                           "(--static-ok)");
         else
            check("visual_animation", distinct >= 2,
                  "distinct sampled frame hashes=%d (need >=2 for animated "
                  "content)",
                  distinct);
      }
      else
         note("visual content checks not enforced; pass --visual-required "
              "(and --static-ok to allow static frames)");
   }
   else if (cfg.visual_required)
      skip_check("visual_checks", "no frames were run (frames=%u, runs=%llu)",
                 cfg.frames, s->runs);

   printf("[info] audio: batch_calls=%llu sample_calls=%llu frames=%llu "
          "nonzero_samples=%llu peak=%d\n",
          s->audio_batch_calls, s->audio_sample_calls, s->audio_frames,
          s->audio_nonzero, s->audio_peak);
   {
      unsigned long long expected_frames = s->runs * 735ULL;
      if (s->runs > 0)
         note("audio frame budget: %llu emitted for %llu runs (expected ~%llu "
              "at 44100 Hz / 60 fps; not asserted because the API allows "
              "variable batch sizes)",
              s->audio_frames, s->runs, expected_frames);
      if (s->runs_without_audio > 0)
         note("%llu retro_run() call(s) emitted no audio (allowed: audio may "
              "be silence)",
              s->runs_without_audio);
   }

   if (cfg.audio_required)
   {
      check("audio_callback_called",
            s->audio_batch_calls + s->audio_sample_calls > 0,
            "batch_calls=%llu sample_calls=%llu", s->audio_batch_calls,
            s->audio_sample_calls);
      check("audio_has_nonzero_samples", s->audio_nonzero > 0,
            "nonzero_samples=%llu peak=%d (audiodemo plays a 200000-byte WAV "
            "during MIDlet start)",
            s->audio_nonzero, s->audio_peak);
   }

   if (cfg.input_check)
   {
      printf("[info] input: input_state_calls=%llu joypad_queries=%llu "
             "mask_queries=%llu pressed_queries=%llu pointer_queries=%llu "
             "keyboard_queries=%llu keyboard_events=%llu pressed_frames=%llu "
             "poll_calls=%llu\n",
             s->input_state_calls, s->input_joypad_queries,
             s->input_mask_queries, s->input_pressed_queries,
             s->input_pointer_queries, s->input_keyboard_queries,
             s->keyboard_events, s->pressed_frames, s->poll_calls);
      check("input_pressed_state_polled", s->input_pressed_queries > 0,
            "the core must poll retro_input_state while a button is held "
            "(pressed_queries=%llu)",
            s->input_pressed_queries);
      if (cfg.input_bitmask)
      {
         check("input_bitmask_negotiated", g.env.bitmask_calls > 0,
               "core never asked GET_INPUT_BITMASKS (calls=%llu)",
               g.env.bitmask_calls);
         check("input_bitmask_mask_query_used", s->input_mask_queries > 0,
               "frontend enabled bitmasks but the core sent no "
               "RETRO_DEVICE_ID_JOYPAD_MASK query (mask_queries=%llu)",
               s->input_mask_queries);
         check("input_bitmask_no_per_button_polling",
               s->input_joypad_queries == 0,
               "frontend enabled bitmasks but the core still polled %llu "
               "individual button(s)",
               s->input_joypad_queries);
      }
      else
      {
         check("input_bitmask_fallback_per_button",
               s->input_joypad_queries > 0 && s->input_mask_queries == 0,
               "frontend rejected bitmasks; core must fall back to per-button "
               "polls (joypad=%llu mask=%llu)",
               s->input_joypad_queries, s->input_mask_queries);
      }
      check("input_keyboard_callback_registered",
            g.env.keyboard_cb_set &&
               (s->keyboard_events > 0 || cfg.expect_keychars > 0),
            "SET_KEYBOARD_CALLBACK registered=%d keyboard_events=%llu",
            g.env.keyboard_cb_set, s->keyboard_events);
      if (g.env.input_descriptor_count == 0)
         note("core did not register input descriptors (cosmetic only)");
   }

   if (cfg.multitouch_check)
      check_multitouch_input();

   if (cfg.expect_keychars > 0)
      check("keychar_exactly_once",
            g.env.keychar_lines == (unsigned long long)cfg.expect_keychars,
            "fixture printed %llu KEYCHAR line(s), expected exactly %d "
            "(duplicate delivery would exceed it, dropped input would fall "
            "short)",
            g.env.keychar_lines, cfg.expect_keychars);

   if (cfg.sensor_check)
      check("sensors_enabled_sampled_and_released",
            g.env.sensor_enabled == 7 && g.env.sensor_reads == 127 && g.env.sensor_disabled == 7,
            "enabled=%u reads=%u disabled=%u",
            g.env.sensor_enabled, g.env.sensor_reads, g.env.sensor_disabled);

   if (cfg.rumble_check)
   {
      printf("[info] rumble: interface_calls=%llu calls=%llu nonzero=%llu "
             "stops=%llu max_strength=%u effects=0x%x\n",
             g.env.rumble_interface_calls, g.env.rumble_calls,
             g.env.rumble_nonzero, g.env.rumble_stops,
             g.env.rumble_max_strength, g.env.rumble_effect_mask);
      check("rumble_interface_negotiated",
            g.env.rumble_interface_calls > 0 && g.env.rumble_cb != NULL,
            "core did not ask GET_RUMBLE_INTERFACE or ignored the table "
            "(calls=%llu cb=%s)",
            g.env.rumble_interface_calls,
            g.env.rumble_cb ? "set" : "null");
      unsigned effect = cfg.strong_only ? RETRO_RUMBLE_STRONG : RETRO_RUMBLE_WEAK;
      check("rumble_selected_motor", g.env.rumble_effect_mask == (1u << effect),
            "effects seen=0x%x expected only bit %u", g.env.rumble_effect_mask, effect);
      check("rumble_nonzero_sent", g.env.rumble_nonzero > 0,
            "no nonzero rumble strength reached set_rumble_state()");
      check("rumble_full_strength", g.env.rumble_max_strength == 0xffffu,
            "max strength=%u expected 0xffff (weak motor at full scale)",
            g.env.rumble_max_strength);
      check("rumble_stop_sent", g.env.rumble_stops > 0,
            "no zero-strength call reached set_rumble_state()");
   }

   /* With no frontend rumble interface the core must stay silent: a missing
    * motor is normal, not an error, and must never spam the log. */
   check("rumble_absent_is_silent", g.env.rumble_error_lines == 0,
         "%llu warning/error log line(s) mention rumble",
         g.env.rumble_error_lines);

   if (cfg.expect_locale[0])
      check("locale_property", strcmp(g.env.locale_seen, cfg.expect_locale) == 0,
            "fixture saw microedition.locale='%s', expected '%s'",
            g.env.locale_seen, cfg.expect_locale);

   if (cfg.expect_canvas[0])
      check("canvas_size", strcmp(g.env.canvas_seen, cfg.expect_canvas) == 0,
            "fixture saw Canvas %s, expected %s", g.env.canvas_seen,
            cfg.expect_canvas);
}

/* Re-sign a deliberately edited nano_j2me envelope, so a font-identity
 * mismatch is tested independently of ordinary checksum corruption. */
static void state_resign(unsigned char *blob, size_t len)
{
   uint32_t crc = 0xffffffffu;
   size_t i;
   unsigned bit;
   for (i = 0; i < len; i++) {
      if (i >= 12 && i < 16) continue;
      crc ^= blob[i];
      for (bit = 0; bit < 8; bit++)
         crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0);
   }
   crc = ~crc;
   for (bit = 0; bit < 4; bit++) blob[12 + bit] = (unsigned char)(crc >> (8 * bit));
}

static void check_serialize_roundtrip(size_t size_at_load)
{
   size_t size;
   unsigned char *buffer;
   int ok;

   size = api.serialize_size();
   if (g.env.shutdown_requested) {
      /* notifyDestroyed() has already ended this VM; it has no running frame
       * boundary to save. Advertising the format still remains valid. */
      unsigned char byte = 0xA5;
      check("serialize_stopped_refused", !api.serialize(&byte, 1),
            "an exited MIDlet must safely refuse serialization");
      return;
   }
   check("serialize_size_stable", size == size_at_load,
         "size at load=%zu after frames=%zu", size_at_load, size);
   if (size == 0)
   {
      check("serialize_size_stable", 0,
            "serialize_size() dropped from %zu to 0", size_at_load);
      return;
   }
   printf("[info] serialize roundtrip with %zu bytes\n", size);
   buffer = (unsigned char *)malloc(size);
   if (!buffer)
   {
      check("serialize_roundtrip", 0, "out of memory (%zu bytes)", size);
      return;
   }
   buffer[0] = 0xA5;
   check("serialize_small_buffer_refused", !api.serialize(buffer, 1) &&
         buffer[0] == 0xA5, "undersized output must be refused without writing");
   check("serialize_null_refused", !api.serialize(NULL, size),
         "NULL output must be refused");
   check("unserialize_null_refused", !api.unserialize(NULL, size),
         "NULL input must be refused");
   ok = api.serialize(buffer, size);
   /* audiodemo calls notifyDestroyed() during startApp. It can exit between
    * the last video tick and this save request. The frontend receives the
    * shutdown notification only on its next tick. */
   if (!ok && cfg.audio_required)
   {
      run_frames(1);
      if (g.env.shutdown_requested)
      {
         check("serialize_stopped_refused", !api.serialize(buffer, size),
               "an exited MIDlet must refuse a full-sized save request");
         free(buffer);
         return;
      }
   }
   check("serialize_writes_state", ok, "retro_serialize(%zu) returned %d",
         size, ok);
   if (ok)
   {
      /* Change emulated state before restoring the snapshot. */
      run_frames(2);
      ok = api.unserialize(buffer, size);
      check("unserialize_restores_state", ok,
            "retro_unserialize(%zu) returned %d", size, ok);
      if (ok)
      {
         run_frames(1);
         /* A damaged blob has to be refused, and the session has to survive
          * the refusal: the current game must remain active, and this
          * mock frontend keeps calling it like RetroArch would. */
         /* Corrupt the version field inside the blob header.  The tail of
          * the buffer is padding (serialize_size is an upper bound), so
          * flipping the last byte would not be observed by the loader. */
         buffer[4] ^= 0xFF;
         ok = api.unserialize(buffer, size);
         check("unserialize_rejects_version", !ok,
               "corrupted version must be rejected (returned %d)", ok);
          buffer[4] ^= 0xFF;
          buffer[64] ^= 0xFF;
          ok = api.unserialize(buffer, size);
          check("unserialize_rejects_payload", !ok,
                "corrupted payload must be rejected (returned %d)", ok);
          buffer[64] ^= 0xFF;
          {
              uint32_t total = (uint32_t)buffer[8] | ((uint32_t)buffer[9] << 8) |
                               ((uint32_t)buffer[10] << 16) | ((uint32_t)buffer[11] << 24);
              check("serialize_used_length", total >= 64 && total <= size,
                    "state envelope uses %u out of %zu bytes", (unsigned)total, size);
              if (total >= 64 && total <= size) {
                 check("unserialize_rejects_short_envelope", !api.unserialize(buffer, total - 1),
                       "missing the last payload byte must fail even with an intact header");
                 buffer[60] ^= 1;
                 state_resign(buffer, total);
                 check("unserialize_rejects_other_font", !api.unserialize(buffer, size),
                       "valid-checksum state with different font identity must be refused");
                 buffer[60] ^= 1;
                 /* Use a clock far from the live session. The next frame
                  * must advance this value, not reset it to host uptime. */
                 memset(buffer + 48, 0, 8);
                 buffer[50] = 1;
                 state_resign(buffer, total);
                 check("unserialize_accepts_resigned_state", api.unserialize(buffer, total),
                       "restoring original font identity and checksum must succeed");
              }
           }
           check("unserialize_rejects_truncation", !api.unserialize(buffer, 64),
                "truncated payload must be rejected");
          run_frames(4);
          check("unserialize_refusal_keeps_running", !g.env.shutdown_requested,
                "the session must remain active after refused states");
          check("serialize_after_refused_restore", api.serialize(buffer, size),
                "the live VM must remain saveable after refused states");
          check("restore_clock_survives_run", buffer[50] == 1 && buffer[51] == 0,
                "the restored virtual frame counter must survive subsequent runs");
          api.reset();
          run_frames(4);
          check("unserialize_after_reset", api.unserialize(buffer, size),
                "same-content state must load into a fresh VM after reset");
          run_frames(4);
          check("serialize_size_after_restore", api.serialize_size() == size,
                "serialization upper bound must remain stable after restore");
         run_frames(1);
      }
   }
   free(buffer);
}

/* libretro cheat search needs a flat read/write window: SYSTEM_RAM must be
 * exposed as a stable, non-empty pointer so a frontend can scan and patch it.
 * The JVM heap is a single non-moving arena, so the pointer is stable for the
 * VM's lifetime; this checks the contract without writing to it. */
static void check_memory_window(void)
{
   void *data = api.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   size_t size = api.get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
   void *data2;

   check("memory_data_system_ram", data != NULL,
         "retro_get_memory_data(SYSTEM_RAM) returned NULL");
   check("memory_size_system_ram",
         size >= 8u * 1024u * 1024u && size <= 512u * 1024u * 1024u,
         "retro_get_memory_size(SYSTEM_RAM)=%zu outside the expected range",
         size);
   check("memory_unknown_id_null",
         api.get_memory_data(RETRO_MEMORY_VIDEO_RAM) == NULL,
         "unknown memory id must not be exposed");
   check("memory_size_unknown_zero",
         api.get_memory_size(RETRO_MEMORY_VIDEO_RAM) == 0,
         "unknown memory id must report size 0");
   if (data != NULL)
   {
      volatile unsigned char first = ((const unsigned char *)data)[0];
      check("memory_window_readable", 1, "first byte=%u", (unsigned)first);
   }
   check("memory_maps_published", g.env.memory_maps_calls > 0,
         "the core must publish a memory map for cheat search");
   check("memory_maps_single_system_ram", g.env.memory_maps_descriptors == 1u,
         "exactly one SYSTEM_RAM descriptor expected, got %u",
         g.env.memory_maps_descriptors);
   check("memory_maps_descriptor",
         g.env.memory_maps_ptr == data && g.env.memory_maps_len == size &&
            (g.env.memory_maps_flags & RETRO_MEMDESC_SYSTEM_RAM) != 0u,
         "descriptor must match the SYSTEM_RAM window and flag SYSTEM_RAM");
   run_frames(1);
   data2 = api.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   check("memory_data_stable", data2 == data,
         "the arena pointer must not move across frames");
   check("memory_size_stable", api.get_memory_size(RETRO_MEMORY_SYSTEM_RAM) == size,
         "the arena size must not change across frames");
}

/* After a state restore the VM (and its arena) may have been replaced; the
 * frontend's cached memory map must be refreshed to the new arena. */
/* --cheat-check: retro_cheat_set() must patch the SYSTEM_RAM window and
 * re-apply the written bytes at the start of every frame (a game overwriting
 * the value must not defeat an enabled cheat), while a disabled or malformed
 * code must leave the window alone.  The patch targets the reserved-but-unused
 * tail of the arena so no live object can be damaged. */
static void check_cheat(void)
{
   void *data = api.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   size_t size = api.get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
   unsigned char *ram = (unsigned char *)data;
   size_t offset;
   char code[64];

   if (!api.cheat_set || !api.cheat_reset || ram == NULL || size < 64u)
   {
      check("cheat_api_available", 0,
            "retro_cheat_set/reset missing or SYSTEM_RAM unavailable");
      return;
   }
   check("cheat_api_available", 1, "retro_cheat_set/reset exported");

   offset = size - 32u;
   ram[offset] = 0x00;
   snprintf(code, sizeof(code), "%zx:A5", offset);
   api.cheat_set(0, true, code);
   run_frames(1);
   check("cheat_applied", ram[offset] == 0xA5,
         "arena[0x%zx]=0x%02x after cheat code A5, expected 0xA5",
         offset, (unsigned)ram[offset]);

   ram[offset] = 0x00; /* simulate the game overwriting the value */
   run_frames(1);
   check("cheat_reapplied", ram[offset] == 0xA5,
         "enabled cheat must be re-applied every frame; arena[0x%zx]=0x%02x",
         offset, (unsigned)ram[offset]);

   api.cheat_set(0, false, NULL); /* disabled: no more writes */
   ram[offset] = 0x11;
   run_frames(1);
   check("cheat_disabled", ram[offset] == 0x11,
         "disabled cheat must not overwrite; arena[0x%zx]=0x%02x",
         offset, (unsigned)ram[offset]);

   api.cheat_set(0, true, "not-a-cheat"); /* malformed: ignored */
   run_frames(1);
   check("cheat_rejects_garbage", ram[offset] == 0x11,
         "malformed code must not patch; arena[0x%zx]=0x%02x", offset,
         (unsigned)ram[offset]);

   api.cheat_reset();
   ram[offset] = 0x22;
   run_frames(1);
   check("cheat_reset_clears", ram[offset] == 0x22,
         "retro_cheat_reset() must stop writes; arena[0x%zx]=0x%02x", offset,
         (unsigned)ram[offset]);
}

static void check_memory_map_after_restore(void)
{
   void *data = api.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   size_t size = api.get_memory_size(RETRO_MEMORY_SYSTEM_RAM);

   check("memory_maps_after_restore",
         data != NULL && g.env.memory_maps_ptr == data &&
            g.env.memory_maps_len == size &&
            (g.env.memory_maps_flags & RETRO_MEMDESC_SYSTEM_RAM) != 0u,
         "memory map must be republished after a state restore");
}

/* --multitouch-check: the fixture prints one MPT line per changed pointer and
 * one CANVAS line per MIDP pointer event.  Both finger ids must appear in the
 * listener, while the Canvas pointer must still belong to exactly one of them. */
static void check_multitouch_input(void)
{
   check("multitouch_listener_both_fingers",
         g.env.mpt_finger0_lines > 0 && g.env.mpt_finger1_lines > 0,
         "fixture saw MPT id=0 lines=%llu, MPT id=1 lines=%llu "
         "(the core must poll every pointer index, not only index 0)",
         g.env.mpt_finger0_lines, g.env.mpt_finger1_lines);
   check("multitouch_canvas_single_owner",
         g.env.canvas_down_lines == 1,
         "CANVAS down lines=%llu expected exactly 1: the MIDP Canvas pointer "
         "belongs to the first finger only",
         g.env.canvas_down_lines);
}

/* Monotonic milliseconds for the --serialize-timing report. */
static double mono_ms(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

/* Sorts in place; returns the median. */
static double median_of(double *values, unsigned count)
{
   unsigned i, j;
   for (i = 0; i + 1 < count; i++)
      for (j = i + 1; j < count; j++)
         if (values[j] < values[i])
         {
            double tmp = values[i];
            values[i] = values[j];
            values[j] = tmp;
         }
   return values[count / 2u];
}

/* Measures the per-stored-frame cost a frontend pays for rewind/runahead: one
 * serialize plus one unserialize of the live state.  Informational only; the
 * buffer is the same allocation a frontend would keep. */
static void measure_state_cost(size_t size, unsigned runs)
{
   unsigned char *buffer;
   double save_ms[32];
   double load_ms[32];
   unsigned i;

   buffer = (unsigned char *)malloc(size);
   if (!buffer)
   {
      note("serialize timing skipped: cannot allocate %zu bytes", size);
      return;
   }
   for (i = 0; i < runs; i++)
   {
      double t0, t1, t2;
      /* Drive one frame first: a frontend snapshots a *live* VM right after
       * retro_run() returns, and measuring after the harness stops calling
       * retro_run would include the handshake wait for a frame boundary.
       * run_frames(1) keeps the session counters consistent (one run, one
       * presentation) so the regular checks still hold. */
      run_frames(1u);
      t0 = mono_ms();
      if (!api.serialize(buffer, size))
      {
         note("serialize timing aborted: retro_serialize failed");
         free(buffer);
         return;
      }
      t1 = mono_ms();
      if (!api.unserialize(buffer, size))
      {
         note("serialize timing aborted: retro_unserialize failed");
         free(buffer);
         return;
      }
      t2 = mono_ms();
      save_ms[i] = t1 - t0;
      load_ms[i] = t2 - t1;
   }
   {
      double save_med = median_of(save_ms, runs);
      double load_med = median_of(load_ms, runs);
      printf("[timing] state size=%zu bytes save min=%.2f ms median=%.2f ms "
             "load min=%.2f ms median=%.2f ms (runs=%u)\n",
             size, save_ms[0], save_med, load_ms[0], load_med, runs);
   }
   note("frontend rewind/runahead spends this cost per stored frame");
   free(buffer);
}

/* Runs load -> frames -> (serialize roundtrip) -> unload -> checks.
 * Returns 1 on success, 0 when load_game() failed (game was not loaded). */
static int run_game_cycle(int cycle)
{
   struct retro_game_info game;
   struct session_stats *s = &g.ses;
   size_t serialize_size;
   int loaded;

   session_reset();

   memset(&game, 0, sizeof(game));
   game.path = g.jar_abs;

   printf("\n[info] === cycle %d: retro_load_game(%s) ===\n", cycle,
          g.jar_abs);
   loaded = api.load_game(&game);
   check("load_game", loaded,
         "cycle=%d path=%s (need_fullpath; core reads the file itself)",
         cycle, g.jar_abs);
   if (!loaded)
      return 0;

   if (api.set_controller_port_device)
      api.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);

   check_after_load(cycle);
   check_memory_window();

   serialize_size = api.serialize_size();
   s->serialize_size_at_load = serialize_size;
   note("serialize_size=%zu (%s)", serialize_size,
        serialize_size ? "save states supported"
                       : "save states unsupported");

   run_frames(cfg.frames);

   if (serialize_size == 0)
   {
      unsigned char buffer[64];
      int ok;
      memset(buffer, 0xAA, sizeof(buffer));
      ok = api.serialize(buffer, sizeof(buffer));
      check("serialize_unsupported_returns_false", !ok,
            "serialize_size()==0 but retro_serialize() returned %d", ok);
   }
   else
   {
      /* The roundtrip runs in every mode: a core that advertises save states
       * has to save and restore them whether or not this is a --cycle run. */
      check_serialize_roundtrip(serialize_size);
      /* A restore may replace the VM, so the published memory map has to be
       * republished for the new arena. */
      check_memory_map_after_restore();
      if (cfg.serialize_timing > 0)
         measure_state_cost(serialize_size, cfg.serialize_timing);
   }

   if (cfg.cheat_check)
      check_cheat();

   api.unload_game();
   check_session(cycle);

   g.total_runs += s->runs;
   g.total_video_calls += s->video_calls;
   g.total_audio_frames += s->audio_frames;
   g.total_audio_nonzero += s->audio_nonzero;
   return 1;
}

static void run_load_fail_check(void)
{
   struct retro_game_info game;
   int loaded;

   memset(&game, 0, sizeof(game));
   game.path = g.jar_abs;

   printf("\n[info] === expect-load-fail: retro_load_game(%s) ===\n",
          g.jar_abs);
   loaded = api.load_game(&game);
   check("load_game_rejects_invalid_input", !loaded,
         "retro_load_game() returned %d for a non-JAR file (expected false)",
         loaded);
   if (loaded)
      api.unload_game();
}

/* ------------------------------------------------------------------ */
/* Command line                                                        */
/* ------------------------------------------------------------------ */

static void usage(FILE *out, const char *argv0)
{
   fprintf(out,
           "usage: %s --core PATH --jar PATH [options]\n"
           "\n"
           "mock libretro frontend conformance harness for nano_j2me.\n"
           "\n"
           "  --core PATH        libretro core shared object (required)\n"
           "  --jar PATH         game file passed to retro_load_game "
           "(required)\n"
           "  --frames N         frames to run per cycle (default 180)\n"
           "  --pace-us N        real-time pause before each retro_run in us\n"
           "                     (default 0 = tight loop; 16667 = 60 Hz)\n"
           "  --audio-required   fail unless at least one nonzero audio "
           "sample is emitted\n"
           "  --input-check      drive joypad/keyboard/pointer and require the "
           "core to poll\n"
           "  --input-bitmask    advertise RETRO_ENVIRONMENT_GET_INPUT_BITMASKS "
           "and require\n"
           "                     the core to use the joypad mask query\n"
           "  --keys PATH        frame:key script (fire/soft1/soft2/arrows/0/5, "
           "pressed@X,Y taps); "
           "drives\n"
           "                     the matching joypad buttons before each "
           "retro_run\n"
           "  --multitouch-check drive two independent fingers (pointer count 2)"
           " and\n"
           "                     require the fixture to see both ids, with a "
           "single\n"
           "                     MIDP Canvas pointer owner\n"
           "  --expect-keychars N require exactly N KEYCHAR lines from the "
           "fixture\n"
           "                     (implies a sparse 8-press input schedule)\n"
           "  --sensor-check     expose and verify sensors, including teardown\n"
           "  --strong-only      reject weak rumble and require strong fallback\n"
           "  --legacy-options   use the original SET_VARIABLES interface\n"
           "  --rumble-check     provide a rumble interface and require "
           "weak-motor on/off\n"
           "  --expect-screen WxH require this av_info base geometry\n"
           "  --expect-canvas WxH require the fixture to report this canvas "
           "size\n"
           "  --expect-locale S  require the fixture to report this "
           "microedition.locale\n"
           "  --cycle            load/run/unload twice in the same process\n"
           "  --rotation N       expect SET_ROTATION for N degrees "
           "(0/90/180/270) or raw code 0..3\n"
           "  --set k=v          core option override, repeatable\n"
           "  --dump-dir DIR     write sampled frames as PPM into DIR (debug)\n"
           "  --dump-every N     dump every Nth video frame (default 1)\n"
           "  --save-dir PATH    directory reported as system/save directory\n"
           "  --visual-required  enforce non-black and animated frame content\n"
           "  --static-ok        with --visual-required, accept a static frame\n"
           "  --min-nonblack N   non-black pixel threshold (default 1)\n"
           "  --timeout N        watchdog seconds (default 30, 0 disables)\n"
           "  -h, --help         this help\n",
           argv0);
}

static int parse_uint(const char *text, unsigned *out)
{
   char *end = NULL;
   unsigned long value;

   errno = 0;
   value = strtoul(text, &end, 0);
   if (errno || !end || *end || end == text || value > 0xffffffffUL)
      return 0;
   *out = (unsigned)value;
   return 1;
}

static int add_override(const char *assignment)
{
   const char *eq;
   size_t key_len;

   eq = strchr(assignment, '=');
   if (!eq || eq == assignment)
      return 0;
   key_len = (size_t)(eq - assignment);
   if (key_len >= sizeof(g_overrides[0].key))
      return 0;
   if (g_override_count >= MAX_OVERRIDES)
      return 0;
   memset(&g_overrides[g_override_count], 0,
          sizeof(g_overrides[g_override_count]));
   memcpy(g_overrides[g_override_count].key, assignment, key_len);
   trim_option_value(g_overrides[g_override_count].value,
                     sizeof(g_overrides[g_override_count].value), eq + 1);
   g_override_count++;
   return 1;
}

static int parse_size(const char *text, unsigned *w, unsigned *h)
{
   char *end = NULL;
   unsigned long a, b;

   if (!text || !*text)
      return 0;
   errno = 0;
   a = strtoul(text, &end, 10);
   if (errno || !end || (*end != 'x' && *end != 'X') || end == text ||
       a == 0 || a > 8192)
      return 0;
   errno = 0;
   b = strtoul(end + 1, &end, 10);
   if (errno || !end || *end || b == 0 || b > 8192)
      return 0;
   *w = (unsigned)a;
   *h = (unsigned)b;
   return 1;
}

static int parse_args(int argc, char **argv)
{
   int i;

   for (i = 1; i < argc; i++)
   {
      const char *arg = argv[i];
      if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0)
      {
         usage(stdout, argv[0]);
         exit(0);
      }
      else if (strcmp(arg, "--core") == 0 && i + 1 < argc)
         snprintf(cfg.core_path, sizeof(cfg.core_path), "%s", argv[++i]);
      else if (strcmp(arg, "--jar") == 0 && i + 1 < argc)
         snprintf(cfg.jar_path, sizeof(cfg.jar_path), "%s", argv[++i]);
      else if (strcmp(arg, "--frames") == 0 && i + 1 < argc)
      {
         if (!parse_uint(argv[++i], &cfg.frames) || cfg.frames > 100000)
            goto bad_value;
      }
      else if (strcmp(arg, "--pace-us") == 0 && i + 1 < argc)
      {
         if (!parse_uint(argv[++i], &cfg.pace_us) || cfg.pace_us > 1000000u)
            goto bad_value;
      }
      else if (strcmp(arg, "--no-pace") == 0)
         cfg.pace_us = 0;
      else if (strcmp(arg, "--audio-required") == 0)
         cfg.audio_required = 1;
      else if (strcmp(arg, "--keys") == 0 && i + 1 < argc)
      {
         const char *path = argv[++i];
         if (path[0] == '@')
            path++;
         snprintf(cfg.keys_path, sizeof(cfg.keys_path), "%s", path);
      }
      else if (strcmp(arg, "--input-check") == 0)
         cfg.input_check = 1;
      else if (strcmp(arg, "--multitouch-check") == 0)
         cfg.multitouch_check = 1;
      else if (strcmp(arg, "--cheat-check") == 0)
         cfg.cheat_check = 1;
      else if (strcmp(arg, "--input-bitmask") == 0)
      {
         cfg.input_check = 1;
         cfg.input_bitmask = 1;
      }
      else if (strcmp(arg, "--expect-keychars") == 0 && i + 1 < argc)
      {
         unsigned value;
         if (!parse_uint(argv[++i], &value) || value > 4096)
            goto bad_value;
         cfg.expect_keychars = (int)value;
      }
      else if (strcmp(arg, "--sensor-check") == 0)
         cfg.sensor_check = 1;
      else if (strcmp(arg, "--strong-only") == 0)
         cfg.strong_only = cfg.rumble_check = 1;
      else if (strcmp(arg, "--legacy-options") == 0)
         cfg.legacy_options = 1;
      else if (strcmp(arg, "--rumble-check") == 0)
         cfg.rumble_check = 1;
      else if (strcmp(arg, "--expect-screen") == 0 && i + 1 < argc)
      {
         if (!parse_size(argv[++i], &cfg.screen_expect_w,
                         &cfg.screen_expect_h))
            goto bad_value;
      }
      else if (strcmp(arg, "--expect-canvas") == 0 && i + 1 < argc)
      {
         unsigned w, h;
         if (!parse_size(argv[++i], &w, &h))
            goto bad_value;
         snprintf(cfg.expect_canvas, sizeof(cfg.expect_canvas), "%ux%u", w, h);
      }
      else if (strcmp(arg, "--expect-locale") == 0 && i + 1 < argc)
         snprintf(cfg.expect_locale, sizeof(cfg.expect_locale), "%s", argv[++i]);
      else if (strcmp(arg, "--expect-load-fail") == 0)
         cfg.expect_load_fail = 1;
      else if (strcmp(arg, "--cycle") == 0)
         cfg.cycle = 1;
      else if (strcmp(arg, "--rotation") == 0 && i + 1 < argc)
      {
         unsigned value;
         if (!parse_uint(argv[++i], &value))
            goto bad_value;
         if (value <= 3)
            cfg.rotation_expect_code = value;
         else if (value % 90 == 0 && value / 90 <= 3)
            cfg.rotation_expect_code = value / 90;
         else
            goto bad_value;
         cfg.rotation_expect_set = 1;
      }
      else if (strcmp(arg, "--set") == 0 && i + 1 < argc)
      {
         if (!add_override(argv[++i]))
            goto bad_value;
      }
      else if (strcmp(arg, "--save-dir") == 0 && i + 1 < argc)
         snprintf(cfg.save_dir, sizeof(cfg.save_dir), "%s", argv[++i]);
      else if (strcmp(arg, "--visual-required") == 0)
         cfg.visual_required = 1;
      else if (strcmp(arg, "--static-ok") == 0)
         cfg.static_ok = 1;
      else if (strcmp(arg, "--min-nonblack") == 0 && i + 1 < argc)
      {
         if (!parse_uint(argv[++i], &cfg.min_nonblack))
            goto bad_value;
         if (cfg.min_nonblack == 0)
            cfg.min_nonblack = 1;
      }
      else if (strcmp(arg, "--serialize-timing") == 0 && i + 1 < argc)
      {
         if (!parse_uint(argv[++i], &cfg.serialize_timing) ||
             cfg.serialize_timing > 32u)
            goto bad_value;
      }
      else if (strcmp(arg, "--dump-dir") == 0 && i + 1 < argc)
      snprintf(cfg.dump_dir, sizeof(cfg.dump_dir), "%s", argv[++i]);
   else if (strcmp(arg, "--dump-every") == 0 && i + 1 < argc)
      cfg.dump_every = (unsigned)strtoul(argv[++i], NULL, 0);
   else if (strcmp(arg, "--timeout") == 0 && i + 1 < argc)
      {
         unsigned value;
         if (!parse_uint(argv[++i], &value))
            goto bad_value;
         cfg.timeout_s = (int)value;
      }
      else
      {
         fprintf(stderr, "%s: unknown or incomplete option '%s'\n", argv[0],
                 arg);
         usage(stderr, argv[0]);
         return 0;
      }
      continue;

   bad_value:
      fprintf(stderr, "%s: invalid value for '%s'\n", argv[0], arg);
      usage(stderr, argv[0]);
      return 0;
   }

   if (!cfg.core_path[0] || !cfg.jar_path[0])
   {
      fprintf(stderr, "%s: --core and --jar are required\n", argv[0]);
      usage(stderr, argv[0]);
      return 0;
   }
   return 1;
}

/* ------------------------------------------------------------------ */
/* Setup / teardown                                                    */
/* ------------------------------------------------------------------ */

static int path_is_file(const char *path)
{
   return access(path, R_OK) == 0;
}

static void resolve_path(const char *input, char *output, size_t output_size)
{
   char resolved[PATH_MAX];
   if (realpath(input, resolved))
      snprintf(output, output_size, "%s", resolved);
   else
      snprintf(output, output_size, "%s", input);
}

static int setup_save_dir(void)
{
   struct stat st;

   if (cfg.save_dir[0])
   {
      if (stat(cfg.save_dir, &st) == 0)
      {
         if (!S_ISDIR(st.st_mode))
         {
            fprintf(stderr, "error: --save-dir '%s' is not a directory\n",
                    cfg.save_dir);
            return 0;
         }
      }
      else
      {
         if (mkdir(cfg.save_dir, 0700) != 0)
         {
            fprintf(stderr, "error: cannot create --save-dir '%s': %s\n",
                    cfg.save_dir, strerror(errno));
            return 0;
         }
      }
      g.save_dir = strdup(cfg.save_dir);
      g.save_dir_owned = 0;
   }
   else
   {
      char template_path[] = "/tmp/nano_j2me_frontend_XXXXXX";
      char *created = mkdtemp(template_path);
      if (!created)
      {
         fprintf(stderr, "error: cannot create temp directory: %s\n",
                 strerror(errno));
         return 0;
      }
      g.save_dir = strdup(created);
      g.save_dir_owned = 1;
   }
   if (!g.save_dir)
   {
      fprintf(stderr, "error: out of memory\n");
      return 0;
   }
   return 1;
}

static void cleanup_save_dir(void)
{
   if (g.save_dir_owned && g.save_dir)
   {
      char command[PATH_MAX + 32];
      if (snprintf(command, sizeof(command), "rm -rf -- '%s'", g.save_dir) <
          (int)sizeof(command))
      {
         if (system(command) != 0)
            fprintf(stderr, "warning: could not remove %s\n", g.save_dir);
      }
   }
   free(g.save_dir);
   g.save_dir = NULL;
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
   int cycles;
   int cycle;
   int completed = 0;

   setvbuf(stdout, NULL, _IOLBF, 0);
   memset(&g, 0, sizeof(g));
   g.env.pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;

   if (!parse_args(argc, argv))
      return 2;
   if (cfg.keys_path[0] && !load_key_script(cfg.keys_path))
   {
      fprintf(stderr, "error: --keys '%s' has no usable frame:key entries\n",
              cfg.keys_path);
      return 2;
   }

   /* Negotiation happens in retro_set_environment(), before retro_init(). */
   g.env.bitmask_supported = cfg.input_bitmask;
   g.env.rumble_interface_supported = cfg.rumble_check;

   printf("[nano_j2me libretro mock frontend harness]\n");
   resolve_path(cfg.core_path, g.core_abs, sizeof(g.core_abs));
   resolve_path(cfg.jar_path, g.jar_abs, sizeof(g.jar_abs));

   if (!path_is_file(g.jar_abs))
   {
      fprintf(stderr, "error: --jar '%s' is not a readable file\n",
              g.jar_abs);
      return 2;
   }
   if (!path_is_file(g.core_abs))
   {
      fprintf(stderr, "FAIL core_dlopen: core '%s' is not a readable file\n",
              g.core_abs);
      return 3;
   }
   if (!setup_save_dir())
      return 2;

   printf("[info] core=%s\n", g.core_abs);
   printf("[info] jar=%s\n", g.jar_abs);
   printf("[info] save_dir=%s\n", g.save_dir);
   printf("[info] frames_per_cycle=%u pace_us=%u cycles=%s input_check=%s "
          "audio_required=%s visual_required=%s expect_load_fail=%s "
          "multitouch_check=%s\n",
          cfg.frames, cfg.pace_us, cfg.cycle ? "yes" : "no",
          cfg.input_check ? "yes" : "no", cfg.audio_required ? "yes" : "no",
          cfg.visual_required ? "yes" : "no",
          cfg.expect_load_fail ? "yes" : "no",
          cfg.multitouch_check ? "yes" : "no");
   note("cheat check: %s", cfg.cheat_check ? "yes" : "no");
   note("serialize timing runs: %u", cfg.serialize_timing);
   if (g_override_count > 0)
   {
      int i;
      printf("[info] core option overrides:");
      for (i = 0; i < g_override_count; i++)
         printf(" %s=%s", g_overrides[i].key, g_overrides[i].value);
      printf("\n");
   }

   install_handlers();
   if (cfg.timeout_s > 0)
      note("watchdog armed for %d seconds", cfg.timeout_s);

   g.lib = dlopen(g.core_abs, RTLD_NOW | RTLD_LOCAL);
   if (!g.lib)
   {
      printf("FAIL core_dlopen: %s\n", dlerror());
      cleanup_save_dir();
      return 3;
   }
   if (!load_core_symbols())
   {
      dlclose(g.lib);
      printf("\n[result] FAIL (core ABI symbols missing)\n");
      cleanup_save_dir();
      return 3;
   }

   api.set_environment(h_environment);
   api.set_video_refresh(h_video);
   api.set_audio_sample(h_audio_sample);
   api.set_audio_sample_batch(h_audio_batch);
   api.set_input_poll(h_input_poll);
   api.set_input_state(h_input_state);

   api.init();

   check("api_version", api.api_version() == RETRO_API_VERSION,
         "retro_api_version()=%u expected %d", api.api_version(),
         RETRO_API_VERSION);

   {
      struct retro_system_info info;
      memset(&info, 0, sizeof(info));
      api.get_system_info(&info);
      printf("[info] system_info: name='%s' version='%s' extensions='%s' "
             "need_fullpath=%d block_extract=%d\n",
             info.library_name ? info.library_name : "(null)",
             info.library_version ? info.library_version : "(null)",
             info.valid_extensions ? info.valid_extensions : "(null)",
             info.need_fullpath, info.block_extract);

      check("sysinfo_library_name",
            info.library_name && info.library_name[0],
            "library_name is %s", info.library_name ? "set" : "missing");
      check("sysinfo_need_fullpath", info.need_fullpath,
            "need_fullpath=%d expected true", info.need_fullpath);
      check("sysinfo_valid_extensions_has_jad",
            info.valid_extensions && strstr(info.valid_extensions, "jad") != NULL,
            "expected jad support");
      check("sysinfo_valid_extensions_has_jar",
            info.valid_extensions &&
               (strstr(info.valid_extensions, "jar") != NULL),
            "valid_extensions='%s' expected to contain 'jar'",
            info.valid_extensions ? info.valid_extensions : "(null)");
      check("sysinfo_block_extract", info.block_extract,
            "block_extract=%d expected true", info.block_extract);
   }

   if (cfg.expect_load_fail)
      run_load_fail_check();
   else
   {
      cycles = cfg.cycle ? 2 : 1;
      for (cycle = 1; cycle <= cycles; cycle++)
      {
         if (!run_game_cycle(cycle))
         {
            note("cycle %d failed to load; skipping remaining cycles", cycle);
            break;
         }
         completed++;
      }
      if (completed < cycles)
         note("only %d of %d load cycle(s) completed", completed, cycles);
   }

   api.deinit();
   check("av_info_lifecycle", g.env.set_av_info_outside_run == 0,
         "SET_SYSTEM_AV_INFO outside retro_run=%d across init/load/reset/"
         "unload/deinit", g.env.set_av_info_outside_run);
   dlclose(g.lib);
   g.lib = NULL;
   session_teardown();

   printf("\n[info] totals: frames=%llu video_calls=%llu audio_frames=%llu "
          "audio_nonzero=%llu core_log_lines=%d\n",
          g.total_runs, g.total_video_calls, g.total_audio_frames,
          g.total_audio_nonzero, g.env.log_lines);
   printf("[summary] checks=%d failed=%d skipped=%d\n", g_checks_run,
          g_checks_failed, g_checks_skipped);

   if (g_checks_failed > 0)
   {
      printf("[result] FAIL (%d check(s) failed)\n", g_checks_failed);
      cleanup_save_dir();
      return 1;
   }
   printf("[result] PASS\n");
   cleanup_save_dir();
   return 0;
}
