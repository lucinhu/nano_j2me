# 把 Vulkan 后端装进标准 APK 并默认启用

日期：2026-12-03，0.5.65 起生效。

## 背景

[高清档位帧预算拆分](2026-12-03-hd-budget-split.md) 测得 GLES2 默认路径在 8×
时 65 % 的帧时间花在"整镜面颜色+深度在 CPU 与 GPU 之间搬运"上。Vulkan 后端
有驻留高清镜面（`vulkan: resident HD mirror enabled`），能把这条搬运彻底省掉，
此前只在实验性的 arm64 FSR2 增强包里编入，普通用户拿不到。

## 改动

1. `tools/build_android_apks.sh`：四个现代 ABI 的标准 APK 统一加 `--vulkan`；
   Vulkan 的平台下限是 API 24，因此现代 APK 的 `minSdkVersion` 从 21 升到 24
   （legacy ARMv5 包仍为 API 5）。增强包（arm64 + FSR2 + JIT）保持 API 28。
2. `GameActivity.java`：新增 `DEFAULT_VULKAN_3D = 1`，「Vulkan 3D 面片渲染（下次启动）」
   默认显示「请求启用（设备不支持时回退）」；面板仍可手动切回「关闭」。
3. 回退链不变：`nj_vk_renderer_attach` 失败 → 继续用 GLES2 渲染器；原生呈现失败
   → GL 最近邻呈现；再失败 → 软件呈现。因此驱动异常的设备不会比 0.5.64 更差。

## 模拟器实测（Android 16，1080×2400，`-gpu host`，Doom3 标题动画）

| 高清倍率 | 0.5.64 GLES2 | 0.5.65 默认 Vulkan |
| --- | --- | --- |
| 2×（默认） | 59 fps | 60 fps |
| 8× | 7.3 fps | 20–30 fps |

日志（全新安装）：`vulkan: enumerate result=0 count=1`、
`vulkan: device 0 Goldfish GFXStream (NVIDIA GeForce RTX 5080 Laptop GPU) type=2 api=1.3`、
`vulkan: renderer ready on …`、`vulkan: resident HD mirror enabled`、
`3D triangles: Vulkan ready`、`vulkan: present ok #1`，无 EGL/Vulkan 错误。

## 风险与回退

- 真机 Vulkan 驱动差异无法在模拟器覆盖；默认开启后若某设备呈现异常，用户可在
  面板把「Vulkan 3D 面片渲染」切到「关闭」，应用会回到 0.5.64 的 GLES2 路径。
- 现代 APK 需要 Android 7.0+；更老的设备继续提供 legacy 包。
