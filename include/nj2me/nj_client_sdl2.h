/*
 * nano_j2me - nj_client_sdl2.h
 *
 * The SDL2 desktop client loop.  The generic library/settings/UI model lives
 * in nj_client.h; this header declares the loop and sdl2-specific options.
 */
#ifndef NJ_CLIENT_SDL2_H
#define NJ_CLIENT_SDL2_H

#include "nj_config.h"
#include "nj_types.h"
#include "nj_port.h"
#include "nj_library.h"
#include "nj_client.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Run the desktop client until the user quits, then return NJ_OK.
 *
 * Trailing fields may be zero: width/height default to the runtime's screen,
 * scale 0 is auto, fps_cap -1 leaves the port default, keys_visible -1 leaves
 * the port default, launcher sizes 0 default to the settings' saved size and
 * then to 720x540.
 *
 * `first_jar` runs before the library window is shown, so `nj2me game.jar`
 * with --client starts the game directly and falls back to the library when
 * it exits.  `game->run_frames > 0` ends the whole client after the first
 * game, which is the seam tools/check_sdl2_client.sh uses: a scripted run of
 * N frames does not leave a window waiting for a user.
 *
 * Every game is nj_run() on a copy of `game` with `jar_path` replaced; the
 * caller's options are left alone.  The client saves the settings before it
 * returns.
 */
typedef struct nj_client_run_options {
    const nj_run_opts  *game;
    nj_client_settings *settings;
    nj_library         *library;
    const char         *first_jar;   /* may be NULL */
    int width, height;               /* game screen, 0 = defaults */
    int scale;                       /* 0 = auto */
    int fps_cap;                     /* -1 = port default */
    int keys_visible;                /* -1 = port default */
    const char *rms_dir;             /* NULL = per-game default */
    const char *fs_dir;              /* NULL = no filesystem */
    int launcher_width, launcher_height; /* 0 = 720x540 */
    int heap_grow_override;              /* 0=settings, -1=off, +1=on */
    int graphics_mode; /* 0=legacy env/default, 1=software, 2=GLES2, 3=Vulkan */
    int render_scale, render_ssaa, render_subdivide, render_fsr2; /* see nj_port */
    int render_smooth_assets;
} nj_client_run_options;

nj_status nj_client_run(const nj_client_run_options *options);

#ifdef NJ_HAVE_SDL2
/*
 * Push the settings a game run uses into a freshly created SDL2 port: the
 * renderer (software/GPU+vsync), the integer-scale filter, fullscreen, muting
 * and the network switch travel as the port's NJ_SDL2_* environment knobs, and
 * the key bindings are installed through nj_port_sdl2_bind().  Returns the
 * heap size to put in nj_run_opts.heap_bytes (0 = the runtime default).
 *
 * The port reads its renderer/audio/network knobs when it is constructed, so
 * `port` may be NULL for a first call that only sets the environment, done
 * right before nj_port_sdl2(); a second call with the created port installs
 * the key bindings.  The desktop loop and the one-shot CLI both do this, so
 * `nj2me game.jar` obeys the same settings file as the library window.
 */
nj_size nj_client_apply_game_settings(nj_port *port,
                                      const nj_client_settings *settings);
#endif

#ifdef __cplusplus
}
#endif

#endif /* NJ_CLIENT_SDL2_H */
