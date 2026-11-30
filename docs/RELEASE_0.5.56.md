# nano_j2me 0.5.56

这版修正 0.5.55 里一处没有写进接口的假设，并补上能抓住"画面冻结"的回归测试。
0.5.55 的"全屏画布直接呈现"在删除那次 8× 拷贝时，把画布自己的高清镜像交给了
显示端口；对 Vulkan 常驻呈现来说，这不是它接受的输入。

## 一、呈现契约：`hd_present_any_surface`

0.5.55 之后有真机报告（3× 渲染 + FSR2 时域放大）：《孤岛余生2》的人物精灵、
顶部状态面板不显示，《Minecraft》显示异常。模拟器上复现不出——AVD
（Goldfish GFXStream，宿主 RTX 5080）用同样配置跑两种构建，截图逐字节相同；
新加的 `tests/flashdemo` 也证明 FSR2 下画面逐帧更新、没有停在一帧上。

但读码发现 0.5.55 依赖了一条没人保证的性质：`nj_vk_renderer_present_frame()`
只 blit 它自己 adopt 的**屏幕镜像**，并且只上传 `hd_mirror_sync` 报告 touched
的 CPU 帧；把另一块同倍率表面交给它，不在它的契约里。于是把这条契约写进端口：

    /* 非零表示 display_hd 呈现的就是交给它的表面 */
    int hd_present_any_surface;

- headless、SDL2、Android 的 GL 与软件呈现都直接上传传入的帧 → 置 1；
- Vulkan 常驻呈现安装 `hd_present_frame` 时置 0，VM 仍把画布展开进屏幕镜像
  再呈现，即 0.5.54 的老路径。

代价是那次 1:1 拷贝：8× 时实测 6.8 ms/帧，3× 时约 1 ms/帧。桌面 headless 与
SDL2 不受影响，8× 仍是约 2.0 ms/帧（900 帧 2.0 s 上下）。

## 二、滤波素材也省掉第二次放大

0.5.55 最初只对 NEAREST 放开直接呈现，因为担心滤波与"先合成后展开"不可交换。
实际上滤波发生在 `paint()` 把内容画进画布镜像的时候，落盘的已经是滤波后的
像素；回退路径对 k 倍镜像仍是 1:1 行拷贝，所以不透明全屏画布在任何采样下都
逐字节等价。条件已删除：

| 傲世三国志、200 帧、8×、user 时间 | 旧路径 | 直接呈现 |
| --- | ---: | ---: |
| `--asset-filter fsr1` | 3.950 s | **2.820 s** |
| `--asset-filter pixel-art` | 2.617 s | **1.503 s** |
| `--asset-filter nearest` | 0.498 s | 0.493 s |

## 三、回归测试与构建钩子

- `tests/flashdemo`：每 100 ms 重画一整屏不透明画布（灰阶 + 移动白条），
  `tools/check_present_liveness.sh` 要求相隔 10 帧的三次 dump 必须不同、白条
  必须移动。冻结的呈现器在 fps 和逻辑帧缓冲上都看不出问题，这个测试能。
- `tools/build_android.sh` 接受 `NJ_EXTRA_DEFS`，真机 A/B 不必改树。
- 修好 `--no-gles2` 的 Android 构建：`presented:` 标号原本在
  `#if NJ_ANDROID_GLES2` 里，而跳转到它的 `goto` 不在。

## 四、版本与兼容

- `versionCode` 为 556，`versionName` 0.5.56；签名证书与 v0.5.51–v0.5.55 一致，
  可直接覆盖安装。
- 行为上回到 0.5.55 之前的 Vulkan 呈现路径；其余标题（3D、透明画布、非全屏、
  半透明）本来就走老路径。

## 下载与升级

| 设备 | 下载 | 要求 |
| --- | --- | --- |
| 常见 64 位 ARM 手机 | [Android arm64 标准版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-arm64-v8a.apk) | Android 5.0+，软件或 GLES2，默认解释器 |
| 64 位 ARM 手机，需要 JIT、Vulkan 或 AMD FSR2 | [Android arm64 增强版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-arm64-v8a-vulkan-fsr2.apk) | Android 9.0+，FSR2 需要支持 Vulkan 1.2 的设备和兼容的 M3G 场景 |
| 其他 Android 设备及模拟器 | [ARMv7](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-armeabi-v7a.apk) · [x86](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-x86.apk) · [x86_64](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-x86_64.apk) | Android 5.0+，选择对应架构 |
| 早期 ARM 设备 | [Android legacy](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-legacy.apk) | Android API 5+，ARMv5 |
| RetroArch / libretro | [八平台核心](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.56/nj2me-0.5.56-libretro-cores.zip) | Linux x86_64、AArch64、ARMv7，Android arm64、ARMv7、x86_64，Windows x86、x86_64 |

下载全部发行包后，在同一目录运行 `sha256sum -c SHA256SUMS-0.5.56.txt`。

## 发行验证

- 纯软件构建通过 224 项测试；启用 JIT、GLES2、Vulkan 与 FSR2 的构建通过 226 项。
- `tools/check_no_statics.sh`、`tools/check_android_java.sh` 通过；corpus fatal
  gate 为 `fatal 0 / 404, known 2`。
- 逐字节：同一确定性标题 8× 120 帧，直接呈现路径与
  `-DNJ_PRESENT_CANVAS_DIRECT=0` 构建的抽帧完全相同；Doom3 确定性闸门三帧
  `846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047` 不变。
- 新增 `check_present_liveness`：4 个 dump 的白条列依次
  `112/336/504/672`，相邻帧差异远大于阈值。

## 发布包实测

- `nj2me-0.5.56-x86_64.apk`（Android 16 / API 36 模拟器，1080x2400，`-gpu host`）：
  `versionCode=556`、`versionName=0.5.56`，覆盖安装成功。3× 渲染启动
  《傲世三国志－群雄争霸》，`display_init: logical 240x320, window 1080x2400`，
  页面稳定 50+ fps，无 FATAL、无未捕获异常。
- 同一源码的 Vulkan 构建（x86_64，3× + FSR2 预置）：logcat 显示
  `vulkan: renderer ready on Goldfish GFXStream`、`resident HD mirror enabled`、
  `present swapchain 1080x2400`，画面正确；按新契约该后端不再接受画布镜像。

## 已知余量

- 要恢复 Vulkan 上的直接呈现，得先让常驻呈现按传入表面工作（绑定该表面的
  纹理并在其后做 FSR2 上采样），再在真机上验证；在那之前它保持 0。
- 8× 下 paint 的单次展开仍约 2 ms/帧，是单核内存带宽；下一步仍是
  M3.2（GPU 2D quad），见 `docs/notes/2026-11-28-gpu-2d-composition-plan.md`。
