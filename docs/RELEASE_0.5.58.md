# nano_j2me 0.5.58

0.5.57 之后这一版只做一件事：把"放大后的 3D 贴图发糊"补上一档锐化，并让它在
Android 上默认开启。桌面保持关闭，确定性回放的基准与既有资料不变。

## 一、3D 贴图锐化默认开启（Android）

`debug.nj2me.vk_tex_sharp=1` 在 0.5.57 里是 opt-in，现在 Android 上默认开启；
`NJ_VK_TEX_SHARP=0` 或 `debug.nj2me.vk_tex_sharp=0` 可以关掉，桌面默认仍是关。

实现没有新增 pass：材质 flags 的第 5 位让三角形片元在采样后做一次四邻域 unsharp

    c.rgb = clamp(c.rgb + (c.rgb - 0.25 * (左 + 右 + 上 + 下)) * 0.8)

它对 8× 的高清镜面只作用于 3D 面片，2D/HUD 透明叠加层不受影响；与呈现端的
RCAS 风格锐化（0.35 / 半尺寸 0.45）叠加后，3D 贴图边缘不再被双线性放大抹平。

AVD（Goldfish GFXStream、1080x2400、8×、Doom3D、MENU 进入 3D 场景，
同一 APK 只翻开关）：

| `debug.nj2me.vk_tex_sharp` | 60 帧窗口 | 中位 fps |
| --- | ---: | ---: |
| 0 | 8 | 26.68 |
| 1 | 9 | 28.36 |

差值在窗口噪声内，没有可测的帧率代价。桌面 8× 确定性对照（resident）：
帧 120 差 8,667 像素、帧 180 差 417,264 像素（最大通道差 26），灰度边缘能量
1.581 → 1.598（+1.1%）。

## 二、默认组合的端到端数字（AVD）

只开 `debug.nj2me.vk_present_stats` 采集，其余全默认（常驻镜面 + swapchain
直呈 + 半尺寸上传 + 静态帧跳过 + 锐化后处理 + 3D 贴图锐化）：

| 场景 | present 窗口 | 中位 fps | import | blit |
| --- | ---: | ---: | ---: | ---: |
| Doom3D 8×（3D 场景） | 13 | **27.5** | 2.48 ms | 0.83 ms |
| 傲世三国志（2D 标题） | 87 | **183.2** | 0.73 ms | 0.59 ms |

对比 0.5.54 时代同一 AVD 的 Doom3D 8×（GL 上传 + CPU 呈现）约 6.9–10.5 fps，
当前约 2.6–4×；2D 静态标题因为跳过未变化上传，present 只需约 1.3 ms/帧。

## 三、验证

- 桌面 8× 确定性闸门（pixel-art，帧 60/120/180）：
  `846057676cfed67a` / `c65baebe4730fcbe` / `dc5cb60109dd03cb` 不变；
  常驻镜面开启时仍为 `846057676cfed67a` / `b2f32d1c682185d3` / `695e0c5a49938a7f`。
- 测试：GPU 套件 238/238、软件套件 224/224、`check_no_statics` 通过
  （92 个目标文件）、`check_android_java` 通过。
- AVD 验证（与发行包同源码的 x86_64 构建）：不设任何属性启动 Doom3D，
  日志确认 `vulkan: 3D texture sharpening enabled`、`vulkan: resident HD mirror enabled`；
  发行包本身在全新模拟器上 `adb install -r` 后 versionCode=558、可正常启动游戏。

## 四、下载

| 文件 | 说明 |
| --- | --- |
| `nj2me-0.5.58-arm64-v8a.apk` | arm64 通用（软件/GLES2） |
| `nj2me-0.5.58-arm64-v8a-vulkan-fsr2.apk` | arm64 + Vulkan + FSR2 |
| `nj2me-0.5.58-armeabi-v7a.apk` | armv7 通用 |
| `nj2me-0.5.58-x86.apk` | x86 模拟器 |
| `nj2me-0.5.58-x86_64.apk` | x86_64 模拟器（含 Vulkan 直呈） |
| `nj2me-0.5.58-legacy.apk` | 旧设备（minSdk 5） |
| `nj2me-0.5.58-libretro-cores.zip` | 八个 libretro 平台核心 |
| `SHA256SUMS-0.5.58.txt` | 以上文件的校验和 |
