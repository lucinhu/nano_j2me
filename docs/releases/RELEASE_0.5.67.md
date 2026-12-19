# nano_j2me 0.5.67

0.5.66 修好了「Vulkan + FSR2 同时开启时 3D 消失」。但在只暴露 Vulkan 1.1 的设备上
（例如 Adreno 725），FSR2 时域放大依然无法启用：移植层的 FSR2 后端要求 Vulkan 1.2
计算设备，日志只打印一次 `FSR2 unavailable … No compatible Vulkan 1.2 compute device`
后回退空间渲染。这一版让 FSR2 在 Vulkan 1.1 设备上也能工作。

## 原有限制

FSR2 的着色器本来就是 Vulkan 1.1 目标：`tools/build_fsr2_sdk.py` 用
`glslangValidator -V --target-env vulkan1.1` 编译并通过 `spirv-val --target-env
vulkan1.1` 校验，AMD 的 `ffx_fsr2_vk.cpp` 也只查询可选的
`VK_KHR_shader_float16_int8` 与 `VK_EXT_subgroup_size_control`，没有 1.2 结构体依赖。
「必须 Vulkan 1.2」是 nano_j2me 自己的 FSR2 设备选择限制，而不是 SDK 的要求。

## 修复

- FSR2 后端接受 **Vulkan 1.1** 计算设备：优先使用 1.2 设备，没有时用 1.1 设备；
  仍要求 FSR2 实际用到的存储图像特性（`shaderStorageImageExtendedFormats`、
  `shaderStorageImageWriteWithoutFormat`）、计算队列、basic+quad 子组操作与
  ≥256 的本地工作组。
- 1.1 设备的特性链改用 `VkPhysicalDeviceShaderFloat16Int8Features`（仅在
  `VK_KHR_shader_float16_int8` 存在且驱动支持时启用 fp16）与可选的
  `VK_EXT_subgroup_size_control`；1.2 设备保持原来的 `VkPhysicalDeviceVulkan12Features`
  路径。fp16 与子组大小控制都不可用时继续用 fp32/默认子组，FSR2 仍可运行。
- 初始化失败时错误信息写明缺少的具体能力（如驱动不支持 Vulkan 1.1、缺少存储图像
  写入、没有计算队列），不再固定归咎于「Vulkan 1.2」。
- 新增 `NJ_FSR2_TRACE=1`（Android 属性 `debug.nj2me.fsr2_trace=1`）输出，会打印
  `FSR2: Vulkan 1.2 device` 或 `FSR2: Vulkan 1.1 fallback device`、设备 API 版本与
  fp16 状态，便于用户反馈时定位。
- 新增回归测试 `test_fsr2_vulkan11`：同一 `test_fsr2` 二进制在
  `NJ_FSR2_FORCE_11=1` 下强制走 1.1 设备路径。

## 验证

- `test_fsr2`：正常路径 `nj_fsr2: Vulkan 1.2 device (api 1.4, fp16 on)`；强制路径
  `nj_fsr2: Vulkan 1.1 fallback device (api 1.4, fp16 on)`；两条路径输出的帧与历史
  校验和完全相同。
- 桌面 `Doom3D`（240×320，2× 时域放大，确定性回放 100/200 帧）：强制 1.1 设备
  路径与正常 1.2 路径逐像素相同，各 32,000+ 次 FSR2 分发，无回退。
- AVD（SwiftShader，设备 API 1.3、CPU 类型、fp16 关闭）：强制执行 1.1 设备路径
  成功创建 FSR2 上下文并持续分发 `240x320 -> 480x640`；该软件驱动产出的时域帧
  不可用，既有「平坦输出自动回退空间渲染」保护会把本次会话切回空间渲染。
- 规范套件 **229/229**、软件套件 218/218、`tools/check_android_java.sh` 33/33、
  `tools/check_no_statics.sh` 通过。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.5.67-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.5.67-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.5.67-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.5.67-x86.apk` | x86 设备 |
| `nj2me-0.5.67-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.5.67-legacy.apk` | ARMv5 老设备（API 5） |
| `nj2me-0.5.67-libretro-cores.zip` | 八个平台的 libretro 核心 |
| `SHA256SUMS-0.5.67.txt` | 全部资产的校验和 |

`versionCode` 为 567，签名与 0.5.50 起各版一致。现代 APK 的系统下限仍为 **API 24**，
老设备继续使用 legacy 包（API 5）。

## 其它

- 开启「Vulkan 3D 面片渲染」和「FSR2 时域放大」后，若日志出现
  `FSR2: Vulkan 1.1 fallback device` 且游戏正常，说明设备走的是 1.1 路径；
  若仍打印 `FSR2 unavailable …`，请把完整的 `nj2me` 日志行发来，错误信息里会
  写明缺少的能力。
- 0.5.66 的「请求 FSR2 但 FSR2 不可用时 GPU 3D 仍能导出」修复保持不变。
