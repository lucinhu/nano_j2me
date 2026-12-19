# nano_j2me 0.5.66

0.5.65 把 Vulkan 3D 后端装进了每一个现代 APK 并默认启用。用户反馈：在部分设备上，
同时开启「Vulkan 3D 面片渲染」与「FSR2 时域放大」后，3D 场景整个消失，只剩 HUD 和
2D 图层，背景是清屏色。这一版修好了这条路径。

## 根因

0.5.65 在请求 FSR2 时把高清镜面的导出钩子（`mirror.sync`）置空，理由是
「FSR2 在 CPU 上渲染高清帧，GPU 驻留副本不应参与」。但 FSR2 只是一次**请求**：

- 设备不暴露 Vulkan 1.2 计算设备（例如部分 Adreno 驱动）时，FSR2 上下文创建失败；
- 镜面倍率超过 FSR2 的 3× 上限（例如 3× 渲染 + 四采样 = 6×）时同样创建失败；
- 场景不满足时域捕获条件（无深度测试/写入、清屏色不透明等）时回退软件捕获。

以上任一情况都会回退 GPU resident 渲染，而导出钩子已被置空，GPU 画出的 3D 从未
导出回 CPU 呈现缓冲，present 取到的是没有 3D 的旧 CPU 帧。

## 修复

- 高清镜面新增「CPU 最终帧」标记：CPU 光栅器写完整帧后置位，呈现不再用 GPU 副本
  覆盖它；GPU 路径重新绘制该目标时清除标记。
- 高清目标的导出钩子改为**始终安装**，不再因 FSR2 请求而移除；CPU 最终帧上跳过导出。
- 回归测试：`tests/test_m3g_hd.c` 新增两项断言——请求 FSR2 时导出钩子仍在；CPU 最终
  帧不被覆盖、GPU 帧恰好导出一次。

## 验证

桌面（`孤岛余生2` 240×320，3× + 四采样，resident + FSR2，2400 帧确定性回放）：

- 修复前帧 2400 有 65.7% 的像素是纯清屏色；修复后是完整场景（差分 454,233 px，
  mean 47.6），帧 300–2100 逐位不变。
- 非 resident 路径回归：`--fsr2` 开/关的全部采样帧逐像素相同（0 px）。

真机（Redmi Note 12 Turbo，Adreno 725，Android 15，系统仅暴露 Vulkan 1.1）：

- 修复前「孤岛余生2」3D 世界是纯绿色、完全不可见；修复后显示完整 3D 场景；
  「3D 拉力赛」同样正常。
- 该设备上 FSR2 本就无法启用，日志打印一次
  `FSR2 unavailable for …; drawing at native resolution` 后自动走空间渲染，属预期行为。

测试：规范套件 **228/228**、软件套件 218/218、`tools/check_android_java.sh` 33/33、
`tools/check_no_statics.sh` 通过。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.5.66-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.5.66-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.5.66-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.5.66-x86.apk` | x86 设备 |
| `nj2me-0.5.66-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.5.66-legacy.apk` | ARMv5 老设备（API 5） |
| `nj2me-0.5.66-libretro-cores.zip` | 八个平台的 libretro 核心 |
| `SHA256SUMS-0.5.66.txt` | 全部资产的校验和 |

`versionCode` 为 566，签名与 0.5.50 起各版一致。现代 APK 的系统下限仍为 **API 24**，
老设备继续使用 legacy 包（API 5）。

## 其它

- 若你的设备上仍出现 3D 缺失（尤其关闭 FSR2 后依旧），请带上设置面板里
  「Vulkan 3D 面片渲染」的状态与 logcat 中 `nj2me` 标签的 `vulkan:` / `FSR2` 行反馈。
- 0.5.65 起「Vulkan 3D 面片渲染」默认请求启用、初始化失败自动回退 GLES2 的行为不变。
