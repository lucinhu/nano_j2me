#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 lucinhu and nano_j2me contributors
"""Build nano_j2me's original GM instruments from oscillators and filtered noise.

Inputs are exclusively the synthesis recipes below. No instrument recordings,
game data, installed banks, network requests or extra Python packages.
"""
import math
from pathlib import Path
import sys

RATE = 22050
TAU = math.tau
LENGTH = 4096
CYCLES = 32
STRIDES = (1, 2, 4, 8, 16, 32)
ROOT = round(6900 + 1200 * math.log2(RATE * CYCLES / LENGTH / 440))


# Strengths of successive partials. Bowed and ensemble voices use a pair
# of neighbouring Fourier bins for slow movement within the repeating wave.
SPECTRA = {
    "felt": (100, 49, 24, 16, 10, 5, 4, 2, 2),
    "hammer": (13, 36, 54, 66, 51, 45, 35, 32, 19, 21, 14, 13, 9, 7, 5),
    "tine": (100, 13, 20, 4, 3, 1, 5),
    "pluck": (100, 72, 36, 14, 7, 13, 15, 9, 3, 4, 6, 5),
    "glass": (100, 20, 3, 26, 1, 3, 8, 0, 14),
    "wood": (100, 9, 4, 34, 0, 2, 2, 1, 7),
    # A soft organ body with bell-like upper partials. The shorter
    # second rank fades first, leaving space for held string chords.
    "chime": (100, 54, 61, 36, 30, 21, 30, 18, 24, 13, 14, 9, 8, 7, 5),
    "spark": (84, 27, 18, 31, 15, 14, 22, 10, 12, 9, 6),
    "pipe": (100, 45, 53, 12, 21, 8, 4, 2),
    "wheel": (100, 79, 33, 65, 5, 24, 3, 11),
    "reed": (93, 67, 79, 42, 26, 17, 16, 23, 10, 8, 6, 4),
    "nylon": (100, 48, 27, 19, 12, 4, 1, 1, 2),
    "steel": (88, 75, 35, 6, 30, 18, 12, 5, 9, 10, 6, 3),
    "drive": (100, 36, 67, 18, 41, 16, 30, 14, 17, 5, 14, 4, 11, 3, 8),
    "bass": (100, 55, 31, 13, 9, 6, 4, 2),
    "round": (100, 21, 13, 6, 3),
    "bow": (89, 68, 49, 58, 32, 26, 22, 26, 31, 23, 11, 10, 12, 8, 5, 4),
    "section": (100, 62, 46, 36, 29, 22, 16, 12, 15, 10, 9, 8, 6, 4, 4),
    "vowel": (70, 100, 73, 23, 5, 4, 12, 16, 11, 2),
    "brass": (85, 100, 87, 68, 46, 34, 25, 16, 11, 8, 4, 3),
    "horn": (100, 88, 44, 24, 11, 5, 2, 1),
    "cane": (95, 100, 74, 56, 46, 15, 26, 12, 10, 5, 4, 7),
    "hollow": (100, 5, 58, 6, 27, 4, 14, 4, 8),
    "air": (100, 22, 9, 6, 2, 2, 1),
    "pulse": tuple(100 / n if n % 2 else 0 for n in range(1, 24)),
    "saw": tuple(100 / n for n in range(1, 27)),
    "halo": (100, 43, 32, 22, 3, 2, 11, 6, 1, 2, 5),
    "silk": (100, 68, 39, 22, 16, 14, 6, 7, 9, 5, 2, 1),
    "skin": (100, 36, 10, 8, 5, 1),
}


def normalise(samples, rms):
    scale = min(30000 / max(map(abs, samples)),
                rms / math.sqrt(sum(x*x for x in samples) / len(samples)))
    return [round(x * scale) for x in samples]


