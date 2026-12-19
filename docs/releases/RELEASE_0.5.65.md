# nano_j2me 0.5.65

0.5.64 之后的这一版把 Vulkan 3D 后端装进了每一个现代 APK，并在支持的设备上默认启用：
高清 4×–8× 的三维场景不再把整幅镜面颜色与深度搬回 CPU，帧率提升约 2–4 倍。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.5.65-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.5.65-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.5.65-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.5.65-x86.apk` | x86 设备 |
| `nj2me-0.5.65-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.5.65-legacy.apk` | ARMv5 老设备（API 5） |
| `nj2me-0.5.65-libretro-cores.zip` | 八个平台的 libretro 核心 |
| `SHA256SUMS-0.5.65.txt` | 全部资产的校验和 |

`versionCode` 为 565，签名与 0.5.50 起各版一致。现代 APK 的系统下限从 API 21
提高到 **API 24**（Vulkan 的平台要求），老设备仍可用 legacy 包（API 5）。

## Vulkan 3D 后端默认启用

- 所有现代 APK 现在都编入了 Vulkan 3D 面片渲染与驻留高清镜面；面板
  「Vulkan 3D 面片渲染」默认显示为「请求启用（设备不支持时回退）」。
- 初始化失败会自动退回原来的 GLES2 渲染器；呈现失败会依次退回 GL 呈现与
  软件呈现，因此不支持 Vulkan 的设备行为与 0.5.64 一致。
- 想手工关闭时，把该行切到「关闭」即可。

模拟器实测（Android 16，1080×2400，`-gpu host`，Doom3 标题动画）：

| 高清倍率 | 0.5.64（GLES2） | 0.5.65 默认（Vulkan） |
| --- | --- | --- |
| 2×（默认） | 59 fps | 60 fps |
| 8× | 7.3 fps | 20–30 fps |

## 其它

- 字体：高清 2×–8× 下都是物理字形栅格化，且与「高清素材采样」滤镜无关
  （0.5.61 起）。
- 高清面片按批提交、GL 最近邻呈现默认等 0.5.63/0.5.64 的改动保持不变。

## 发行验证

- GPU 测试套件 238/238、软件套件 224/224、`tools/check_android_java.sh` 33/33。
- 发布资产逐个重新下载并 `sha256sum -c` 通过。
- 模拟器：全新安装默认即 Vulkan（日志 `vulkan: renderer ready on …`、
  `vulkan: resident HD mirror enabled`、`3D triangles: Vulkan ready`），
  2× 60 fps、8× 20–30 fps，无 EGL/Vulkan 错误。
- 细节见 [高清档位帧预算拆分](../notes/2026-12-03-hd-budget-split.md) 与
  [Android Vulkan / FSR2 记录](../notes/2026-11-27-android-vulkan-fsr2.md)。

## 发布包实测

- 从 Release 重新下载全部 7 个资产并 `sha256sum -c`：全部通过。
- 在 Android 16 模拟器（1080×2400，`-gpu host`）上全新安装
  `nj2me-0.5.65-x86_64.apk`：面板默认显示「高清渲染倍率：2×」与
  「Vulkan 3D 面片渲染：请求启用（设备不支持时回退）」。
- 启动日志：`vulkan: renderer ready on Goldfish GFXStream (NVIDIA GeForce RTX 5080 Laptop GPU)`、
  `vulkan: resident HD mirror enabled`、`3D triangles: Vulkan ready`、
  `vulkan: present ok #1`；无 FATAL / EGL 错误。
- 帧率（Doom3 标题动画）：2× 60 fps；8× 20–30 fps（0.5.64 GLES2 为 7.3 fps）。
