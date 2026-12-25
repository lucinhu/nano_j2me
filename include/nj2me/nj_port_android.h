/*
 * nano_j2me - nj_port_android.h
 *
 * The built-in Android NDK port.  The generic callback table lives in
 * nj_port.h; only the Activity/JNI-facing entry points are declared here.
 */
#ifndef NJ_PORT_ANDROID_H
#define NJ_PORT_ANDROID_H

#include "nj_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Android NDK port.
 *   nj_port_android_set_window(&port, ANativeWindow *win);
 *   nj_port_android_push_event(&port, const nj_event *ev);
 *   nj_port_android_push_key(&port, int android_keycode, int down);
 *
 * The port owns an ANativeWindow it was handed, an event queue the UI thread
 * posts into, and (once something asks for sound) an AAudio output stream.
 * Everything else in this list exists because the UI thread needs to say
 * something to the frame loop that the frame loop cannot find out by itself.
 */
nj_status nj_port_android(nj_port *out);
void      nj_port_android_set_window(nj_port *port, void *native_window);
/* The window kept the same surface but changed size (rotation, multi-window,
 * display-size change): re-ask for buffers in the new size and publish it for
 * the letterbox, touch mapping and status line. */
void      nj_port_android_set_window_size(nj_port *port, int width, int height);
void      nj_port_android_push_event(nj_port *port, const nj_event *ev);
void      nj_port_android_push_key(nj_port *port, int android_keycode, int down);

/* Touch phases, matching MotionEvent's action so the JNI layer can pass one
 * straight through.  CANCEL is delivered to the MIDlet as a release: MIDP has
 * no third state, and a finger the system took away is a finger that is up. */
typedef enum nj_android_touch_phase {
    NJ_ANDROID_TOUCH_DOWN = 0,
    NJ_ANDROID_TOUCH_MOVE,
    NJ_ANDROID_TOUCH_UP,
    NJ_ANDROID_TOUCH_CANCEL
} nj_android_touch_phase;

/*
 * A finger moved, in VIEW pixels.
 *
 * View pixels, not MIDlet pixels, because the letterbox transform lives in
 * display_present() and nothing outside the port knows the scale factor or the
 * black bars.  The caller passes what the MotionEvent said and the port
 * inverts its own transform, so a tap on a scaled-up sprite lands on that
 * sprite.  Every finger is forwarded with its MotionEvent pointer id: the
 * runtime lets only the first finger down drive the MIDP pointer
 * (pointerPressed/Dragged/Released is a single-pointer API), while titles that
 * use the Nokia MultipointTouch listener receive all of them.
 */
void      nj_port_android_touch(nj_port *port, int pointer_id, int phase,
                                float x, float y);

/*
 * Where this app may write: RecordStore files, and what "file:///root/" means
 * to javax.microedition.io.file.  Both are absolute host paths from Java
 * (Context.getFilesDir()); the port copies them.  fs_dir NULL or empty leaves
 * the MIDlet without a filesystem, which is an honest answer rather than an
 * empty directory.  Call before nj_run().
 */
void      nj_port_android_set_paths(nj_port *port, const char *rms_dir,
                                    const char *fs_dir);

/*
 * Foreground/background.  Android tells Java when the app is hidden, and the
 * runtime has no way to notice by itself: the frame loop would keep running
 * and keep playing audio behind the launcher.  inactive parks the VM thread in
 * the port's idle() hook and pauses the audio stream; active lets it go again.
 */
void      nj_port_android_set_active(nj_port *port, int active);

/*
 * One line describing what this port has observed - screen, scale, frames,
 * keys, pointer, audio state.  Written for logcat and for a diagnostic screen:
 * "the game is running" and "the game is running and its keys arrive" look
 * identical from outside, and this is what tells them apart.  Returns the
 * length written, or negative.
 */
int       nj_port_android_stats(const nj_port *port, char *buf, nj_size cap);

/*
 * How the game's picture is placed in the window.  Values are part of the Java
 * contract (the launcher stores the chosen one per game), so they are fixed.
 */
typedef enum nj_android_view_mode {
    NJ_VIEW_INT = 0,     /* largest whole-number scale that fits, centred */
    NJ_VIEW_FILL,        /* fractional scale: the largest that fits, centred */
    NJ_VIEW_CUSTOM,      /* fit scale times `zoom`, moved by `dx`/`dy` */
    NJ_VIEW_AUTO,        /* crop to the painted area, then as NJ_VIEW_INT */
    NJ_VIEW_MODE_COUNT
} nj_android_view_mode;

/*
 * Place the picture: `zoom` is read only in NJ_VIEW_CUSTOM (a multiplier on the
 * fit scale, 1.0 = default) and `dx`/`dy` are a pan in window pixels, also only
 * there.  Safe to call from the UI thread at any time.
 *
 * This exists because a J2ME screen is small and a title written for 128x128
 * gets a canvas the launcher chose, so the picture can end up a stamp in the
 * corner of a black rectangle.  The player can fill the screen, drag and zoom
 * it, or ask for the area the MIDlet actually paints.
 */
void      nj_port_android_set_view(nj_port *port, int mode, float zoom,
                                   float dx, float dy);

/*
 * The area of the logical screen the MIDlet has painted, as
 * {x, y, w, h, frames}.  Returns 1 when the box is worth using - which is what
 * the launcher shows as "detected resolution" and what NJ_VIEW_AUTO crops to.
 *
 * No manifest in this project's corpus declares a screen size (6 of 395 games),
 * so this is measured instead of read: frames are compared with the one before
 * and the pixels that changed are unioned into a box.  `frames` says how many
 * frames the measurement has seen, so a caller can wait for more than a couple
 * before trusting a box that appeared while the game was still starting.
 *
 * What is returned is the union snapped to a real handset screen by
 * nj_detect_snap() - never a raw box, so a caller can use it as a resolution
 * without checking it first.  The Android port refuses to publish at all when
 * the union is not a screen, and keeps measuring instead.
 */
int       nj_port_android_detect(const nj_port *port, int out[5]);

#ifdef __cplusplus
}
#endif

#endif /* NJ_PORT_ANDROID_H */