def periodic(name, stride):
    size = LENGTH // stride
    out = [0.] * size
    # Align the organ rank at the zero crossing so upper partials
    # reinforce the fundamental attack. Offset the shorter bell rank.
    phase = 0. if name in ("felt", "chime") else 1.45 if name == "spark" else 1.173
    for k, level in enumerate(SPECTRA[name], 1):
        # Each octave is played at up to twice its table rate. Leave a
        # little margin for vibrato and the ensemble's two sidebands.
        if not level or (k > 1 and k * CYCLES >= size // 4):
            continue
        for i in range(size):
            t = TAU * i / size
            a = t * k * CYCLES + k * k * phase
            y = math.sin(a)
            if name in ("bow", "section", "silk", "halo", "vowel", "brass"):
                spread = .14 if name in ("bow", "brass") else .34
                y += spread * (math.sin(a - t + k) + math.sin(a + t + k * 2))
            out[i] += level * y
    return normalise(out, 11900)


# A melodic layer specifies rise time, decay time constant, hold level, time
# to release, relative amplitude, low-pass corner, fine tune and vibrato depth.
def layer(name, attack, decay, hold, release, amp=1., lowpass=8500, cents=0, vib=0):
    return (name, attack, decay, hold, release, amp, lowpass, cents, vib)


def instrument(key):
    f, v = divmod(key, 8)
    # Adjust brightness and envelope within each family, even when a pair of
    # instruments uses the same resonator.
    tone = 2800 + 620 * v
    if f == 0:
        return [layer(("felt","felt","steel","felt","tine","tine","pluck","wheel")[v],
                      2, 560 + v*31, .02, 260, (1.1,1.02,1.1,1.1,1.65,1.65,1.1,.63)[v], tone),
                layer("hammer" if v < 4 else "glass", 1, 9 + v*9, 0, 100, .27 + v*.012)]
    if f == 1:
        return [layer(("tine","glass","glass","tine","wood","wood","glass","pluck")[v],
                      2, (370,470,270,710,310,150,730,290)[v], 0, 440, 1.08, 5400 + v*410),
                layer("air", 2, 140, 0, 220, .32, 6000, (1200,2786,1902,1200,2400,2750,1541,1902)[v])]
    if f == 2:
        return [layer(("wheel","wheel","drive","pipe","pipe","reed","hollow","reed")[v],
                      3 + v, 140, .87, 105 + v*17, .95, tone, vib=(0,8,5,0,0,10,13,8)[v])]
    if key in (29,30):
        # Sustained overdrive. A pitch wheel sweep can span many seconds.
        return [layer("drive", 6, 450, .94, 180, 1.53, 1150 if key == 29 else 2700),
                layer("round", 11, 320, .9, 190, .68, 1650, 4)]
    if f == 3:
        return [layer(("nylon","steel","felt","nylon","steel","drive","drive","glass")[v],
                      2, 140 if v == 4 else 390 + 41*v, .012, 170, 1.26, 2020+v*380),
                layer("pluck", 1, 34 + 4*v, 0, 110, .29)]
    if f == 4:
        if v in (6, 7):
            return [layer("bass" if v == 6 else "drive", 6, 365, .69, 160,
                          1.01 if v == 6 else .72, 550 if v == 6 else 830)]
        return [layer(("bass","round","bass","round","steel","pluck")[v],
                      3 + v, 230 + v*28, .44, 150, (1.19,1.,1.19,1.19,1.21,.89)[v], 930 + v*145)]
    if key == 44:
        return [layer("bow", 15, 160, .76, 114, 1.06, 4500, vib=11)]
    if f == 5:
        if v in (5,6,7):
            return [layer(("pluck","nylon","skin")[v-5], 2, (101,470,220)[v-5], 0, 265, (1.36,1.25,1.52)[v-5])]
        return [layer("bow", 31 + v*4, 240, .995, 286, .78, 6500 - v*700, 0, 12+v*2),
                layer("section", 52, 250, .99, 372, .49, 4200, 7 if v%2 else -6, 9)]
    if f == 6:
        return [layer(("section","section","silk","silk","vowel","vowel","vowel","brass")[v],
                      (47,115,37,78,75,42,33,3)[v], 220, .84 if v < 7 else .06, 287, .89, 3600, 0, 8),
                layer("bow" if v < 2 else "halo", 40, 400, .76, 202, .46, tone, 7, 5)]
    if f == 7:
        return [layer(("brass","brass","horn","cane","horn","brass","saw","saw")[v],
                      10 + 3*v, 190, .81, 190, (.90 if v == 5 else .62 if v == 6 else 1.06), 6800 - v*405, vib=6+v)]
    if f == 8:
        return [layer(("cane","cane","cane","reed","reed","hollow","reed","hollow")[v],
                      16 + v, 250, .86, 160, 1., 5700 - v*285, vib=11)]
    if f == 9:
        return [layer("air" if v != 2 else "hollow", 9 + v*3, 128, .84, 210,
                      1.02, 5600 - v*300, vib=6 + v)]
    if key == 87:
        return [layer("bass", 10, 340, .65, 125, .57, 1850)]
    if f == 10:
        return [layer(("pulse","saw","pipe","drive","steel","vowel","silk","bass")[v],
                      3 + v, 300, .78, 170, .94, 7500 - v*366, vib=4 + v)]
    if key == 99:
        return [layer("chime", 8, 510, .64, 365, .98, 6900, vib=3),
                layer("spark", 3, 245, .14, 249, .66, 6800, 1204, 3)]
    if f in (11,12):
        first = (("tine","silk","section","vowel","bow","halo","wheel","saw"),
                 ("glass","halo","tine","pipe","silk","vowel","glass","section"))[f-11][v]
        return [layer(first, 38 + 9*v, 420, .68, 338, .94, 5500, vib=6),
                layer("halo", 5, 210 + v*24, .15, 237, .58, tone, 1205 if v%2 else 6, 4)]
    if f == 13:
        return [layer(("steel","pluck","nylon","silk","wood","reed","bow","cane")[v],
                      4 + v*2, 260 + v*35, .57 if v >= 5 else .02, 220, 1.17, 2650+v*320, vib=v*2)]
    if f == 14:
        return [layer(("glass","wood","glass","wood","skin","skin","bass","glass")[v],
                      1, 68 + v*30, 0, 174, (.73 if v == 6 else 1.08), 7600)]
    return [layer(("steel","air","noise","tine","glass","noise","vowel","noise")[v],
                  2 + v*3, 130 + v*25, .045, 190, .83, tone)]


def noise(seed):
    while True:
        seed = (1664525 * seed + 1013904223) & 0xffffffff
        yield seed / 2147483648 - 1.


def drum(key):
    # Body frequency, pitch excursion, decay in seconds and noise fraction.
    toms = (41, 43, 45, 47, 48, 50)
    # Extended percussion used by older handset scores. Keep each noise
    # burst short enough that fast repeated shaker notes stay distinct.
    if key < 35 or key > 81:
        hz, drop, tau, hiss = {
            27: (840, 54, .042, .80), 28: (420, 28, .052, .62),
            29: (214, 32, .06, .84), 30: (371, 18, .04, .89),
            31: (1024, 65, .02, .48), 32: (450, 28, .022, .37),
            33: (815, 11, .016, .27), 34: (1360, 13, .031, .19),
            82: (4350, 0, .035, .986), 83: (2780, 12, .065, .93),
            84: (1360, 76, .096, .81), 85: (784, 190, .025, .33),
            86: (450, 350, .043, .45), 87: (421, 290, .085, .42),
        }[key]
    elif key in (35,36):
        hz, drop, tau, hiss = (47 if key == 35 else 59), 125, .085, .08
    elif key in (38,40):
        hz, drop, tau, hiss = (165 if key == 38 else 187), 37, .076, .44
    elif key in toms:
        hz, drop, tau, hiss = 80 * 1.21**toms.index(key), 53, .096, .12
    elif key in (42,44,46,49,51,52,53,55,57,59):
        hz, drop, tau, hiss = 4100 + (key % 6)*311, 0, {
            42:.026,44:.042,46:.14,49:.225,51:.181,52:.193,53:.092,55:.124,57:.24,59:.21}[key], .94
    elif key in (37,39,54,56,58):
        hz, drop, tau, hiss = 420 + (key%5)*165, 18, .042, .89 if key in (39,54) else .24
    else:
        hz = (431,307,285,235,178,384,306,750,682,1640,1280,1041,828,1570,982,814,563,338,302,239,1672,1830)[key-60]
        drop, tau = (112 if key in (71,72,78,79) else 8), .038 + .029*(key%3)
        hiss = .92 if key in (69,70,73,74) else .13
    samples = []
    rnd = noise(key * 101)
    prev = 0.
    for i in range(round(4.9*tau*RATE)):
        t = i / RATE
        phase = TAU * (t*hz + drop * .019 * (1 - math.exp(-t/.019)))
        body = math.sin(phase) + .29 * math.sin(phase*1.59) + .12 * math.sin(phase*2.37)
        x = next(rnd)
        if key in (42, 44, 46, 49, 51, 52, 53, 55, 57, 59, 82, 83):
            # Two bands of metal resonance above a diffuse noise floor.
            bright = .82*x - .28*prev + .12*math.sin(phase*1.329) + .08*math.sin(phase*.753)
        else:
            bright = x - .84 * prev if hz > 600 else x
        snap = math.exp(-t/.006) * .32
        if key in (38, 40):
            # The wires respond immediately. Their high end dies out much
            # faster than the two membrane modes below it.
            bright = (.82*x + .18*prev) * math.exp(-t/.051)
            snap *= .55
        if key == 39:
            snap += .7 * (math.exp(-abs(t-.012)/.003) + math.exp(-abs(t-.024)/.003))
        prev = x
        samples.append((body*(1-hiss) + bright*(hiss+snap)) * math.exp(-t/tau))
    return normalise(samples, 4200)


def generate(path):
    waves, names, patches = [], {}, []
    with path.open("w", encoding="ascii", newline="\n") as out:
        out.write('/* SPDX-License-Identifier: MIT. Generated by make_gm_bank.py. */\n'
                  '#include "nj_gm.h"\nconst int16_t nj_gm_pcm[] = {\n')
        offset = 0

        def emit(data, loop):
            nonlocal offset
            start = offset
            for i in range(0, len(data), 24):
                out.write(",".join(map(str, data[i:i+24])) + ",\n")
            out.write(f"{data[0] if loop else 0},\n")
            offset += len(data) + 1
            return start

        for name in [*SPECTRA, "noise"]:
            names[name] = len(waves)
            if name == "noise":
                rnd = noise(2026)
                data = [round(next(rnd)*16384) for _ in range(LENGTH)]
                indices = [emit(data[::k], True) for k in STRIDES]
            else:
                indices = [emit(periodic(name, k), True) for k in STRIDES]
            waves.append((indices, LENGTH, ROOT))
        for key in range(128):
            patch = []
            for name, a, d, s, r, g, cutoff, tune, vib in instrument(key):
                patch.append((names[name],1,0,0,a,d,r,round(s*16384),round(g*16384),cutoff,tune,vib))
            patches.append(patch)
        for key in range(27,88):
            data = drum(key)
            start = emit(data, False)
            choke = 1 if key in (42,44,46) else 2 if key in (80,81) else 0
            if key in (35,36):
                level = 32100
            elif key in (38,40):
                level = 23900
            elif key in (41,43,45,47,48,50):
                level = 29800
            elif key in (42,44,46,49,51,52,54,55,57,59,82,83,84):
                level = 8100 if key == 82 else 9900
            else:
                level = 17900
            patches.append([(len(waves),0,1,choke,1,100,140,16384,level,9500,0,0)])
            waves.append(([start]*len(STRIDES), len(data), 0))
        out.write("};\nconst nj_gm_wave nj_gm_waves[] = {\n")
        for idx, length, cents in waves:
            out.write("{{%s},%d,%d,%d},\n" % (",".join(map(str,idx)),length,length,cents))
        out.write("};\nconst nj_gm_patch nj_gm_patches[NJ_GM_PATCHES] = {\n")
        for patch in patches:
            entries = ["{" + ",".join(map(str, z)) + "}" for z in patch]
            out.write("{%d,{%s}},\n" % (len(patch), ",".join(entries)))
        out.write("};\n")
        out.write("const int16_t nj_gm_sine[256] = {\n")
        out.write(",".join(str(round(math.sin(TAU * i / 256)*32767)) for i in range(256)))
        out.write("};\n")
        print(f"nano_j2me GM: {len(patches)} patches, {len(waves)} waves, {offset*2} PCM bytes")


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
