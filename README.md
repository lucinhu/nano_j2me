<p align="center">
  <img src="data/nj2me.png" width="112" alt="nano_j2me icon">
</p>

<h1 align="center">nano_j2me</h1>

<p align="center">
  <strong>A complete J2ME runtime in portable C99 — desktop, Android, browser, and tiny hardware.</strong>
</p>

<p align="center">
  <a href="https://github.com/lucinhu/nano_j2me/releases/latest"><img src="https://img.shields.io/github/v/release/lucinhu/nano_j2me?sort=semver&label=release&color=blue" alt="latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue" alt="MIT licence"></a>
  <a href="docs/VERIFICATION.md"><img src="https://img.shields.io/badge/ctest-235%20passing-brightgreen" alt="235 tests passing"></a>
  <a href="tools/run_sanitized_tests.sh"><img src="https://img.shields.io/badge/sanitized-ASan%20%2B%20UBSan%20%2B%20LSan-brightgreen" alt="sanitized"></a>
  <a href="#design-commitments"><img src="https://img.shields.io/badge/C99-no%20dependencies-informational" alt="C99, no dependencies"></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20Android%20%7C%20Web%20%7C%20libretro%20%7C%20ESP32-blue" alt="platforms">
  <img src="https://img.shields.io/badge/interface-English%20%7C%20%E4%B8%AD%E6%96%87-informational" alt="English and Chinese interfaces">
</p>

<p align="center">
  <a href="README.zh-CN.md">简体中文</a> · <strong>English</strong>
</p>

A J2ME (CLDC 1.1 / MIDP 2.0) runtime written in portable C99. It runs the `.jar`
games written for feature phones on a PC, a phone, a microcontroller, or a web
browser — the same runtime everywhere, with one small `nj_port` per platform.

