<p align="center">
  <img src="data/nj2me.png" width="112" alt="nano_j2me 图标">
</p>

<h1 align="center">nano_j2me</h1>

<p align="center">
  <strong>用可移植 C99 编写的完整 J2ME 运行时——支持桌面、Android、浏览器和小型嵌入式设备。</strong>
</p>

<p align="center">
  <a href="https://github.com/lucinhu/nano_j2me/releases/latest"><img src="https://img.shields.io/github/v/release/lucinhu/nano_j2me?sort=semver&label=release&color=blue" alt="最新版本"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue" alt="MIT 许可证"></a>
  <a href="docs/VERIFICATION.md"><img src="https://img.shields.io/badge/ctest-235%20passing-brightgreen" alt="235 个测试通过"></a>
  <a href="tools/run_sanitized_tests.sh"><img src="https://img.shields.io/badge/sanitized-ASan%20%2B%20UBSan%20%2B%20LSan-brightgreen" alt="sanitized"></a>
  <a href="#设计承诺"><img src="https://img.shields.io/badge/C99-no%20dependencies-informational" alt="C99，零依赖"></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20Android%20%7C%20Web%20%7C%20libretro%20%7C%20ESP32-blue" alt="支持平台">
  <img src="https://img.shields.io/badge/interface-English%20%7C%20%E4%B8%AD%E6%96%87-informational" alt="支持英文和中文界面">
</p>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
</p>

这是一个用可移植 C99 编写的 J2ME（CLDC 1.1 / MIDP 2.0）运行时。它能在 PC、手机、
单片机和网页浏览器上运行专为功能手机编写的 `.jar` 游戏。各平台共用同一套运行时，
每个平台只需提供一份小巧的 `nj_port` 移植层。

