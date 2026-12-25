/*
 * nano_j2me - nj_detect.h
 *
 * Snapping a detected canvas to a real handset screen.  Used by ports that
 * pick the picture area from what a MIDlet paints rather than from a manifest;
 * the current user is the Android port (nj_port_android_detect()).
 */
#ifndef NJ_DETECT_H
#define NJ_DETECT_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Is the box a port detected a screen, or just the part of one a MIDlet
 * happened to touch?  A port that crops to a raw box zooms a game into a strip
 * of itself the moment the game only ever painted a corner - and one that
 * offers the box as "the game's resolution" writes a size no MIDlet is laid
 * out for.  This snaps the box to the nearest real handset screen (a table of
 * nineteen of them, portrait and landscape) within a sixteenth per dimension,
 * centred on what was detected, or refuses when nothing is close enough.
 *
 * Returns 1 and writes the box to use, or 0 when the caller should keep
 * watching instead of cropping.  Implementation: src/core/nj_detect.c, tests:
 * tests/test_detect.c.
 */
int nj_detect_snap(int bx, int by, int bw, int bh, int cw, int ch,
                   int *ox, int *oy, int *ow, int *oh);

#ifdef __cplusplus
}
#endif

#endif /* NJ_DETECT_H */
