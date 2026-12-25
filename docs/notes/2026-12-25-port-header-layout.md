# Port header split (2026-12-25)

`nj_port.h` is the generic porting contract: the callback table, input/event
types, run options and `nj_run()`/`nj_port_shutdown()`. It no longer declares
entry points for individual backends. Platform-specific declarations moved to
separate public headers:

* `nj_port_headless.h` — in-memory headless port, recording hooks and queue
  helpers;
* `nj_port_sdl2.h` — SDL2 constructors and input helpers;
* `nj_port_android.h` — Android Activity/JNI entry points, window and input
  helpers;
* `nj_port_esp32.h` — ESP32-S3 configuration and constructor;
* `nj_client_sdl2.h` — SDL2 desktop client window/game-loop API;
* `nj_detect.h` — detected-canvas snapping;
* `nj_bindings.h` — the remappable key-slot enum shared by the desktop client
  and ports.

`nj.h` and `nj_client.h` no longer pull in backend entry points. Source files
and tools that use a built-in port include its header explicitly. The Android
port's file-local helper prototypes remain private in its C source; they were
not part of the old public header.

Verification: C and C++ standalone header compilation; default host build and
`ctest` 235/235; an arm64-v8a Android build with NDK 30 and API 21. The ESP32
port source passed a host syntax check; no full ESP-IDF build was run.
