/* SPDX-License-Identifier: MIT
 * Original bank invariants and time-domain checks. No external MIDI data. */
#include "nj_gm.h"
#include <stdio.h>

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); return 1; \
} } while (0)

static int test_rate(unsigned rate)
{
    nj_gm_synth synth;
    int32_t mix[256];
    for (unsigned preset = 0; preset < NJ_GM_PATCHES; ++preset) {
        nj_gm_init(&synth, rate);
        if (preset < 128) {
            nj_gm_event(&synth, 0xc0, preset, 0);
            nj_gm_event(&synth, 0x90, 69, 104);
        } else {
            nj_gm_event(&synth, 0x99, NJ_GM_DRUM_MIN + preset - 128, 104);
        }
        CHECK(synth.voices[0].layer == nj_gm_patches[preset].layers);
        for (unsigned j = 0; j < synth.span; ++j) {
            const nj_gm_voice *v = &synth.voices[j];
            if (v->loop) {
                CHECK(v->end == v->loop && !(v->end & (v->end - 1)));
                CHECK(v->pcm[0] == v->pcm[v->end >> 16]);
            }
        }
        nj_gm_mix(&synth, mix, NULL, 256);
        int audible = 0;
        for (int k = 0; k < 256; ++k) audible |= mix[k] != 0;
        CHECK(audible);
    }

    /* Count rising crossings of the pitch deviation of a sustained
     * violin. A missing factor in the phase increment once produced
     * less than one cycle per ten seconds at both sample rates. */
    nj_gm_init(&synth, rate);
    nj_gm_event(&synth, 0xc0, 40, 0);
    nj_gm_event(&synth, 0x90, 69, 100);
    nj_gm_voice *v = &synth.voices[0];
    unsigned rising = 0, above = 0;
    for (unsigned age = 0; age < rate * 3; age += 64) {
        uint32_t phase = v->phase;
        nj_gm_mix(&synth, mix, NULL, 64);
        uint32_t delta = (v->phase - phase) & (v->loop - 1u);
        if (age < rate/4) CHECK(delta == 64*v->step);
        unsigned now = delta > 64*v->step;
        if (age >= rate && now && !above) ++rising;
        above = now;
    }
    CHECK(rising == 10 || rising == 11);

    /* Exercise octave boundaries and large pitch shifts, including
     * unlooped percussion whose final sample is inside a short block. */
    for (unsigned ch = 0; ch <= 9; ch += 9) {
        for (unsigned key = 0; key < 128; ++key) {
            nj_gm_init(&synth, rate);
            nj_gm_event(&synth, 0xc0 | ch, 9, 0);
            nj_gm_event(&synth, 0xb0 | ch, 101, 0);
            nj_gm_event(&synth, 0xb0 | ch, 100, 0);
            nj_gm_event(&synth, 0xb0 | ch, 6, 24);
            nj_gm_event(&synth, 0x90 | ch, key, 127);
            nj_gm_event(&synth, 0xe0 | ch, 127, 127);
            for (unsigned i = 0; i < 72; ++i)
                nj_gm_mix(&synth, mix, NULL, 251);
            if (ch == 9) CHECK(!synth.span);
        }
    }
    return 0;
}

int main(void)
{
    CHECK(!test_rate(22050));
    CHECK(!test_rate(44100));
    puts("GM presets, loop seams, vibrato rate and pitch sweeps passed");
    return 0;
}
