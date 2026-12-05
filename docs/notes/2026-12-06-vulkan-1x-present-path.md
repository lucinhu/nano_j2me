# Vulkan present path at 1x: keep the software presenter

Date: 2026-12-06

## Symptom

With 「Vulkan 3D 面片渲染」 on and 「高清渲染倍率」 1x (no super-sampling), the
game screen stayed black and the app burned CPU in a free-running frame loop.
`logcat` was flooded with

    E BufferQueueProducer: [SurfaceView...] connect: already connected (cur=1 req=2)

about 311,000 times in 10s, and `dumpsys gfxinfo` showed a handful of frames.
Setting `debug.nj2me.vk_present=0` made the same run render normally, which
pointed at the Vulkan presentation path rather than the triangle path.

## Root cause

The Android run thread attaches the Vulkan swapchain presenter whenever the
Vulkan renderer attaches, regardless of the rendering scale
(`src/port/android/nj_port_android.c`, around the `nj_vk_renderer_attach` call).
The MIDP present path only produces an HD companion frame when
`render_quality.scale > 1 || render_quality.ssaa > 1`
(`src/midp/nj_lib_lcdui.c`, `nj_midp_present`). At 1x it calls
`display_present()`, which reaches `android_present_frame(ud, NULL)`; that
function presents the logical screen itself and only uses the native presenter
for `frame != &logical` (`src/port/android/nj_port_android.c`,
`android_present_frame`). So the swapchain sat on the window owning the buffer
queue while every frame went to `ANativeWindow_lock`, which kept failing.
A present that fails does not wait for anything, so the loop spun.

## Fix

- `android_native_present_wanted(port)` = `render_scale > 1 || render_ssaa > 1`
  (with `render_scale` outside 2..8 meaning 1x).
- Both window-change attach (`nj_port_android_set_window`) and run-thread attach
  are gated on it; a 1x port detaches any leftover swapchain and logs
  `vulkan: present path off: 1x frames present in software`.
- The triangle path is unchanged: 1x still renders M3G through the Vulkan
  single-packet path; only presentation stays on the software path.

## Emulator testing: `debug.nj2me.vk_allow_cpu`

The emulator's GPU (SwiftShader) reports a CPU Vulkan device, which the port
skips by design. To exercise the Vulkan path (resident mirror, swapchain
present) on an AVD, `debug.nj2me.vk_allow_cpu=1` (or `NJ_VK_ALLOW_CPU=1`) lets
that device be selected. It is never set on a phone and does not affect a real
GPU. On this workstation `-gpu host` selects the Intel ARL Vulkan device and
crashes, so AVD verification used `-gpu swiftshader_indirect` plus this switch.

## AVD evidence (1080x2400, x86_64 Vulkan APK, doom3.jar)

| configuration | `present ok` | `already connected` | `present path off` | CPU | frames |
|---|---|---|---|---|---|
| 1x, Vulkan on (before fix) | 0 | ~311k/10s | — | busy loop | black |
| 1x, Vulkan on (after fix) | 0 | 0 | 1 | 4-5% | GL/software present, game draws |
| 2x, Vulkan on (after fix) | 8 (log cap) | 0 | 0 | 4% | swapchain present, game draws |
| 1x + SSAA 2, Vulkan on | 8 | 0 | 0 | 4% | HD 2x mirror present |
| 1x rotation (landscape, back) | 0 | 0 | 1 | 5% | software present throughout |
| 2x rotation | 8 | 0 | 0 | 4% | present re-attached |

Screenshots: 1x `/tmp/s1x2.png`, 2x `/tmp/s2x.png`, rotation `/tmp/srot1x.png`,
`/tmp/srot.png`.
