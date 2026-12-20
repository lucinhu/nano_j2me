#!/usr/bin/env python3
"""Every runtime source the desktop build compiles must be in the embedded port.

WHY THIS EXISTS.  cmake/NjEspSources.cmake holds the one shared source list
for both the shipped ESP-IDF component (src/port/esp32/CMakeLists.txt) and the
QEMU test component (tests/embedded/idf/components/nj2me/CMakeLists.txt).
Previously those lists were written out by hand (twice), and a new module was
simply absent from the ESP image: the failure appeared as undefined references
at link time - or worse, as a class library that was silently smaller on the
device.  That is exactly what happened when nj_avcodec.c, nj_mp4.c, the
decoders, the datagram connection and the PIM/Samsung modules were added.

So the shared list is compared here with the desktop CMakeLists.txt and the
check runs in ctest.  A source that is genuinely desktop-only goes in
DESKTOP_ONLY below with a reason; a source missing from the manifest is a
build-breaking omission and fails.  The checker also verifies that both ESP
components consume the manifest rather than falling back to a private list.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DESKTOP_CMAKE = ROOT / "CMakeLists.txt"
SHARED_CMAKE = ROOT / "cmake/NjEspSources.cmake"
ESP_SHIPPED_CMAKE = ROOT / "src/port/esp32/CMakeLists.txt"
ESP_TEST_CMAKE = ROOT / "tests/embedded/idf/components/nj2me/CMakeLists.txt"
ESP_COMPONENTS = (("shipped ESP component", ESP_SHIPPED_CMAKE),
                  ("embedded test component", ESP_TEST_CMAKE))

# Runtime sources the shared ESP manifest deliberately does not carry, with
# the reason.  The shipped component can still name an extra source outside
# the manifest; these are the desktop units the QEMU image does not need.
DESKTOP_ONLY = {
    "src/runner/nj_run.c": "the QEMU image uses the VM API directly; the shipped component links the runner for example_main",
    "src/core/nj_save.c": "VM snapshots: the runner's --save-state/--load-state",
    "src/port/common/nj_system_amr.c": "host system AMR discovery; embedded builds set NJ_ENABLE_SYSTEM_AMR=0 and retain the built-in decoder",
    "src/core/nj_detect.c": "handset/device-profile detection, used by the runner",
    "src/gfx/nj_ttf.c": "TrueType rasteriser; the device build uses the bitmap faces (NJ_ENABLE_TTF=0 there)",
    "src/gfx/nj_font_ttf.c": "the TrueType face glue for the same switch",
    "src/client/nj_library.c": "the desktop client's games library: scans a games directory, probes JARs, decodes icons; a device has no library window",
    "src/client/nj_client_config.c": "the desktop client's settings file (XDG paths, client.conf); a device has its own settings storage",
    "src/client/nj_client_ui.c": "the desktop client's launcher/browser/settings UI model; only the SDL2 client window draws it",
    "src/port/posix/nj_sdl2_client.c": "the SDL2 client's window and game loop; the device image has no desktop window or library",
}


def desktop_sources():
    text = DESKTOP_CMAKE.read_text(encoding="utf-8")
    start = text.index("set(NJ_SOURCES")
    end = text.index("\n)", start)
    return sorted(set(re.findall(r"src/[A-Za-z0-9_/]+\.c", text[start:end])))


def shared_sources():
    text = SHARED_CMAKE.read_text(encoding="utf-8")
    start = text.index("set(NJ_EMBEDDED_SOURCES")
    end = text.index("\n)", start)
    found = re.findall(r"\$\{NJ_ROOT\}/(src/[A-Za-z0-9_/]+\.c)", text[start:end])
    return found


def main():
    desktop = desktop_sources()
    manifest = shared_sources()
    esp = set(manifest)
    problems = []
    seen = set()
    for src in manifest:
        if src in seen:
            problems.append(f"{src} (listed more than once)")
        seen.add(src)
        if not (ROOT / src).exists():
            problems.append(f"{src} (missing on disk)")

    for src in desktop:
        if src in esp:
            continue
        if src in DESKTOP_ONLY:
            continue
        problems.append(f"{src} (desktop source missing from the shared manifest)")

    # The reverse direction matters too, for the shared runtime only: a source
    # the ESP list names that the desktop build does not is either a typo or a
    # file that no longer exists.  src/port/* is per-platform on purpose (the
    # ESP image names its own port, the desktop build does not).
    desktop_set = set(desktop)
    for src in sorted(esp - desktop_set):
        problems.append(f"{src} (in the shared manifest, not the desktop build)")

    # Both components must consume the manifest.  Without this, a component
    # could keep an inline source list that happens to be complete today and
    # silently diverge from the other one tomorrow.
    for label, path in ESP_COMPONENTS:
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT)
        if "include(\"${NJ_ROOT}/cmake/NjEspSources.cmake\")" not in text:
            problems.append(f"{label} ({rel}) does not include cmake/NjEspSources.cmake")
        for var in ("NJ_EMBEDDED_SOURCES", "NJ_EMBEDDED_INCLUDE_DIRS",
                    "NJ_EMBEDDED_COMPILE_DEFINITIONS"):
            if "${" + var + "}" not in text:
                problems.append(f"{label} ({rel}) does not use ${{{var}}}")

    if "nj_port_esp32.c" not in ESP_SHIPPED_CMAKE.read_text(encoding="utf-8"):
        problems.append(f"shipped ESP component ({ESP_SHIPPED_CMAKE.relative_to(ROOT)}) "
                        "does not name nj_port_esp32.c")
    if "src/runner/nj_run.c" not in ESP_SHIPPED_CMAKE.read_text(encoding="utf-8"):
        problems.append(f"shipped ESP component ({ESP_SHIPPED_CMAKE.relative_to(ROOT)}) "
                        "does not name src/runner/nj_run.c")
    test_text = ESP_TEST_CMAKE.read_text(encoding="utf-8")
    for required in ("nj_port_esp32.c", "nj_port_bare.c"):
        if required not in test_text:
            problems.append(f"embedded test component ({ESP_TEST_CMAKE.relative_to(ROOT)}) "
                            f"does not name {required}")

    if problems:
        print("embedded port source list is out of date:")
        for p in problems:
            print(f"  {p}")
        print()
        print(f"keep {SHARED_CMAKE.relative_to(ROOT)} and both ESP component")
        print("CMakeLists.txt on the shared list (or, for a genuinely desktop-only")
        print("unit, add it to DESKTOP_ONLY in this script with a reason).")
        return 1
    print(f"ok: {len(esp)} shared embedded sources in {len(ESP_COMPONENTS)} components, "
          f"{len(desktop)} desktop sources, {len(DESKTOP_ONLY)} documented "
          "desktop-only unit(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