**Jump to:** [Why nano_j2me?](#why-nano-j2me) · [Screenshots](#screenshots) · [Language support](#language-support) · [Platforms](#platforms) · [Documentation](#documentation)

> **AI-driven development.** This is an AI-programming-driven project: the
> design, implementation, debugging and verification loop is driven by
> DeepSeek's coding models running inside the DeepSeek Harness. Thanks to
> **DeepSeek** for making this possible.
>
> **Try it now:** [web emulator](https://lucinhu.github.io/nano_j2me/) ·
> [ESP32-S31 (Korvo) port](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) ·
> [latest release](https://github.com/lucinhu/nano_j2me/releases/latest)

## Why nano_j2me?

- **The whole phone, not a subset.** CLDC 1.1 bytecodes including `long`,
  `double`, exceptions, `synchronized` and `jsr`/`ret`; MIDP 2.0 LCDUI and game
  APIs; RMS, JSR 75 files, JSR 135 media, JSR 184 M3G, Mascot Capsule Micro3D,
  Vodafone V10 J3D, JSR 226 M2G (SVG images, DOM/SVG, animator), JSR 82
  Bluetooth discovery and JSR 256 sensors.
- **No dependencies.** `cc` and CMake are enough. No C++, no JVM, no libc
  requirement for freestanding builds, no zlib/libpng/libjpeg — DEFLATE, PNG,
  JPEG, GIF, WAV, AMR-NB, MP3, MIDI, H.263 and MPEG-4 Part 2 are in-tree.
- **Vendor APIs from real games, implemented honestly.** The Nokia UI
  extensions (`MultipointTouch`, `CanvasItem` overlays, `FullCanvas`, the
  clipboard/indicator/notification/gesture families), the Siemens
  `com.siemens.mp.*` game, 2D, IO, media, message and image families,
  Vodafone `DeviceControl`, sound wrappers and J3D compatibility classes,
  RIM/BlackBerry `Application` and listener interfaces, Samsung `AudioClip`,
  Sprint PCS carrier media
  wrappers, the Motorola vibrator, the Immersion VibeTonz stub, the JSR-177
  `pki` certificate/exception linkage surface, the JSR-82 Bluetooth
  state/surface calls and JSR-75 file sizes are all present because shipped
  games link them;
  where the emulated handset has no hardware (no motor, no carrier audio) the
  call is a documented no-op rather than a fake success.
- **Every finger.** The Android APK, the libretro core and the headless runner
  deliver multi-touch: titles using the Nokia `MultipointTouch` API see the
  whole hand, while the MIDP `Canvas` pointer stays with the first finger —
  proven end to end through the libretro ABI (`check_libretro_multitouch`).
- **Small and embeddable.** Everything OS-specific is one `nj_port` implementation
  (about ten callbacks). The runtime keeps zero mutable global state; several VMs
  can coexist in one process, and `nj_vm_destroy()` returns the bytes it released.
- **Cheatable.** The libretro core accepts `<arena offset>:<hex bytes>` cheat codes over the exposed Java arena and re-applies them every frame (frontend cheat search gives the offsets); the Android APK has the same engine with an in-game panel that **searches** for a value, narrows the candidate list, **change-searches** by the control-variable method (record a baseline, then keep addresses that changed / stayed / grew / shrank) and generates the code, with a choice between a continuous code and a single write. Both read the same file format. See [the cheat note](docs/notes/2026-11-19-android-cheat-editor.md), [the search note](docs/notes/2026-11-19-cheat-search.md) and [the change-search note](docs/notes/2026-11-22-cheat-change-search.md).
- **Speaks your language.** The desktop client, both Android editions, and the
  bundled web shell have complete English and Simplified Chinese interfaces,
  selected automatically or switched in-app. See [Language support](#language-support).
- **Verifiable.** 235 registered tests pass under `ctest`; 399 of the 404
  in-repository corpus titles run (the exceptions are one game that throws
  inside its own thread, one title that exits by itself after 91 frames, two
  that never show a frame, and one truncated archive), and the 646-title
  fetched corpus brings the measured total to 1036 running titles. A separate
  808-title fetched batch was launch-scanned for missing classes, methods and
  fields with zero linkage errors. The whole measured corpus also runs under
  an ASan+UBSan build with zero sanitizer reports; every claim below is checked
  by a test, a gate or a recorded playback.

## Screenshots

**Desktop (SDL2)** — the game plus the twelve-key phone pad the port draws itself.

<p>
<img src="docs/images/readme-sdl2-1942.png" width="240" height="320" alt="1942 Air Combat mid-mission with the on-screen keypad">
<img src="docs/images/readme-sdl2-xianjian.png" width="240" height="320" alt="Chinese Paladin: an isometric inn scene with a dialogue box">
<img src="docs/images/readme-sdl2-aoe.png" width="240" height="320" alt="Sango: the title screen with a fiery battlefield menu">
</p>

**Desktop client** — with no JAR argument the SDL2 build opens a library of the
games in your games directory: icons and names come from the MIDlet itself,
search, recents, favourites, key rebinding and a settings page included.

<p>
<img src="docs/images/readme-desktop-client.png" width="480" height="360" alt="The nano_j2me desktop client library window">
<img src="docs/images/readme-client-settings.png" width="360" height="270" alt="The client's settings page">
</p>

**Browser (WebAssembly)** — the same runtime as an Emscripten module with a
dependency-free shell: drag in `.jar` files, play with keyboard or on-screen
keypad, sound, three save states per game, all stored locally in IndexedDB. The
page is a PWA: install it from the address bar and it reopens offline, and
games imported before stay playable with no network at all (the library footer
says 离线可用 / "offline ready" once the engine is in the service-worker cache).

<p>
<img src="docs/images/readme-web-library.png" width="330" alt="The web shell's game library after importing a JAR">
<img src="docs/images/readme-web-game.png" width="330" alt="Bounce Tales running in a browser">
<img src="docs/images/readme-web-panel.png" width="330" alt="The in-game panel with save states and settings">
</p>

**Android, RetroArch and ESP32-S31** — the same core on a phone launcher, as a
libretro core, and on a real 240 MHz Xtensa part.

<p>
<img src="docs/images/readme-android-launcher.png" width="200" height="400" alt="Nano J2ME launcher listing four games">
<img src="docs/images/readme-android-game.png" width="200" height="400" alt="1942 Air Combat on Android with the floating keypad">
<img src="docs/images/readme-retroarch.png" width="270" height="360" alt="RetroArch running the nano_j2me core">
<img src="docs/images/esp-emu-1942-menu.png" width="180" height="240" alt="1942 Air Combat running on the emulated ESP32-S31">
</p>

**3D and video** — JSR 184 M3G (Minecraft PE), Mascot Capsule Micro3D, and an
MPEG-4 intro movie with its own AMR-NB track.

<p>
<img src="docs/images/readme-minecraft.png" width="240" height="320" alt="Minecraft PE: a generated world with clouds and water">
<img src="docs/images/readme-movie-1942.png" width="240" height="320" alt="1942 Air Combat's MPEG-4 intro movie playing">
<img src="docs/images/dmc-micro3d-combat.png" width="240" height="320" alt="Devil May Cry 3D mission combat rendered by Micro3D">
<img src="docs/images/gof-micro3d-flight.png" width="240" height="320" alt="Galaxy on Fire flight scene rendered by Micro3D">
</p>

## Upscaling and HD rendering

The four panels are the same 90×100 logical crop of the same frame of *Stranded
2* (孤岛余生2：时间之谜) at its 240×320 logical resolution. **Upscaling off (1×)**
is the unmodified framebuffer; **2× internal** and **4× internal** redraw the
M3G geometry and textures at 480×640 and 960×1280 with `--render-scale`;
**FSR1 4×** is the GLES2 presentation filter upscaling the same 1× frame to a
960×1280 window while the game still renders at 240×320. The lower-resolution
panels are enlarged to match the 4× crop.

<p>
<img src="docs/images/upscale-island-compare.png" width="600" alt="Stranded 2: upscaling off, 2x/4x internal rendering and FSR1 4x, same crop">
</p>

FSR2 needs standard-perspective M3G draws with full color and depth clears,
depth writes and opaque fragments; *Stranded 2*'s depthless isometric sprites
are not eligible, so it falls back to the spatial HD path. The next panels show
*Doom 3* (毁灭战士3) with upscaling off, 2× internal rendering and 2× FSR2
(Vulkan build); the 1× panel is enlarged for comparison.

<p>
<img src="docs/images/upscale-doom3-compare.png" width="900" alt="Doom 3: upscaling off vs 2x internal rendering vs 2x FSR2, same crop">
</p>

| Setting | What it does | Shown here |
|---|---|---|
| `--render-scale N` | Redraws geometry and textures at N× physical resolution (1–8×; 240×320 becomes 1920×2560 at 8×) | 2× and 4× panels |
| `--graphics gles2 --scale 4 --upscale fsr --upscale-scale 4` | FSR1 window/presentation filter; the game still renders at its logical resolution | Stranded 2, FSR1 4× |
| `--fsr2 --render-scale 2` | AMD FSR2 2.2.1 temporal reconstruction for eligible M3G scenes at 2×–3× internal resolution; higher scales and ineligible draws fall back to spatial HD | Doom 3, 2× FSR2 |
| `--subdivide` | Splits eligible opaque M3G triangles into four during HD drawing; only faces that meet the blend, alpha and depth conditions participate | No visible change on these scenes; it is a per-title option |

Full options, build steps and quality data: [docs/UPSCALING.md](docs/UPSCALING.md);
FSR2 SDK/Vulkan build notes: [src/port/fsr2/README.md](src/port/fsr2/README.md).

## Platforms

| Target | What you get |
|---|---|
| **Linux** x86_64 / aarch64 | CLI runner and the SDL2 desktop client; builds for glibc 2.17+ |
| **Windows** x86_64 | `nj2me.exe` (mingw-w64): console runner plus the same library client, UTF-8 paths, verified under Wine |
| **Android 5.0+** | release ships one APK per ABI (arm64-v8a / armeabi-v7a / x86 / x86_64): launcher, floating keypads, **Bluetooth and wired gamepads with per-button remapping** (in-game panel → 手柄映射; d-pad and left stick stay on the directions), AAudio/OpenSL ES sound, **GLES2 hardware acceleration on by default** (M3G triangle/raster paths, software fallback toggle in the panel); `tools/build_android.sh` makes a universal APK for local use. **Devices on Android 2.x–4.4 must use the legacy APK below** (the standard APKs require Android 5.0+). |
| **Android 2.x legacy** | ARMv5 `armeabi` + lightweight launcher, minSdk 5, works on Android 2.x and newer old devices; software rendering only — see [docs/ANDROID_LEGACY.md](docs/ANDROID_LEGACY.md) |
| **Web browsers** | Emscripten module plus a dependency-free ES-module shell — touch input with multi-finger canvas pointers and touch-down on-screen keys, [live demo](https://lucinhu.github.io/nano_j2me/), see [docs/WEB.md](docs/WEB.md) |
| **RetroArch / libretro** | native cores for Linux (x86_64, aarch64, armv7) and Android (arm64, armv7, x86_64) |
| **ESP32-S31** | full runtime and MIDlet on an ESP-IDF board (PSRAM required for the VM); the Korvo board port lives in [lucinhu/esp32s31-korvo-nano-j2me](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) |
| **headless** | the reference port used by the test suite, for embedding and CI |

On Arch Linux the AUR packages install the desktop client, the static library and
headers, the libretro core and a desktop entry:

```sh
yay -S nano-j2me        # releases; nano-j2me-git tracks master
```

## Language support

The desktop client, the standard and legacy Android apps, and the bundled web
shell ship with **English** and **简体中文** interfaces.

| Platform | How the language is selected |
|---|---|
| **Desktop client** | **Settings → Language** offers **Auto**, **中文**, and **English**. Auto checks `LC_ALL`, `LC_MESSAGES`, and `LANG`; `C`/`POSIX` and non-Chinese locales use English, and an unset locale falls back to Chinese. |
| **Android** | Follows the device language: Chinese when the system language starts with `zh`, English otherwise. |
| **Web shell** | Uses the saved preference, or the browser language on the first visit, with a one-click **中文 / English** switcher in the library header. The choice is remembered in `localStorage`. |

The browser shell's manifest name and page title are language-neutral, and a small
bootstrap script sets the document language before the styles load. Details and
test evidence are in the [language-support note](docs/notes/2026-12-25-language-support.md).
Desktop and Android translations live next to their UI; the web shell's two
message tables are in `web/js/i18n.js`.

## Building

On native builds with Python 3.8+, the [original MIT-licensed GM bank](docs/GM_BANK.md) is generated locally. The compact renderer remains available with `-DNJ_MIDI_GM=OFF`. Cross builds opt in with `-DNJ_MIDI_GM=ON`.

```sh
cmake -S . -B build -G Ninja
cmake --build build          # a few seconds, no dependencies
```

`build/nj2me` is the SDL2 desktop client when SDL2 is installed, the console
runner otherwise. The libretro core is built by default as
`build/libretro/nano_j2me_libretro.so`; `-DNJ_BUILD_LIBRETRO=OFF` turns it off.

The [libretro manual](docs/libretro/nano_j2me.md) covers local JAR and JAD
loading, vibration, sensors and optional network and Bluetooth clients.
Native Linux builds detect libcurl and BlueZ independently. Enable the
corresponding core options only for trusted games, then reload the content.

To run the test suite, generate its fixtures once (a JDK and Pillow are needed;
the fixtures are ~1 MB of regenerable data):

```sh
cmake --build build --target nj_fixtures
ctest --test-dir build --output-on-failure     # 235 tests
```

The fixture step is separate on purpose: a plain `cmake --build` stays a compile
with no network and no Java. `-DNJ_GENERATE_FIXTURES=ON` makes it automatic.

## Running a game

```sh
build/nj2me game.jar                    # SDL2 client, or the console runner
build/nj2me                             # library window (no JAR argument)
build/nj2me --port headless --dump-frames out/ game.jar
```

Keyboard: arrows are the D-pad, `Enter`/`Space` fire, `F1`/`F2` the soft keys,
`Backspace` clear, digits and `*`/`#` the phone pad, `F12`/`Tab` the on-screen
keypad, `F11` fullscreen, `F10` back to the library. A gamepad works as a
first-class controller. Text can be drawn with a TrueType file instead of the
built-in bitmap faces (`--font <ttf>`); a malformed file is a warning, not a
failure.

On Android, a Bluetooth or wired controller works out of the box as well. The
in-game panel's **手柄映射** row points each face button, shoulder, trigger,
Start/Select and extra button at any phone key; the D-pad and left stick keep
the four directions, and an unmapped button is deliberately ignored.

In the standard Android app, open **≡ → 画面 → 屏幕方向** during play.
The default follows the game's aspect ratio. You can follow the system rotation
setting or lock either landscape or portrait in either direction. The choice
takes effect immediately and is saved per game. The game keeps its original
canvas size and the on-screen controls rotate with the window.

In the Android library, open **⋮ → 按键布局** and tap **保存** to share the
keys, opacity and picture adjustments across games. Choose **布局 → 自定义**
before saving to clear the virtual keys for a physical controller. If you
leave the picture untouched, each game still fits its own canvas automatically.

Open **≡ → 调整画面和按键** during play to save changes for just that game.
Choose **布局 → 设为默认布局** to make them the shared default instead.
**布局 → 跟随默认布局** clears that game's pad and picture overrides while
keeping its saves and screen orientation.

Some titles check which handset they are on. A built-in profile answers as a
real phone, identity properties included:

```sh
build/nj2me --list-devices
build/nj2me --device nokia6230 game.jar
build/nj2me --prop microedition.platform=Nokia6230/05.50 game.jar
```

## Web version (WebAssembly)

The same runtime compiles to WebAssembly with Emscripten. The bundled shell is
available in English and Simplified Chinese (see [Language support](#language-support)).
There is no server-side emulation and no pthreads: the interpreter is driven one frame per
`requestAnimationFrame` through a virtual clock, so any static file host is
enough, and imported games never leave the browser. A live demo is published
at <https://lucinhu.github.io/nano_j2me/> by
[`.github/workflows/web-demo.yml`](.github/workflows/web-demo.yml), which also
opens the deployed URL in headless Firefox after every deploy to verify it boots
the wasm engine

[![Web demo](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml/badge.svg)](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml)

```sh
tools/emsdk_setup.sh                    # once: installs the SDK into .local-tools/
tools/build_web.sh                      # -> build/web/ (shell + nj2me.js + nj2me.wasm)
python3 -m http.server -d build/web 8000
```

Open `http://localhost:8000/`, drop a `.jar` in (or import it from an
http(s) link — the host must allow CORS), play. Input is the keyboard, the
on-screen keypad or a standard gamepad (Gamepad API); a frame-rate cap
(display refresh / 60 / 30 / 24 / 20 / 15 fps, default 30 — the cadence J2ME
phones serviced, applied live and remembered per game) keeps titles at their
intended speed on high-refresh screens, the game speed
(100/150/200 %) is remembered per title too, a **device profile** selector
(auto or one of five classic handsets) answers games' handset-identity queries
at the next launch and is remembered per title, and the tools panel can rebind the
eight game actions to any keyboard key (also remembered per title); JARs that ship several
MIDlets get a startup chooser in the tools panel. Cards of titles covered by
the [403-title compatibility audit](docs/WEB.md#full-corpus-audit-403-titles)
carry its result — a green "verified" badge, or an amber warning with the
reason (needs a bigger heap, first frames are black, not supported here). The shell keeps the game
library (search, sort and a favourites filter), save files and up to three save states per game in IndexedDB (each
state keeps a thumbnail of the saved screen, can be given a name that survives
a reload and names its exported file, and can be exported as a `.njst` file and
imported back), a continue card above the grid opens the last played title, an optional save-on-exit (shown in the panel as a loadable/clearable auto-save row) plus auto-resume continues a title from its
newest save, re-importing a JAR refreshes its package metadata while keeping these per-title choices, and the shell ships
a manifest plus a service worker, so after one visit it works as an installed
app and reopens offline (engine included). The
JavaScript⇄C API, persistence layout and limits are in
[docs/WEB.md](docs/WEB.md); the harness (`tools/check_web.sh --all`) runs the
Node API tests, a 42-title corpus and a real-Firefox page test, and
`tools/check_web.sh --sweep` audits the whole 403-title corpus, and
`tools/check_web.sh --live` opens the published demo in headless Firefox to
play a JAR there. Heap-hungry
titles can raise their Java heap from the in-game tools panel (an out-of-memory
error also offers a one-click restart with a bigger heap), and
screen-size presets (176×208, 176×220, 128×160, 320×240) switch the emulated
device canvas at the next launch and are remembered per game, and the tools panel reports live engine
counters (heap, frames/paints, GC, bytecode rate) for debugging.

## Other builds

```sh
tools/build_android.sh                  # Android APK (universal, local testing)
tools/build_android_apks.sh             # per-ABI release APKs + SHA256SUMS
tools/build_android_legacy.sh           # Android 2.x legacy APK
tools/build_windows.sh                  # Windows x86_64 zip (downloads SDL2 mingw)
tools/build_libretro_cores.sh --list    # cross-built libretro cores
```

Load the libretro core in RetroArch as **Mobile - J2ME (nano_j2me)** and pick a
`.jar` or `.jad`; controls, core options and save locations are in
[docs/LIBRETRO.md](docs/LIBRETRO.md), [docs/SAVE_SLOTS.md](docs/SAVE_SLOTS.md),
[docs/REWIND.md](docs/REWIND.md). For the ESP32-S31 see
[docs/PORTING.md](docs/PORTING.md) and `tests/embedded/idf/`; the port is
exercised under Espressif's `esp-emu` with `tools/run_esp_emulator.sh`. The
ready-to-flash Korvo board port is
[lucinhu/esp32s31-korvo-nano-j2me](https://github.com/lucinhu/esp32s31-korvo-nano-j2me).
The [submission bundle](docs/libretro/upstream/README.md) carries the v0.6.5
upstream metadata and manual update; [submission records](docs/LIBRETRO_SUBMISSION.md)
track the open PRs and Buildbot status.

Optional accelerators stay off by default outside the Android release APKs
(which already build the GLES2 backend and enable it, see
[the acceleration note](docs/notes/2026-11-22-android-gles2-default.md)): a
port-side GLES2 2D backend and
M3G/ Micro3D fragment path (`NJ_BUILD_GLES2_ACCEL=ON`, see
[docs/GLES2_BACKEND.md](docs/GLES2_BACKEND.md) and
[docs/GLES2_3D.md](docs/GLES2_3D.md)), and JIT backends for RV32, ARM64,
System V x86-64 and little-endian MIPS32
(`NJ_ENABLE_JIT=1`, see [docs/JIT.md](docs/JIT.md)).

## Status

The runtime implements the parts old games actually use, and the gates keep it
that way:

| Area | State |
|---|---|
| CLDC 1.1 VM: class-file parser/linker, interpreter, arena heap + mark & sweep GC, green threads and monitors, exceptions | complete |
| `java.lang`, `java.util`, `java.io`, RMS, JSR 75 `FileConnection` | complete |
| MIDP 2.0 LCDUI and `lcdui.game` (Canvas, GameCanvas, TextBox, forms, lists, alerts, sprites, tiled layers) | complete |
| JSR 135 media: tones, MIDI, WAV, AMR-NB, MP3, H.263 and MPEG-4 Part 2 video players | complete; every Player also answers `StopTimeControl` (`setStopTime`, `RESET`) |
| JSR 184 M3G: scene graph, `.m3g` parser, animation, skinned meshes, camera/light/fog, software rasterizer | complete |
| Mascot Capsule Micro3D v3: figures, command lists, affine/parallel/perspective projections | complete |
| Vodafone V10 J3D (`com.vodafone.v10.graphics.j3d`): figures, transforms, lights, toon/semi-transparent effects, textures | complete; class layer over Micro3D |
| JSR 226 M2G (`javax.microedition.m2g`): `SVGImage`/`SVGAnimator`/`SVGEventListener`, DOM/SVG interfaces and traits, SVG Tiny XML parser, 2D renderer | implemented for 119.jar linkage, static SVG and `<image>` bitmaps; SVG SMIL animation subset (animate/set/animateColor/animateTransform) and the animator timer loop |
| Networking: `http(s)://` and `socket://` via portable port hooks; Bluetooth discovery and JSR 256 sensors | complete where a port supplies the radio |
| Software rasterizer, bitmap fonts, image decoders, DEFLATE/ZIP | complete |
| Vendor APIs: Nokia UI, Siemens, Vodafone, RIM/BlackBerry, Samsung, Motorola, Sprint PCS, Immersion | present for shipped games; hardware-less calls are documented no-ops |
| Execution engines | interpreter, plus opt-in RV32, ARM64, x86-64 and MIPS32 JITs |

Compatibility is measured, not claimed: of the 404-title corpus in
[docs/CORPUS.md](docs/CORPUS.md), **399 run**; the remaining rows are game-side
(one game throws inside its own thread, one title exits by itself after 91
painted frames, two never show a frame, one archive is a truncated ZIP).
Per-platform results, the test ledger and known limits are in
[docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) and
[docs/VERIFICATION.md](docs/VERIFICATION.md).

## Design commitments

- **Pure C99, zero dependencies.** No C++, no libc requirement
  (`-DNJ_USE_LIBC=0`), no external decoder libraries.
- **Zero mutable global state.** All state belongs to an `nj_vm`.
  `tools/check_no_statics.sh` fails the build if any object file defines a
  writable symbol.
- **One file to port.** `include/nj2me/nj_port.h` is the entire OS surface; a
  new platform is a new `nj_port`, nothing else. Platform-specific entry points
  live in separate headers (`nj_port_headless.h`, `nj_port_sdl2.h`,
  `nj_port_android.h`, `nj_port_esp32.h`).
- **Correct first, then small.** The interpreter handles the instructions small
  JVMs skip on purpose — `long`, `double`, `synchronized`, `jsr`/`ret` — because
  old games use them.

## Repository layout

```
include/nj2me/      public headers; nj_port.h is the generic porting contract,
                    platform entry points in separate nj_port_*.h headers
src/core/           VM: heap, class loader, interpreter, threads, app, save states
src/midp/           class library: LCDUI, game, RMS, media, M3G, Micro3D, io, util
src/midp/m3g/      M3G geometry, software rasterization and backend submission
src/gfx/            software rasterizer, fonts, PNG/JPEG/GIF codecs
src/zip/            DEFLATE and the ZIP/JAR reader
src/port/           headless, SDL2, Android, libretro, ESP32, web, GLES2
src/runner/         the runner that ties a port to a MIDlet
web/                the bundled browser shell (HTML/CSS/ES modules)
cmake/              ports, runners, optional features and test registration
tests/              assertion-based test programs and fixtures
tools/              build, verification and porting tools
docs/               architecture, porting, compatibility, performance
```

[Maintenance guide](docs/MAINTENANCE.md) · [Release notes](docs/releases/) · [Optimization reports](docs/benchmarks/)

## Documentation

| Document | Contents |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | how the VM, class library and rasterizer fit together |
| [docs/PORTING.md](docs/PORTING.md) | bringing the runtime up on a new board or frontend |
| [docs/WEB.md](docs/WEB.md) | the WebAssembly port: API, persistence, verification |
| [docs/LIBRETRO.md](docs/LIBRETRO.md) | building and using the RetroArch core |
| [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) | what is implemented, what is not, and how titles fail |
| [docs/LIMITATIONS.md](docs/LIMITATIONS.md) | known behavioural limits of the runtime and the libretro core, with evidence |
| [docs/CORPUS.md](docs/CORPUS.md) | the 404-title compatibility corpus, fetched batches and API-linkage scans |
| [docs/PERFORMANCE.md](docs/PERFORMANCE.md) | measured performance, per platform |
| [docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) | per-platform support matrix and known gaps |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | the test ledger: what was run, on which build |
| [docs/notes/2026-12-25-language-support.md](docs/notes/2026-12-25-language-support.md) | desktop, Android and web English localisation: detection, coverage and tests |
| [docs/notes/2026-12-25-port-header-layout.md](docs/notes/2026-12-25-port-header-layout.md) | port headers: generic contract and per-backend entry points |

## Licence

Runtime code is [MIT licensed](LICENSE), with attributed third-party MIT code
covered by the [notice bundle](docs/licenses/third-party-code-MIT.txt). The AMR
fallback uses [Apache-2.0 licensed numeric data](docs/AMR_DATA_LICENSES.md), and
the bundled Liberation Mono / Source Han glyph data keeps its
[SIL OFL 1.1 notices](docs/FONT_LICENSES.md). Codec provenance, source pins and
implementation notes are recorded in
[docs/CODEC_PROVENANCE.md](docs/CODEC_PROVENANCE.md). Game JARs used for testing
are third-party and are not redistributed here.
