# AMD FidelityFX Super Resolution 2 for Vulkan

This module upsamples an opaque, perspective-rendered 3D frame with AMD's FSR2 2.2.1 context and Vulkan compute pipelines. It keeps a history per context. Composite HUD and other 2D overlays at output resolution after dispatch.

## Build and verify on Linux

```sh
python3 tools/build_fsr2_sdk.py
cmake -S . -B build-fsr2 -DNJ_ENABLE_FSR2=ON -DNJ_BUILD_TESTS=ON
cmake --build build-fsr2 --target test_fsr2
ctest --test-dir build-fsr2 -R '^test_fsr2$' --output-on-failure
```

The SDK builder checks archive SHA-256 values, compiles the official GLSL passes locally and installs the headers and a PIC static library under `.local-tools/debug-runs/fsr2-sdk/install`. Point `NJ_FSR2_SDK_ROOT` to a different prefix if necessary. The passes are compiled and validated with `--target-env vulkan1.1`, so the enabled build requires a Vulkan loader, C++17, and a Vulkan 1.1 compute device that exposes the storage-image features and basic+quad subgroup operations FSR2 uses; a Vulkan 1.2 driver is preferred, while a 1.1 driver enables `VK_KHR_shader_float16_int8` and `VK_EXT_subgroup_size_control` when available. The default `OFF` build provides the same CPU-facing C ABI and reports unavailability at context creation (the message names the missing requirement, and `NJ_FSR2_TRACE=1` / `debug.nj2me.fsr2_trace=1` logs the chosen device path).

[AMD FSR2 2.2.1](https://github.com/GPUOpen-Effects/FidelityFX-FSR2/tree/1680d1edd5c034f88ebbbb793d8b88f8842cf804) is MIT licensed. [Khronos Vulkan-Headers 1.3.250](https://github.com/KhronosGroup/Vulkan-Headers/tree/v1.3.250) supplies the Apache-2.0 headers. The local builder generates SPIR-V permutation headers, adapts Windows-specific C++ helpers, permits device-local unified memory, and matches two GLSL storage-image qualifiers to their SDK image formats. Distributors of builds containing the SDK should include its notices installed under `share/licenses` in the SDK prefix.

## Build for Android arm64

Set `ANDROID_NDK_HOME` to the installed NDK. Use the same NDK and API level for the SDK and the app. With NDK 28 on a Linux host:

```sh
bin="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
work="$PWD/.local-tools/debug-runs/fsr2-arm64"
CXX="$bin/aarch64-linux-android28-clang++" AR="$bin/llvm-ar" \
  python3 tools/build_fsr2_sdk.py --work "$work"
tools/build_android_apk.sh --fsr2-sdk "$work/install" --out build/android-fsr2
```

The signed debug APK is `build/android-fsr2/nj2me.apk`. This variant targets arm64-v8a with minimum API 28 and includes the native libraries and both SDK notices under `assets/licenses/`. For just the native libraries run `tools/build_android.sh --abi arm64-v8a --api 28 --fsr2-sdk "$work/install"`. For Android NDK CMake builds use `ANDROID_ABI=arm64-v8a`, `ANDROID_PLATFORM=android-28`, `ANDROID_STL=c++_shared`, `NJ_ENABLE_FSR2=ON`, and `NJ_FSR2_SDK_ROOT` pointing at that Android SDK prefix. The device must expose the required Vulkan capabilities for a context to be created.

## Build for Android x86_64

The builder cross-compiles for any Android ABI: pass the matching compiler wrapper and
archiver. The generated SPIR-V permutation headers are architecture independent, so the
same GLSL permutation set serves every ABI. For the emulator's x86_64 image with NDK 30:

```sh
bin="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
work="$PWD/.local-tools/debug-runs/fsr2/x86_64"
CXX="$bin/x86_64-linux-android28-clang++" AR="$bin/llvm-ar" \
  python3 tools/build_fsr2_sdk.py --work "$work"
tools/build_android_apk.sh --abi x86_64 --gles2 --vulkan \
  --fsr2-sdk "$work/install" --out build/android-fsr2-x86_64
```

`--fsr2-sdk` pairs the SDK archive with the requested ABI, so the prefix must have been
built for that ABI at API 28 or newer. The validation image ran with `-gpu host`, which
exposes Vulkan 1.3 through gfxstream. If the Vulkan renderer cannot initialize, the app
keeps the selected 2D/GLES2 path and logs the failing stage under the `nj2me` logcat tag.
On Android, `adb shell setprop debug.nj2me.fsr2_trace 1` logs context, bind and dispatch
lines for FSR2; desktop builds use `NJ_FSR2_TRACE=1` instead.

## Frame contract

* Create one context per size and view history. Keep it on one thread. The CPU bridge accepts 32–4096 texels per input axis, with at least one axis of 64 or more for the luminance pyramid. The output may be up to three times the input in each axis (AMD Ultra Performance), within device limits. M3G uses the realized physical sample grid, including SSAA, as the FSR2 output. For example, 2× with SSAA off fits this envelope, while 2× with four-sample SSAA produces a 4× grid and uses native HD geometry followed by the normal SSAA resolve.
* Read the phase jitter with `nj_fsr2_jitter` and apply it to the projection. Pass that same offset to dispatch. Depth is perspective device Z, with zero at the near plane. Motion vectors map each current unjittered sample to its previous position in input pixels, positive Y down. Provide the frame interval in milliseconds and the vertical FOV in radians. Set `reset` for invalid history, scene cuts or discontinuities.
* The CPU call consumes tightly packed top-down ARGB8888, float depth, and interleaved XY float motion. On success it fills a caller-owned output buffer of `ow * oh` opaque ARGB8888 pixels. On failure use the caller's spatial rendering fallback. Recreate the context after a GPU error.
* For direct GPU operation, use the device and queue returned by `nj_fsr2_vk_get_device`. Supply image/view pairs on that device in the layouts specified in `nj_fsr2_vk.h`, with appropriate producer barriers. `nj_fsr2_vk_dispatch` waits for completion and leaves the result on the GPU. Insert a compute-write to consumer-read barrier before reading it in another GPU pass.

The hardware test dispatches a moving triangle across four frames. It checks foreground/background colors and verifies that preserved versus reset history produces different pixels for otherwise identical inputs. A compatible device is required to run it.
