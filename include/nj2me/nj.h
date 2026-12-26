/*
 * nano_j2me - nj.h
 *
 * Core umbrella header.  Include this for the runtime and client library
 * model; platform entry points live in their own headers (the example below
 * uses the SDL2 port header).
 *
 *   #include "nj2me/nj.h"
 *   #include "nj2me/nj_port_sdl2.h"
 *
 *   nj_port port;
 *   nj_port_sdl2(&port, "My MIDlet");
 *   nj_run_opts opts = {0};
 *   opts.jar_path = "game.jar";
 *   return nj_run(&port, &opts);
 */
#ifndef NJ_H
#define NJ_H

#include "nj_config.h"
#include "nj_types.h"
#include "nj_port.h"
#include "nj_vm.h"
#include "nj_jit.h"
#include "nj_app.h"
#include "nj_device.h"

#include "nj_gfx.h"
#include "nj_codec.h"
#include "nj_png.h"
#include "nj_inflate.h"
#include "nj_zip.h"

/*
 * Desktop client: the games library behind the SDL2 window, the settings file
 * it remembers, and the library UI model.  Hosted-only; a board includes nj.h
 * just as well and ignores these.
 */
#include "nj_library.h"
#include "nj_client.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version of the runtime, reported by --version and in logs. */
#define NJ_VERSION_MAJOR 0
#define NJ_VERSION_MINOR 6
#define NJ_VERSION_PATCH 4
#define NJ_VERSION_STRING "0.6.4"

/*
 * Run an embedded JAR with a caller-provided port, using a MIDlet class name
 * from `opts` (or the manifest's MIDlet-1 when it is NULL).
 */
int nj_run(const nj_port *port, const nj_run_opts *opts);

/*
 * MIDP application loop.  nj_run() drives it; an embedder with its own event
 * loop (a game engine, an Android Activity, a FreeRTOS task) can call
 * nj_midp_run itself, or pump it one frame at a time with nj_midp_frame().
 */
nj_status nj_midp_run(nj_vm *vm);
/* The Displayable currently on screen, or NULL when the MIDlet never set
 * one.  A runner uses this to distinguish "the app is running" from "the app
 * has no UI and the frame loop would spin forever". */
nj_ref    nj_midp_current(nj_vm *vm);
nj_status nj_midp_frame(nj_vm *vm);
nj_status nj_midp_destroy_app(nj_vm *vm, int unconditional);

/* Developer tooling: write one line per builtin class member the runtime
 * registers ("class\tsuper\tkind\tmember\tdesc").  Used by
 * tools/check_vendor_members.py; not part of the emulator API. */
int nj_dump_builtin_api(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* NJ_H */
