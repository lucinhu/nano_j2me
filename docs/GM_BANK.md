# Original General MIDI instruments

The instrument recipes, oscillator generator, generated waves and mixer are
original nano_j2me work, distributed under the [MIT license](../LICENSE).
The generator takes only an output filename. It uses no game content, installed
SoundFonts, third-party recordings, JDK classes, or other synthesizers' tables.
MIDI files played by the user retain their own rights.

## Build

Native CMake builds with Python 3.8 or newer enable the bank by default.
Cross builds default to the compact synthesizer. Enable the bank explicitly
with the following commands from the project root.

```sh
cmake -S . -B build-gm -DNJ_ENABLE_MIDI=1 -DNJ_MIDI_GM=ON
cmake --build build-gm --target test_midi test_gm
ctest --test-dir build-gm -R '^test_(midi|gm)$' --output-on-failure
```

Use `-DNJ_MIDI_GM=OFF` for the small oscillator renderer or `-DNJ_ENABLE_MIDI=0`
for builds that exclusively use the port's MIDI backend. Direct source builds
use the compact renderer unless they compile `src/midp/nj_gm.c` and the output
of `python3 tools/make_gm_bank.py nj_gm_data.c` with `NJ_MIDI_GM=1`, the
`src/midp` include path, and floating point math support. Python runs only
during generation. The mixer never shells out or reads instrument files.

## Sound and memory

- The generator synthesizes 30 pitched or noise waveforms and 61 percussion
  sounds for keys 27 through 87. Each of the 128 melody programs selects one
  or two layers with its own tuning, attack, decay, sustain, release, level,
  filter and vibrato.
- Looping waves have six octave tables. Higher notes use tables with fewer
  upper partials to reduce aliasing. Preset vibrato fades in after 250 ms
  at 5.4 Hz. Percussion uses a falling pitch, resonances and deterministic
  noise. Hi-hats and triangles use choke groups.
- The bank occupies 1,490,866 bytes of read-only PCM plus the preset and wave
  metadata. The player holds up to 128 layers and prioritizes released voices
  when the pool fills. A repeated key damps the previous pedal-held resonance.
  A note-off releases all layers of the oldest matching held note.
- Hosted event arrays grow on demand to 32,768 note events and 16,384
  channel events. The tempo map holds 256 changes. Embedded builds retain
  limits of 8,192, 2,048 and 64 respectively. The board's direct SMF walker
  streams events without those arrays.
- A stream allocates its synth through the caller's memory hooks. Allocation
  failure keeps the compact path available. No per-note allocation occurs
  in the mixer. A pull uses at most 64 frames of lookahead and never renders
  through a pending file event. Restart and seek rebuild voice state.
- The portable player mixes at 44.1 kHz on hosted systems and 22.05 kHz on
  smaller ports. It preserves stereo pan, reverb and chorus sends, playback
  rate and tempo, and the release tail. The Korvo adapter instead consumes
  dry mono at 22.05 kHz, ending at the file's final event. Those paths share
  instruments and synthesis, but their output bytes and lengths can differ.
- The built-in bank targets the standard GM program set. Manufacturer-specific
  banks, SysEx instrument editing, and alternate drum kits are outside its scope.
  Native port backends retain precedence when they accept a file.
