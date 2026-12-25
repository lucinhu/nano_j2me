/*
 * nano_j2me - nj_port_headless.h
 *
 * The built-in headless port and its test/observability helpers.  The generic
 * port contract (nj_port and nj_run) lives in nj_port.h; this header is for
 * code that explicitly uses the in-memory headless backend or its frame,
 * input and audio recording hooks.
 */
#ifndef NJ_PORT_HEADLESS_H
#define NJ_PORT_HEADLESS_H

#include "nj_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Headless port: renders into an in-memory framebuffer that can be dumped to
 * PPM/ANSI, keys come from a scripted event list.  Used by the test suite and
 * by serial-console-only boards. */
nj_status nj_port_headless(nj_port *out);

/* Convenience: start the headless port with an optional frame dump.
 * Pass dump_prefix == NULL to keep frames in memory only. */
nj_status nj_port_headless_ex(nj_port *out, int width, int height,
                              int dump_every, const char *dump_prefix);

/* Opt in to host HTTP/HTTPS/TCP in the headless port. Default is offline.
 * Returns NJ_ERR_UNSUPPORTED when the desktop network backend is disabled. */
nj_status nj_port_headless_enable_network(nj_port *port);

/* Change the frame dump of a headless port that is already running.  A
 * prefix that names an existing directory dumps inside it. */
void nj_port_headless_set_dump(void *ud, const char *prefix, int every);

/*
 * Deterministic replay clock for the headless port.
 *
 * On, the port's millisecond clock becomes a virtual counter rather than wall
 * time: a displayed frame advances it by a fixed step (1000/30 ms), a sleep
 * advances it by the requested amount and returns at once, and the
 * time-of-day hook moves with the same counter instead of reading the host
 * clock.  Two runs of the same input script then see the same elapsed time at
 * the same frame even when one host was busy, so their frame dumps can be
 * compared bit for bit.  Off by default; enable it from nj_run_opts
 * .deterministic consumers (the CLI's --deterministic).
 */
void nj_port_headless_set_virtual_clock(void *ud, int enabled);

/* Push a synthetic input event into a port that supports it (headless). */
void nj_port_push_event(nj_port *port, const nj_event *ev);

/*
 * What the headless port did with SOUND.
 *
 * It records audio rather than playing it, so a test can assert that a MIDlet
 * asked for the right notes in the right order, with the right durations,
 * without a sound card anywhere in the picture.  A port that played them and
 * said nothing would make every audio path untestable, which is the whole
 * reason these exist.  All of them return -1 for a NULL or foreign port.
 */
int  nj_port_headless_tone_calls(const nj_port *port);  /* tone_play calls */
int  nj_port_headless_tone_count(const nj_port *port);  /* tones offered, total */
int  nj_port_headless_tone_stops(const nj_port *port);
int  nj_port_headless_tone_first(const nj_port *port);  /* first freq, last seq */
int  nj_port_headless_tone_last(const nj_port *port, nj_audio_tone *out, int cap);
int  nj_port_headless_tone_volumes(const nj_port *port, int *out, int cap);
long nj_port_headless_pcm_frames(const nj_port *port);  /* frames accepted */
int  nj_port_headless_pcm_opens(const nj_port *port);
int  nj_port_headless_pcm_format(const nj_port *port, int *rate, int *channels);
int  nj_port_headless_pcm_closes(const nj_port *port);
/*
 * File activity, so a test can tell "saved the score" from "silently did
 * nothing".  RecordStore and FileConnection are otherwise indistinguishable
 * from a MIDlet that never touched them: both are the same sequence of frames.
 * -1 means the port is not a headless one, which is different from 0, which
 * means it is one and the MIDlet really did no file IO.
 */
int  nj_port_headless_file_opens(const nj_port *port);
int  nj_port_headless_file_closes(const nj_port *port);
int  nj_port_headless_file_reads(const nj_port *port);
int  nj_port_headless_file_writes(const nj_port *port);
long nj_port_headless_bytes_read(const nj_port *port);
long nj_port_headless_bytes_written(const nj_port *port);
const char *nj_port_headless_last_path(const nj_port *port);   /* NULL if none */
const char *nj_port_headless_last_mode(const nj_port *port);

#ifdef __cplusplus
}
#endif

#endif /* NJ_PORT_HEADLESS_H */