**快速跳转：** [为什么选择 nano_j2me？](#为什么选择-nano_j2me) · [截图](#截图) · [界面语言](#界面语言) · [平台](#平台) · [文档](#文档)

> **AI 驱动开发。** 从设计、实现到调试和验证，本项目的整个开发流程均由
> DeepSeek Harness 中的 DeepSeek 编程模型完成。感谢 **DeepSeek**。
>
> **立即体验：**[网页模拟器](https://lucinhu.github.io/nano_j2me/) ·
> [ESP32-S31（Korvo）移植版](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) ·
> [最新版本](https://github.com/lucinhu/nano_j2me/releases/latest)

## 为什么选择 nano_j2me？

- **完整运行时，而非子集。** 支持 CLDC 1.1 字节码与语言特性（包括 `long`、`double`、
  异常、`synchronized` 和 `jsr`/`ret`）、MIDP 2.0 的 LCDUI 与游戏 API，以及 RMS、JSR 75
  文件、JSR 135 媒体、JSR 184 M3G、Mascot Capsule Micro3D、Vodafone V10 J3D、
  JSR 226 M2G（SVG 图像、DOM/SVG、动画器）、JSR 82 蓝牙发现和 JSR 256 传感器。
- **零依赖。** 只需要 `cc` 和 CMake，不需要 C++、JVM，裸机环境也不需要 libc；同样不
  依赖 zlib、libpng、libjpeg——DEFLATE、PNG、JPEG、GIF、WAV、AMR-NB、MP3、MIDI、
  H.263 和 MPEG-4 Part 2 全部内置实现。
- **游戏实际用到的厂商 API，按真实语义实现。** Nokia UI 扩展（`MultipointTouch`、
  `CanvasItem` 叠加层、`FullCanvas`，以及剪贴板、指示器、通知和手势接口）、Siemens
  `com.siemens.mp.*` 的游戏、2D、I/O、媒体、短信和图像类、Vodafone `DeviceControl`、
  声音封装与 J3D 兼容类、RIM/BlackBerry `Application` 及监听接口、Samsung `AudioClip`、Sprint PCS
  运营商媒体封装、Motorola 振动器、Immersion VibeTonz 兼容桩、JSR-177 `pki`
  证书与异常链接接口、JSR-82 蓝牙状态与接口调用，以及 JSR-75 文件大小接口，均按
  现有游戏的链接需求补齐。当模拟机型不具备相应硬件（如振动马达、运营商音频）时，
  相关调用会在文档中注明为空操作，而不是伪装成功。
- **完整的多点触控。** Android APK、libretro 核心和无头运行器均支持多点触控：
  使用 Nokia `MultipointTouch` API 的游戏能够完整识别多指触摸，而 MIDP
  `Canvas` 的指针事件仍只归属于第一根手指——这一行为已通过 libretro ABI 的端到端
  测试（`check_libretro_multitouch`）验证。
- **小巧，易于嵌入。** 与操作系统相关的代码全部集中在一份 `nj_port` 实现中（约
  十个回调）。运行时没有任何可写全局状态；同一进程可同时运行多个 VM，
  `nj_vm_destroy()` 会返回其释放的字节数。
- **内置作弊功能。** libretro 核心接受针对已暴露 Java arena 的
  `<arena 偏移>:<十六进制字节>` 作弊码，并在每帧重新写入（偏移可由前端作弊搜索
  获得）。Android APK 使用同一套引擎，其游戏内面板既能编辑作弊码，也能**搜索数值**、
  缩小候选列表，还能按控制变量法进行**变化搜索**（先记录基线，再保留发生变化、
  保持不变、增大或减小的地址），并一键生成作弊码，可选择持续生效或只写入一次。
  两端使用相同的文件格式。详见[作弊说明](docs/notes/2026-11-19-android-cheat-editor.md)、
  [搜索说明](docs/notes/2026-11-19-cheat-search.md) 与
  [变化搜索说明](docs/notes/2026-11-22-cheat-change-search.md)。
- **双语界面。** 桌面客户端、两代 Android 应用和内置网页外壳都提供完整的简体中文与
  英文界面，可自动选择，也可在应用内切换。详见[界面语言](#界面语言)。
- **结果可验证。** `ctest` 中的 235 个测试全部通过；在仓库自带的 404 款游戏兼容性
  语料中，399 款可以运行（其余 5 款均为游戏自身原因：1 款在自己的线程中抛出异常，
  1 款绘制 91 帧后自行退出，2 款不显示画面，1 款为截断的 ZIP）。另有 646 款已抓取
  游戏，使实测可运行的游戏总数达到 1036 款。此外，还有一批 808 款已抓取游戏完成了
  启动与链接扫描，未发现缺失的类、方法或字段。全部实测语料也在 ASan+UBSan 构建下
  运行，未出现任何 sanitizer 报告；下文每一项说法都有测试、检查脚本或可回放的记录
  作为依据。

## 截图

**桌面端（SDL2）**：游戏画面，以及移植层自行绘制的十二键手机键盘。

<p>
<img src="docs/images/readme-sdl2-1942.png" width="240" height="320" alt="1942 空战英雄进行中，带屏幕键盘">
<img src="docs/images/readme-sdl2-xianjian.png" width="240" height="320" alt="仙剑奇侠传：客栈场景与对话框">
<img src="docs/images/readme-sdl2-aoe.png" width="240" height="320" alt="三国志：燃烧战场风格的标题菜单">
</p>

**桌面客户端**：不传入 JAR 参数启动 SDL2 版本时，会打开一个游戏库窗口。游戏图标和
名称直接来自 MIDlet 清单，支持搜索、最近游玩、收藏、按键重映射和设置页。

<p>
<img src="docs/images/readme-desktop-client.png" width="480" height="360" alt="nano_j2me 桌面客户端游戏库窗口">
<img src="docs/images/readme-client-settings.png" width="360" height="270" alt="客户端设置页">
</p>

**网页版（WebAssembly）**：同一个运行时的 Emscripten 模块，外加一个零依赖的网页
外壳。拖入 `.jar` 即可游玩，可使用键盘或屏幕键盘操作，支持声音，每款游戏提供三个
存档点，所有数据均保存在本地 IndexedDB 中。页面是 PWA，可从地址栏安装，安装后离线
也能打开；引擎缓存完成后，已导入的游戏在断网时仍可启动（游戏库页脚会显示“离线可用”）。

<p>
<img src="docs/images/readme-web-library.png" width="330" alt="网页外壳导入 JAR 后的游戏库">
<img src="docs/images/readme-web-game.png" width="330" alt="浏览器中运行的蹦球传说">
<img src="docs/images/readme-web-panel.png" width="330" alt="带存档与设置的游戏内面板">
</p>

**Android、RetroArch 与 ESP32-S31**：同一套运行时分别用于 Android 启动器、
libretro 核心和真实的 240 MHz Xtensa 芯片。

<p>
<img src="docs/images/readme-android-launcher.png" width="200" height="400" alt="Nano J2ME 启动器，列出四个游戏">
<img src="docs/images/readme-android-game.png" width="200" height="400" alt="Android 上的 1942 空战英雄与浮动键盘">
<img src="docs/images/readme-retroarch.png" width="270" height="360" alt="RetroArch 加载 nano_j2me 核心">
<img src="docs/images/esp-emu-1942-menu.png" width="180" height="240" alt="模拟的 ESP32-S31 上运行的 1942 空战英雄">
</p>

**3D 与视频**：JSR 184 M3G（Minecraft PE）、Mascot Capsule Micro3D，以及一段
带 AMR-NB 音轨的 MPEG-4 片头视频。

<p>
<img src="docs/images/readme-minecraft.png" width="240" height="320" alt="Minecraft PE：生成的世界、云和水">
<img src="docs/images/readme-movie-1942.png" width="240" height="320" alt="1942 空战英雄的 MPEG-4 片头视频">
<img src="docs/images/dmc-micro3d-combat.png" width="240" height="320" alt="鬼泣 3D 任务战斗，由 Micro3D 渲染">
<img src="docs/images/gof-micro3d-flight.png" width="240" height="320" alt="浴火银河飞行场景，由 Micro3D 渲染">
</p>

## 放大与高清渲染

下面四幅图取自《孤岛余生2：时间之谜》同一帧的同一块 90×100 逻辑区域（游戏逻辑
分辨率为 240×320）。**关闭放大（1×）** 是未放大的帧缓冲；**2× 内部渲染** 和
**4× 内部渲染** 通过 `--render-scale` 在 480×640、960×1280 下重绘 M3G 几何与
  纹理；**FSR1 4×** 是 GLES2 显示滤镜，把同一 1× 帧放大到 960×1280 窗口，游戏
本身仍按 240×320 渲染。低分辨率画面已放大，以便按相同尺寸并排比较。

<p>
<img src="docs/images/upscale-island-compare.png" width="600" alt="孤岛余生2：关闭放大（1×）、2×/4× 内部渲染与 FSR1 4× 的同区域对照">
</p>

FSR2 要求 M3G 绘制使用标准透视投影，执行完整的颜色和深度清除、写入深度，且片元
完全不透明。《孤岛余生2》的等距精灵没有深度，不满足条件，因此会回退到空间高清
路径。下面三幅图分别展示《毁灭战士3》关闭放大（1×）、2× 内部渲染和 2× FSR2
（Vulkan 构建）的效果；1× 画面已放大后参与比较。

<p>
<img src="docs/images/upscale-doom3-compare.png" width="900" alt="毁灭战士3：关闭放大（1×）、2× 内部渲染、2× FSR2 的同区域对照">
</p>

| 开关 | 作用 | 本页示例 |
|---|---|---|
| `--render-scale N` | 以 N 倍物理分辨率重绘几何和纹理（1–8×；240×320 在 8× 为 1920×2560） | 2×、4× 面板 |
| `--graphics gles2 --scale 4 --upscale fsr --upscale-scale 4` | FSR1 窗口/显示滤镜；游戏仍按逻辑分辨率渲染 | 孤岛余生2，FSR1 4× |
| `--fsr2 --render-scale 2` | 对符合条件的 M3G 场景做 AMD FSR2 2.2.1 时域重建，内部倍率 2×–3×；更高倍率或不符合条件的绘制回退到空间高清 | 毁灭战士3，2× FSR2 |
| `--subdivide` | 在高清绘制时把符合条件的 M3G 不透明面片一分为四；仅对满足混合模式、透明度和深度条件的面片生效 | 本页场景没有可见差异，是否生效取决于游戏场景 |

全部选项、构建步骤与画质数据见 [docs/UPSCALING.md](docs/UPSCALING.md)；FSR2 SDK 与
Vulkan 构建说明见 [src/port/fsr2/README.md](src/port/fsr2/README.md)。

## 平台

| 平台 | 提供内容 |
|---|---|
| **Linux** x86_64 / aarch64 | 命令行运行器和 SDL2 桌面客户端；最低支持 glibc 2.17 |
| **Windows** x86_64 | `nj2me.exe`（mingw-w64）：命令行运行器与同一套游戏库客户端，支持 UTF-8 路径，已在 Wine 下验证 |
| **Android 5.0+** | 发布版本按 ABI 分别打包（arm64-v8a / armeabi-v7a / x86 / x86_64）：包含启动器、浮动键盘、**蓝牙与有线手柄及逐键映射**（游戏内面板 → 手柄映射；十字键和左摇杆固定对应方向键）、AAudio/OpenSL ES 声音，并**默认开启 GLES2 硬件加速**（M3G 三角形/光栅化路径，可在面板中切回软件渲染）；本地可用 `tools/build_android.sh` 生成通用 APK。**Android 2.x–4.4 的旧设备请使用下方的 legacy 版**（标准 APK 要求 Android 5.0+）。 |
| **Android 2.x 旧版** | ARMv5 `armeabi` 版本，搭配轻量启动器，minSdk 5，兼容 Android 2.x 及更早设备；仅支持软件渲染——见 [docs/ANDROID_LEGACY.md](docs/ANDROID_LEGACY.md) |
| **网页浏览器** | Emscripten 模块与零依赖的 ES 模块外壳，支持多指触控画布与屏幕按键点按——[在线演示](https://lucinhu.github.io/nano_j2me/)，见 [docs/WEB.md](docs/WEB.md) |
| **RetroArch / libretro** | Linux（x86_64、aarch64、armv7）和 Android（arm64、armv7、x86_64）原生核心 |
| **ESP32-S31** | 在 ESP-IDF 开发板上提供完整运行时和 MIDlet（VM 需要 PSRAM）；Korvo 开发板移植版见 [lucinhu/esp32s31-korvo-nano-j2me](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) |
| **无头（headless）** | 测试套件使用的参考移植层，也适合嵌入和 CI |

在 Arch Linux 上，可通过 AUR 安装桌面客户端、静态库和头文件、libretro 核心以及
桌面入口：

```sh
yay -S nano-j2me        # 发布版；nano-j2me-git 跟踪 master
```

## 界面语言

桌面客户端、Android 标准版与旧版，以及内置网页外壳，均提供 **简体中文** 和 **English**
界面。

| 平台 | 语言设置方式 |
|---|---|
| **桌面客户端** | 在 **设置 → 语言** 中选择 **自动**、**中文** 或 **English**。自动模式会依次检查 `LC_ALL`、`LC_MESSAGES` 和 `LANG`：`C`/`POSIX` 或非中文 locale 使用英文，未设置 locale 时默认使用中文。 |
| **Android** | 跟随系统语言：系统语言以 `zh` 开头时显示中文，否则显示英文。 |
| **网页版** | 使用已保存的语言选择；首次访问时根据浏览器语言决定，并在游戏库标题栏提供 **中文 / English** 一键切换。选择会保存在 `localStorage` 中。 |

网页外壳的 manifest 名称与页面初始标题不预设语言；页面 `<head>` 中的一小段
启动脚本会在样式表加载前设置文档语言和页面标题。实现细节与验证证据见
[语言支持说明](docs/notes/2026-12-25-language-support.md)；桌面端和 Android 的翻译
分别位于各自的界面源码中，网页外壳的两张翻译表位于 `web/js/i18n.js`。

## 构建

原生构建检测到 Python 3.8+ 时，默认生成[原创 MIT 音色库](docs/GM_BANK.md)；传入
`-DNJ_MIDI_GM=OFF` 可保留轻量合成器。交叉编译默认使用轻量版，传入
`-DNJ_MIDI_GM=ON` 可启用完整音色库。

```sh
cmake -S . -B build -G Ninja
cmake --build build          # 几秒即可完成，无需额外依赖
```

检测到 SDL2 时，`build/nj2me` 是 SDL2 桌面客户端，否则是命令行运行器。libretro
核心默认输出到 `build/libretro/nano_j2me_libretro.so`，可用
`-DNJ_BUILD_LIBRETRO=OFF` 关闭。

运行测试套件前，需要先生成一次测试数据（需要 JDK 和 Pillow，数据约 1 MB，可随时
重新生成）：

```sh
cmake --build build --target nj_fixtures
ctest --test-dir build --output-on-failure     # 235 个测试
```

测试数据生成是独立步骤，这样普通的 `cmake --build` 只负责编译，既不联网也不需要
Java。传入 `-DNJ_GENERATE_FIXTURES=ON` 可让它在构建时自动运行。

## 运行游戏

```sh
build/nj2me game.jar                    # SDL2 客户端，或命令行运行器
build/nj2me                             # 不带 JAR 参数：游戏库窗口
build/nj2me --port headless --dump-frames out/ game.jar
```

键盘布局：方向键对应手机方向键，`Enter`/`Space` 为确认键，`F1`/`F2` 为左右软键，
`Backspace` 为清除键，数字键与 `*`/`#` 对应手机键盘，`F12`/`Tab` 切换屏幕键盘，
`F11` 切换全屏，`F10` 返回游戏库。实体手柄可直接作为主要输入设备使用。文本可使用
TrueType 字体显示，替代内置点阵字体（`--font <ttf>`）；字体文件损坏时只会告警，
不会导致运行失败。

Android 上，蓝牙或有线手柄同样无需额外配置即可使用。在游戏内面板的**手柄映射**
中，可以把每个面键、肩键、扳机、Start/Select 和扩展按键映射到任意手机按键；
十字键和左摇杆固定对应四个方向键，设为“不映射”的按键会被有意忽略。

Android 标准版可在游戏内打开 **≡ → 画面 → 屏幕方向**。默认根据游戏画面比例选择
方向，也可跟随系统，或固定为横屏、反向横屏、竖屏、反向竖屏。设置立即生效，并按
每款游戏单独保存。旋转时游戏继续运行，游戏分辨率保持不变，虚拟按键随窗口调整。

在 Android 游戏库的 **⋮ → 按键布局** 中调整好按键、透明度和画面后点击 **保存**，
所有未单独设置的游戏都会沿用这套默认布局。使用实体手柄时，可选择
**布局 → 自定义** 清空虚拟按键后再保存。未手动调整画面时，游戏会按自身分辨率
自动适配。

在游戏内打开 **≡ → 调整画面和按键**，直接保存只会影响当前游戏。选择
**布局 → 设为默认布局** 可将当前设置设为其他游戏共用的默认布局。要撤销当前游戏的
独立按键和画面设置，选择 **布局 → 跟随默认布局**；游戏存档和屏幕方向会保留。

有些游戏会检测自己运行在哪款手机上；内置设备档案可以像真机一样回应这些查询，
包括设备身份属性：

```sh
build/nj2me --list-devices
build/nj2me --device nokia6230 game.jar
build/nj2me --prop microedition.platform=Nokia6230/05.50 game.jar
```

## 网页版（WebAssembly）

同一套运行时可通过 Emscripten 编译为 WebAssembly。内置网页外壳提供简体中文和英文
界面（见[界面语言](#界面语言)）。在线演示由
[web-demo 工作流](.github/workflows/web-demo.yml) 自动发布到
<https://lucinhu.github.io/nano_j2me/>（每次部署后，该工作流还会用无头 Firefox
打开线上地址，确认 wasm 引擎能够启动）：

[![Web demo](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml/badge.svg)](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml)

无需服务器端模拟，也不使用 pthreads：解释器通过 `requestAnimationFrame` 每帧运行
一次，并由虚拟时钟推进；因此任何静态文件服务器都可以使用，导入的游戏也始终不会
离开浏览器。

```sh
tools/emsdk_setup.sh                    # 只需一次：把 SDK 装进 .local-tools/
tools/build_web.sh                      # -> build/web/（外壳 + nj2me.js + nj2me.wasm）
python3 -m http.server -d build/web 8000
```

打开 `http://localhost:8000/`，拖入 `.jar` 即可游玩，也可以从 http(s) 链接导入（远端
需允许 CORS）。游戏支持键盘、屏幕虚拟键盘和标准手柄（Gamepad API）。在工具面板中，
可将帧率上限设为显示器刷新率（不限帧）或 60/30/24/20/15 fps（默认 30 fps，对应
老式 J2ME 手机的出帧节奏；设置立即生效并按游戏记忆），从而避免游戏在高刷新率屏幕上
运行过快；游戏速度（100%/150%/200%）也会按游戏分别记忆。工具面板还提供「设备档案」
选择（自动或五款经典手机），同样按游戏记忆；所选档案会在下次启动时回应游戏对手机
身份的系统属性查询，不改变屏幕尺寸。工具面板还支持把 8 个游戏动作
（方向、开火、左右软键、清除）重映射到任意键盘按键，绑定随游戏记录保存，刷新后仍然
有效。一个 JAR 中包含多个 MIDlet 时，也可以在工具面板中选择要启动的 MIDlet。游戏若
出现在[403 款游戏的完整语料审计](docs/WEB.md#full-corpus-audit-403-titles)中，卡片会
显示审计结果：绿色「已验证」，或琥珀色警告并附上原因（如需要更大内存、前 90 帧黑屏、
浏览器不支持等）。

网页外壳使用 IndexedDB 保存游戏库（支持搜索、排序和收藏筛选）、存档文件，以及每款
游戏最多三个存档点。存档点会记录保存时的画面缩略图，可自定义名称，刷新后名称仍保留，
并作为导出文件名的前缀；存档点可导出为 `.njst` 文件，也可重新导入。游戏库顶部的
「继续上次游玩」卡片可直接打开最近玩过的游戏；开启「退出时自动保存」和「启动时自动
读取最近存档」后，可以从上次进度继续（工具面板中提供可读取或清除的自动存档行）。
重新导入同一个 JAR 时只刷新包元数据，上述按游戏保存的选择保持不变。
页面带有 manifest 和 service worker，首次访问后即可安装为应用，断网时也能打开
（引擎也会一并缓存）。

JavaScript 与 C 之间的接口、持久化目录布局和限制见 [docs/WEB.md](docs/WEB.md)。验证
脚本 `tools/check_web.sh --all` 会运行 Node API 测试、42 款游戏的语料测试和真实 Firefox
页面测试；`tools/check_web.sh --sweep` 会审计全部 403 款游戏；`tools/check_web.sh --live`
还会用无头 Firefox 打开线上演示，实际运行一个 JAR。对于内存吃紧的游戏，可以在游戏内
工具面板中调高 Java 堆（内存不足的错误浮层还提供「以 64 MB 重启」的一键重试）。屏幕
尺寸预设（176×208、176×220、128×160、320×240）会在下次启动时切换模拟设备的画布
大小，并按游戏分别记忆。工具面板还会显示实时引擎计数（堆用量、帧数、绘制次数、
GC 次数、字节码速率），便于排查问题。

## 其他构建

```sh
tools/build_android.sh                  # Android APK（标准版）
tools/build_android_apks.sh             # Android 按 ABI 发布 APK + SHA256SUMS
tools/build_android_legacy.sh           # Android 2.x 旧版 APK
tools/build_windows.sh                  # Windows x86_64 zip（自动下载 SDL2/mingw）
tools/build_libretro_cores.sh --list    # 交叉编译 libretro 核心
```

在 RetroArch 中加载 **Mobile - J2ME (nano_j2me)** 核心，然后选择要玩的 `.jar`；
操控方式、核心选项和存档位置见 [docs/LIBRETRO.md](docs/LIBRETRO.md)、
[docs/SAVE_SLOTS.md](docs/SAVE_SLOTS.md) 和 [docs/REWIND.md](docs/REWIND.md)。
ESP32-S31 见 [docs/PORTING.md](docs/PORTING.md) 和 `tests/embedded/idf/`；该移植层
使用 `tools/run_esp_emulator.sh` 在乐鑫的 `esp-emu` 中验证。可直接烧录的 Korvo
开发板移植版见 [lucinhu/esp32s31-korvo-nano-j2me](https://github.com/lucinhu/esp32s31-korvo-nano-j2me)。

除 Android 发布 APK 外，可选加速默认关闭（发布 APK 已构建并默认启用 GLES2 后端，
见[加速说明](docs/notes/2026-11-22-android-gles2-default.md)）。可选加速包括移植层的
GLES2 二维后端及 M3G/Micro3D fragment 路径（`NJ_BUILD_GLES2_ACCEL=ON`，见
[docs/GLES2_BACKEND.md](docs/GLES2_BACKEND.md) 与 [docs/GLES2_3D.md](docs/GLES2_3D.md)），
以及 RV32、ARM64、System V x86-64 和小端 MIPS32 的 JIT 后端（`NJ_ENABLE_JIT=1`，
见 [docs/JIT.md](docs/JIT.md)）。

## 现状

运行时专注于老游戏真正会用到的功能，并通过自动化检查持续保证这一点：

| 领域 | 状态 |
|---|---|
| CLDC 1.1 VM：类文件解析与链接、解释器、arena 堆 + 标记清除 GC、绿色线程与监视器、异常 | 完成 |
| `java.lang`、`java.util`、`java.io`、RMS、JSR 75 `FileConnection` | 完成 |
| MIDP 2.0 LCDUI 与 `lcdui.game`（Canvas、GameCanvas、TextBox、表单、列表、Alert、精灵与瓦片层） | 完成 |
| JSR 135 媒体：音调、MIDI、WAV、AMR-NB、MP3、H.263 和 MPEG-4 Part 2 视频播放器 | 完成；每个 Player 也支持 `StopTimeControl`（`setStopTime`、`RESET`） |
| JSR 184 M3G：场景图、`.m3g` 解析、动画、蒙皮网格、相机、光照与雾、软件光栅器 | 完成 |
| Mascot Capsule Micro3D v3：figures、命令列表、仿射/平行/透视投影 | 完成 |
| Vodafone V10 J3D（`com.vodafone.v10.graphics.j3d`）：Figure、变换、光照、卡通/半透明效果与纹理 | 完成；基于 Micro3D 的兼容类层 |
| JSR 226 M2G（`javax.microedition.m2g`）：`SVGImage`/`SVGAnimator`/`SVGEventListener`、DOM/SVG 接口与 trait、SVG Tiny XML 解析器、2D 渲染 | 已覆盖 119.jar 链接、静态 SVG 与 `<image>` 位图；支持最小 SVG SMIL 动画子集（animate/set/animateColor/animateTransform）和动画器定时更新循环 |
| 网络：通过移植层钩子提供 `http(s)://` 与 `socket://`；蓝牙发现和 JSR 256 传感器 | 移植层提供无线能力时可用 |
| 软件光栅器、点阵字体、图像解码器、DEFLATE/ZIP | 完成 |
| 厂商 API：Nokia UI、Siemens、Vodafone、RIM/BlackBerry、Samsung、Motorola、Sprint PCS、Immersion | 已为现有游戏补齐；无硬件调用按文档作为空操作 |
| 执行引擎 | 解释器，以及可选的 RV32、ARM64、x86-64 和 MIPS32 JIT |

兼容性来自实测，而非口头声明：在 [docs/CORPUS.md](docs/CORPUS.md) 的 404 款游戏
兼容性语料中，**399 款可运行**；其余 5 款均为游戏自身原因（一款在自己的线程中抛出
异常，一款绘制 91 帧后自行退出，两款不显示画面，一款为截断的 ZIP）。
各平台的实测结果、测试清单和已知限制见
[docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) 与 [docs/VERIFICATION.md](docs/VERIFICATION.md)。

## 设计承诺

- **纯 C99，零依赖。** 不使用 C++，不要求 libc（`-DNJ_USE_LIBC=0`），也不依赖
  外部解码库。
- **无可写全局状态。** 所有状态都归属于相应的 `nj_vm`。只要某个目标文件出现可写
  符号，`tools/check_no_statics.sh` 就会让构建失败。
- **每个平台只需一个移植文件。** `include/nj2me/nj_port.h` 定义了完整的操作系统
  接口；支持新平台只需提供一份新的 `nj_port`，无需修改其他代码。平台专用入口
  分别放在独立头文件中（`nj_port_headless.h`、`nj_port_sdl2.h`、
  `nj_port_android.h`、`nj_port_esp32.h`）。
- **先保证正确，再追求小巧。** 解释器会处理小型 JVM 通常刻意略过的指令——
  `long`、`double`、`synchronized`、`jsr`/`ret`——因为老游戏确实会用到它们。

## 仓库结构

```
include/nj2me/      公共头文件；nj_port.h 是通用移植契约，
                    平台入口放在各自独立的 nj_port_*.h 中
src/core/           VM：堆、类加载器、解释器、线程、应用、存档
src/midp/           类库：LCDUI、game、RMS、媒体、M3G、Micro3D、io、util
src/midp/m3g/      M3G 内部渲染流程、软件光栅化与硬件提交
src/gfx/            软件光栅器、字体、PNG/JPEG/GIF 解码器
src/zip/            DEFLATE 与 ZIP/JAR 读取器
src/port/           无头、SDL2、Android、libretro、ESP32、web、GLES2
src/runner/         连接移植层与 MIDlet 的运行器
web/                内置浏览器外壳（HTML/CSS/ES 模块）
cmake/              平台、运行器、可选功能与测试注册
tests/              断言式测试程序与测试数据
tools/              构建、验证与移植工具
docs/               架构、移植、兼容性、性能文档
```

[维护指南](docs/MAINTENANCE.md) · [版本记录](docs/releases/) · [历次优化记录](docs/benchmarks/)

## 文档

| 文档 | 内容 |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | VM、类库和光栅器如何协作 |
| [docs/PORTING.md](docs/PORTING.md) | 将运行时移植到新开发板或新前端 |
| [docs/WEB.md](docs/WEB.md) | WebAssembly 移植：接口、持久化与验证 |
| [docs/LIBRETRO.md](docs/LIBRETRO.md) | 构建与使用 RetroArch 核心 |
| [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) | 已实现与未实现的内容，以及游戏的失败原因 |
| [docs/LIMITATIONS.md](docs/LIMITATIONS.md) | 运行时与 libretro 核心的已知行为限制及证据 |
| [docs/CORPUS.md](docs/CORPUS.md) | 404 款游戏的兼容性语料、抓取批次与 API 链接扫描 |
| [docs/PERFORMANCE.md](docs/PERFORMANCE.md) | 各平台的实测性能 |
| [docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) | 各平台支持矩阵与已知缺口 |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | 测试清单：在哪些构建上运行过哪些测试 |
| [docs/notes/2026-12-25-language-support.md](docs/notes/2026-12-25-language-support.md) | 桌面、Android 与网页英文支持：语言检测、覆盖范围与测试 |
| [docs/notes/2026-12-25-port-header-layout.md](docs/notes/2026-12-25-port-header-layout.md) | 移植头文件：通用契约与各后端入口 |

## 许可

运行时代码以 [MIT 许可证](LICENSE) 发布；所使用的第三方 MIT 代码及其署名见
[第三方代码声明](docs/licenses/third-party-code-MIT.txt)。AMR 回退路径使用
[Apache-2.0 授权的数值数据](docs/AMR_DATA_LICENSES.md)，内置的 Liberation Mono /
思源黑体字形数据保留其 [SIL OFL 1.1 声明](docs/FONT_LICENSES.md)。编解码器的
来源、版本锁定与实现说明记录在
[docs/CODEC_PROVENANCE.md](docs/CODEC_PROVENANCE.md)。测试用的游戏 JAR 均为第三
方内容，不在本仓库中分发。
