<p align="center">
  <img src="data/nj2me.png" width="112" alt="nano_j2me 图标">
</p>

<h1 align="center">nano_j2me</h1>

<p align="center">
  <strong>完整的 J2ME 运行时，用可移植 C99 写成——桌面、Android、浏览器和小小硬件都能跑。</strong>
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

一个用可移植 C99 编写的 J2ME（CLDC 1.1 / MIDP 2.0）运行时。它让为功能手机写的
`.jar` 游戏跑在 PC、手机、单片机和网页浏览器上——各处是同一个运行时，每个平台只
需要一份很小的 `nj_port` 实现。

**快速跳转：** [为什么是 nano_j2me？](#为什么是-nano_j2me) · [截图](#截图) · [界面语言](#界面语言) · [平台](#平台) · [文档](#文档)

> **AI 编程驱动。** 本项目由 AI 编程驱动：设计、实现、调试与验证的闭环由
> DeepSeek Harness 中的 DeepSeek 编程模型完成。感谢 **DeepSeek**。
>
> **马上试试：**[网页模拟器](https://lucinhu.github.io/nano_j2me/) ·
> [ESP32-S31（Korvo）移植版](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) ·
> [最新版本](https://github.com/lucinhu/nano_j2me/releases/latest)

## 为什么是 nano_j2me？

- **是整台手机，不是一个子集。** CLDC 1.1 字节码包含 `long`、`double`、异常、
  `synchronized` 和 `jsr`/`ret`；MIDP 2.0 的 LCDUI 与游戏 API；RMS、JSR 75 文件、
  JSR 135 媒体、JSR 184 M3G、Mascot Capsule Micro3D、JSR 82 蓝牙发现和 JSR 256
  传感器。
- **零依赖。** 有 `cc` 和 CMake 就够了。不需要 C++、不需要 JVM、裸机端不需要
  libc，也不需要 zlib/libpng/libjpeg——DEFLATE、PNG、JPEG、GIF、WAV、AMR-NB、
  MP3、MIDI、H.263 和 MPEG-4 Part 2 全部在树内实现。
- **真实游戏用到的厂商 API，按实际语义实现。** Nokia UI 扩展（`MultipointTouch`、
  `CanvasItem` 叠加层、`FullCanvas` 以及剪贴板/指示器/通知/手势系列）、Siemens
  `com.siemens.mp.*` 的游戏/2D/IO/媒体/短信/图像类、Vodafone `DeviceControl`
  与声音封装、RIM/BlackBerry `Application` 和监听接口、Samsung `AudioClip`、
  Sprint PCS 运营商媒体封装、Motorola 振动器、Immersion VibeTonz 兼容桩、
  JSR-177 `pki` 证书/异常链接表面、JSR-82 蓝牙状态/接口调用和 JSR-75 文件大小
  接口，都因为已有游戏链接而被补齐；模拟机型没有硬件（振动马达、运营商音频）时
  按文档化 no-op 处理，而不是假装成功。
- **每根手指。** Android APK、libretro 内核和 headless 运行器都支持多点触摸：
  使用 Nokia `MultipointTouch` API 的游戏能看到整只手，同时 MIDP `Canvas` 的
  指针仍只归第一根手指——并通过 libretro ABI 做了端到端验证
  （`check_libretro_multitouch`）。
- **小而可嵌入。** 所有与操作系统相关的代码只是 `nj_port` 的一份实现（约十个
  回调）。运行时不保存任何可写全局状态；同一进程可以共存多个 VM，
  `nj_vm_destroy()` 会返回它释放的字节数。
- **可作弊。** libretro 内核接受针对已暴露 Java arena 的 `<arena 偏移>:<十六进制字节>` 作弊码，并在每帧重新写入（偏移来自前端作弊搜索）；Android APK 用同一套引擎，游戏内面板既能编辑作弊码，也能**搜索数值**、缩小候选并一键生成代码，两边读写同一种文件格式。详见 [作弊说明](docs/notes/2026-11-19-android-cheat-editor.md) 与 [搜索说明](docs/notes/2026-11-19-cheat-search.md)。
- **会说两种语言。** 桌面客户端、两代 Android 版和内置网页外壳都提供完整的英文与简体中文界面，可自动选择，也能在应用内切换。详见[界面语言](#界面语言)。
- **可验证。** `ctest` 里 235 个测试全部通过；404 个真实游戏的兼容性语料中 399 个
  可运行（其余 5 个是游戏自身原因：1 个在自己的线程里抛异常，1 个绘制 91 帧后
  自行退出，2 个不显示画面，1 个是截断的 ZIP）；另 646 个已抓取语料使实测可运行
  标题达到 1036 个。另有一批 808 个抓取标题做了启动与链接扫描，未发现缺失类、
  方法或字段。整套实测语料也在 ASan+UBSan 构建下运行，没有 sanitizer 报告；
  下面每一条说法都有测试、检查脚本或可回放的记录作为依据。

## 截图

**桌面端（SDL2）**——游戏画面，以及移植层自己绘制的十二键手机键盘。

<p>
<img src="docs/images/readme-sdl2-1942.png" width="240" height="320" alt="1942 空战英雄进行中，带屏幕键盘">
<img src="docs/images/readme-sdl2-xianjian.png" width="240" height="320" alt="仙剑奇侠传：客栈场景与对话框">
<img src="docs/images/readme-sdl2-aoe.png" width="240" height="320" alt="三国志：燃烧战场风格的标题菜单">
</p>

**桌面客户端**——不带 JAR 参数运行时，SDL2 版本会打开一个游戏库窗口：图标和
名称直接来自 MIDlet 清单，支持搜索、最近游玩、收藏、按键重映射和设置页。

<p>
<img src="docs/images/readme-desktop-client.png" width="480" height="360" alt="nano_j2me 桌面客户端游戏库窗口">
<img src="docs/images/readme-client-settings.png" width="360" height="270" alt="客户端设置页">
</p>

**网页版（WebAssembly）**——同一个运行时的 Emscripten 模块，外加一个零依赖的
网页外壳：拖入 `.jar` 即玩，键盘或屏幕键盘操作，有声音，每游戏三个存档点，数据
全部保存在本地 IndexedDB。页面是 PWA：可从地址栏安装，之后离线也能打开；
引擎进缓存后，已导入的游戏在断网时照样能启动（游戏库页脚会显示“离线可用”）。

<p>
<img src="docs/images/readme-web-library.png" width="330" alt="网页外壳导入 JAR 后的游戏库">
<img src="docs/images/readme-web-game.png" width="330" alt="浏览器中运行的蹦球传说">
<img src="docs/images/readme-web-panel.png" width="330" alt="带存档与设置的游戏内面板">
</p>

**Android、RetroArch 与 ESP32-S31**——同一份核心分别跑在手机启动器、libretro
核心和真实 240 MHz Xtensa 芯片上。

<p>
<img src="docs/images/readme-android-launcher.png" width="200" height="400" alt="Nano J2ME 启动器，列出四个游戏">
<img src="docs/images/readme-android-game.png" width="200" height="400" alt="Android 上的 1942 空战英雄与浮动键盘">
<img src="docs/images/readme-retroarch.png" width="270" height="360" alt="RetroArch 加载 nano_j2me 核心">
<img src="docs/images/esp-emu-1942-menu.png" width="180" height="240" alt="模拟的 ESP32-S31 上运行的 1942 空战英雄">
</p>

**3D 与视频**——JSR 184 M3G（Minecraft PE）、Mascot Capsule Micro3D，以及一段
自带 AMR-NB 音轨的 MPEG-4 片头视频。

<p>
<img src="docs/images/readme-minecraft.png" width="240" height="320" alt="Minecraft PE：生成的世界、云和水">
<img src="docs/images/readme-movie-1942.png" width="240" height="320" alt="1942 空战英雄的 MPEG-4 片头视频">
<img src="docs/images/dmc-micro3d-combat.png" width="240" height="320" alt="鬼泣 3D 任务战斗，由 Micro3D 渲染">
<img src="docs/images/gof-micro3d-flight.png" width="240" height="320" alt="浴火银河飞行场景，由 Micro3D 渲染">
</p>

## 放大与高清渲染

四块画面是《孤岛余生2：时间之谜》同一帧的同一块 90×100 逻辑区域（游戏逻辑
分辨率 240×320）。**关闭放大（1×）** 是未放大的帧缓冲；**2× 内部渲染**、
**4× 内部渲染** 用 `--render-scale` 在 480×640、960×1280 上重绘 M3G 几何和
纹理；**FSR1 4×** 是 GLES2 呈现滤镜，把同一 1× 帧放大到 960×1280 窗口，游戏
本身仍按 240×320 渲染。低分辨率面板做了放大，以便用相同尺寸并排比较。

<p>
<img src="docs/images/upscale-island-compare.png" width="600" alt="孤岛余生2：关闭放大（1×）、2×/4× 内部渲染与 FSR1 4× 的同区域对照">
</p>

FSR2 需要标准透视、完整颜色/深度清除、深度写入且片元不透明的 M3G 绘制；
《孤岛余生2》的等距精灵没有深度，不满足条件，因此会回退到空间高清路径。下面
三块画面是《毁灭战士3》的关闭放大（1×）、2× 内部渲染和 2× FSR2（Vulkan
构建）；1× 面板放大后比较。

<p>
<img src="docs/images/upscale-doom3-compare.png" width="900" alt="毁灭战士3：关闭放大（1×）、2× 内部渲染、2× FSR2 的同区域对照">
</p>

| 开关 | 作用 | 本页示例 |
|---|---|---|
| `--render-scale N` | 以 N 倍物理分辨率重绘几何和纹理（1–8×；240×320 在 8× 为 1920×2560） | 2×、4× 面板 |
| `--graphics gles2 --scale 4 --upscale fsr --upscale-scale 4` | FSR1 窗口/呈现滤镜；游戏仍按逻辑分辨率渲染 | 孤岛余生2，FSR1 4× |
| `--fsr2 --render-scale 2` | 对符合条件的 M3G 场景做 AMD FSR2 2.2.1 时域重建，内部倍率 2×–3×；更高倍率或不符合条件的绘制回退到空间高清 | 毁灭战士3，2× FSR2 |
| `--subdivide` | 在高清绘制时把符合条件的 M3G 不透明面片一分为四；仅对满足混合模式、透明度和深度条件的面片生效 | 本页场景没有可见差异，是否生效取决于游戏场景 |

完整选项、构建步骤和画质数据见 [docs/UPSCALING.md](docs/UPSCALING.md)；FSR2 SDK 与 Vulkan 构建说明见 [src/port/fsr2/README.md](src/port/fsr2/README.md)。

## 平台

| 目标 | 提供的内容 |
|---|---|
| **Linux** x86_64 / aarch64 | 命令行运行器和 SDL2 桌面客户端；最低 glibc 2.17 |
| **Windows** x86_64 | `nj2me.exe`（mingw-w64）：命令行运行器加同一个游戏库客户端，UTF-8 路径，已在 Wine 下验证 |
| **Android 5.0+** | 发布版本按 ABI 打包（arm64-v8a / armeabi-v7a / x86 / x86_64）：启动器、浮动键盘、**蓝牙/有线手柄与逐键映射**（游戏内面板 → 手柄映射；十字键和左摇杆固定为方向键）、AAudio/OpenSL ES 声音，**默认开启 GLES2 硬件加速**（M3G 三角形/光栅路径，可在面板里切换软件回退）；本地可用 `tools/build_android.sh` 生成通用 APK。**Android 2.x–4.4 的老设备请使用下面的 legacy 版**（标准 APK 要求 Android 5.0+） |
| **Android 2.x 旧版** | ARMv5 `armeabi` 版本，配轻量启动器，minSdk 5，兼容 Android 2.x 及更老设备；仅软件渲染——见 [docs/ANDROID_LEGACY.md](docs/ANDROID_LEGACY.md) |
| **网页浏览器** | Emscripten 模块加零依赖 ES-module 外壳——[在线演示](https://lucinhu.github.io/nano_j2me/)，见 [docs/WEB.md](docs/WEB.md) |
| **RetroArch / libretro** | Linux（x86_64、aarch64、armv7）和 Android（arm64、armv7、x86_64）原生核心 |
| **ESP32-S31** | ESP-IDF 板上的完整运行时和 MIDlet（VM 需要 PSRAM）；Korvo 开发板移植版在 [lucinhu/esp32s31-korvo-nano-j2me](https://github.com/lucinhu/esp32s31-korvo-nano-j2me) |
| **无头（headless）** | 测试套件使用的参考移植层，也适合嵌入和 CI |

Arch Linux 上，AUR 包会安装桌面客户端、静态库和头文件、libretro 核心以及桌面
入口文件：

```sh
yay -S nano-j2me        # 按发行版；nano-j2me-git 跟踪 master
```

## 界面语言

桌面客户端、Android 标准版与旧版以及内置网页外壳都提供 **简体中文** 与 **English**
界面。

| 平台 | 语言选择方式 |
|---|---|
| **桌面客户端** | 在 **设置 → 语言** 中选择 **自动**、**中文** 或 **English**。自动模式依次读取 `LC_ALL`、`LC_MESSAGES`、`LANG`：`C`/`POSIX` 和非中文 locale 使用英文，locale 未设置时默认中文。 |
| **Android** | 跟随系统语言：系统语言以 `zh` 开头时显示中文，否则显示英文。 |
| **网页版** | 首次打开时读取浏览器语言，之后使用已保存的选择；游戏库标题栏提供 **中文 / English** 一键切换，选择会记在 `localStorage` 中。 |

网页外壳的 manifest 和页面标题保持语言中立，页面头部有一小段启动脚本，在样式加载前设置
文档语言。实现细节与验证证据见[语言支持说明](docs/notes/2026-12-25-language-support.md)；
桌面和 Android 的翻译位于各自 UI 旁，网页外壳的两张翻译表位于 `web/js/i18n.js`。

## 构建

原生构建检测到 Python 3.8+ 时默认生成[原创 MIT 音色库](docs/GM_BANK.md)。传入 `-DNJ_MIDI_GM=OFF` 可保留轻量合成器。交叉编译默认使用轻量版，传入 `-DNJ_MIDI_GM=ON` 启用完整音色。

```sh
cmake -S . -B build -G Ninja
cmake --build build          # 几秒即可，无任何依赖
```

装有 SDL2 时 `build/nj2me` 是 SDL2 桌面客户端，否则是命令行运行器。libretro
核心默认会构建为 `build/libretro/nano_j2me_libretro.so`，可用
`-DNJ_BUILD_LIBRETRO=OFF` 关闭。

运行测试套件前，先生成一次测试数据（需要 JDK 和 Pillow，数据约 1 MB，可随时
重新生成）：

```sh
cmake --build build --target nj_fixtures
ctest --test-dir build --output-on-failure     # 235 个测试
```

测试数据生成是独立步骤：这样普通 `cmake --build` 仍然只是编译，不联网、不需要
Java。加 `-DNJ_GENERATE_FIXTURES=ON` 可以让它自动运行。

## 运行游戏

```sh
build/nj2me game.jar                    # SDL2 客户端，或命令行运行器
build/nj2me                             # 不带 JAR 参数：游戏库窗口
build/nj2me --port headless --dump-frames out/ game.jar
```

键盘：方向键是手机方向键，`Enter`/`Space` 是确认键，`F1`/`F2` 是左右软键，
`Backspace` 是清除键，数字键和 `*`/`#` 对应手机键盘，`F12`/`Tab` 切换屏幕键盘，
`F11` 全屏，`F10` 返回游戏库。手柄可以直接当第一类控制器使用。文字可以用
TrueType 文件绘制，代替内置点阵字体（`--font <ttf>`），坏文件只会告警，不会导致
运行失败。

Android 上蓝牙或有线手柄同样开箱可用。游戏内面板的**手柄映射**里可以把每个面键、
肩键、扳机、Start/Select 和扩展按键指到任意手机按键；十字键和左摇杆固定对应四个
方向键，设为“不映射”的按键会故意忽略。

Android 标准版在游戏内打开 **≡ → 画面 → 屏幕方向**。默认按游戏比例选择方向，
也可跟随系统，或固定为横屏、反向横屏、竖屏、反向竖屏。选择立即生效，按游戏单独
保存。旋转时游戏继续运行，游戏分辨率保持不变，虚拟按键随窗口调整。

在 Android 游戏库的 **⋮ → 按键布局** 调好按键、透明度和画面后点 **保存**，
所有没有单独设置的游戏都会跟随这套默认布局。使用实体手柄时，可以选
**布局 → 自定义** 清空虚拟按键再保存。没有手动调整画面时，游戏会按自身分辨率自动适配。

游戏内打开 **≡ → 调整画面和按键**，直接保存只影响当前游戏。选 **布局 → 设为默认布局**
可把当前设置分享给其他游戏。要撤销当前游戏的独立按键和画面设置，选
**布局 → 跟随默认布局**。这会保留游戏存档和屏幕方向。

有些游戏会检查自己运行在哪款手机上，内置设备档案可以像真机一样回答，包括身份
属性：

```sh
build/nj2me --list-devices
build/nj2me --device nokia6230 game.jar
build/nj2me --prop microedition.platform=Nokia6230/05.50 game.jar
```

## 网页版（WebAssembly）

同一个运行时可以用 Emscripten 编译为 WebAssembly。内置网页外壳提供简体中文和英文界面
（见[界面语言](#界面语言)）。在线演示由
[web-demo 工作流](.github/workflows/web-demo.yml) 发布在
<https://lucinhu.github.io/nano_j2me/>（该工作流每次部署后还会用无头 Firefox
打开线上地址，确认 wasm 引擎能启动）：

[![Web demo](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml/badge.svg)](https://github.com/lucinhu/nano_j2me/actions/workflows/web-demo.yml)

没有服务器端模拟，也不用
pthreads：解释器由 `requestAnimationFrame` 每帧驱动一次，通过虚拟时钟前进，因此
任意静态文件服务器就够用，导入的游戏也永远不会离开浏览器。

```sh
tools/emsdk_setup.sh                    # 只需一次：把 SDK 装进 .local-tools/
tools/build_web.sh                      # -> build/web/（外壳 + nj2me.js + nj2me.wasm）
python3 -m http.server -d build/web 8000
```

打开 `http://localhost:8000/`，拖入 `.jar`（或从 http(s) 链接导入，远端需允许 CORS）即可游玩；支持键盘、屏幕虚拟键盘和
标准手柄（Gamepad API）；工具面板里可把帧率上限设为显示刷新率（不限制）或 60/30/24/20/15 fps（默认 30，即老式 J2ME 手机的出帧节奏；立即生效、按游戏记忆），
高刷新率屏幕上游戏也不会跑得过快；游戏速度（100/150/200 %）同样按游戏记忆；工具面板里还能把 8 个游戏动作（方向、开火、左右软键、清除）重映射到任意键盘按键，绑定随游戏记录保存并刷新后保留；一个 JAR 里含多个 MIDlet 时，工具面板里可以选择启动哪个。命中
[403 标题全语料审计](docs/WEB.md#full-corpus-audit-403-titles) 的标题，其游戏卡片会显示审计结果——绿色「已验证」，
或琥珀色警告并附原因（需更大内存、前 90 帧黑屏、浏览器不支持等）。外壳把游戏库（可搜索、排序、收藏筛选）、存档文件和
每游戏最多三个存档点保存在 IndexedDB 里（存档点会记住保存时的画面缩略图、可命名，名称刷新后仍保留并作为导出文件名基础；可导出为 `.njst` 文件、也能再导入），库页顶部的「继续上次游玩」卡片可直接打开最近玩过的游戏，还可以开启「退出时自动保存」+「启动时自动读取最近存档」从上次进度继续（工具面板里有可读取/清除的自动存档行）；页面带有 manifest 和 service worker，
首次访问后可安装为应用，断网也能打开（引擎一并缓存）。JavaScript⇄C 的接口、持久化目录布局和
限制见 [docs/WEB.md](docs/WEB.md)；验证脚本
（`tools/check_web.sh --all`）会运行 Node API 测试、42 款语料和真实 Firefox
页面测试，`tools/check_web.sh --sweep` 则审计全部 403 个标题，`tools/check_web.sh --live`
还会用无头 Firefox 打开线上演示实际跑一个 JAR；内存吃紧的
游戏可以在游戏内工具面板里调高 Java 堆（内存不足的错误浮层还提供「以 64 MB 重启」一键重试），屏幕尺寸预设（176×208、176×220、
128×160、320×240）会在下次启动时切换模拟设备的画布大小，并按游戏记忆；工具面板还会显示
实时的引擎计数（堆用量、帧/绘制、GC 次数、字节码速率）便于排查问题。

## 其它构建

```sh
tools/build_android.sh                  # Android APK（标准版）
tools/build_android_apks.sh             # Android 分 ABI 发布 APK + SHA256SUMS
tools/build_android_legacy.sh           # Android 2.x 旧版 APK
tools/build_windows.sh                  # Windows x86_64 zip（自动下载 SDL2 mingw）
tools/build_libretro_cores.sh --list    # 交叉编译 libretro 核心
```

在 RetroArch 中以 **Mobile - J2ME (nano_j2me)** 加载该核心并选择 `.jar`；操作、
核心选项和存档位置见 [docs/LIBRETRO.md](docs/LIBRETRO.md)。ESP32-S31 见
[docs/PORTING.md](docs/PORTING.md) 和 `tests/embedded/idf/`，该移植层通过
`tools/run_esp_emulator.sh` 在乐鑫的 `esp-emu` 下验证。

可选加速默认关闭：移植层的 GLES2 二维后端和 M3G/Micro3D 片段路径
（`NJ_BUILD_GLES2_ACCEL=ON`，见 [docs/GLES2_BACKEND.md](docs/GLES2_BACKEND.md) 与
[docs/GLES2_3D.md](docs/GLES2_3D.md)），以及 RV32、ARM64、System V x86-64
和小端 MIPS32 的 JIT 后端（`NJ_ENABLE_JIT=1`，见 [docs/JIT.md](docs/JIT.md)）。

## 现状

运行时实现的是老游戏真正用到的部分，并且由门禁持续保证这一点：

| 领域 | 状态 |
|---|---|
| CLDC 1.1 VM：类文件解析与链接、解释器、区域堆 + 标记清除 GC、绿色线程与监视器、异常 | 完成 |
| `java.lang`、`java.util`、`java.io`、RMS、JSR 75 `FileConnection` | 完成 |
| MIDP 2.0 LCDUI 与 `lcdui.game`（Canvas、GameCanvas、TextBox、表单、列表、Alert、精灵、瓦片层） | 完成 |
| JSR 135 媒体：音调、MIDI、WAV、AMR-NB、MP3、H.263 与 MPEG-4 Part 2 视频播放器 | 完成 |
| JSR 184 M3G：场景图、`.m3g` 解析、动画、蒙皮网格、相机/光照/雾、软件光栅器 | 完成 |
| Mascot Capsule Micro3D v3：figures、命令列表、仿射/平行/透视投影 | 完成 |
| 网络：通过可移植移植层钩子提供 `http(s)://` 与 `socket://`；蓝牙发现和 JSR 256 传感器 | 在移植层提供无线能力时完成 |
| 软件光栅器、点阵字体、图像解码器、DEFLATE/ZIP | 完成 |
| 厂商 API：Nokia UI、Siemens、Vodafone、RIM/BlackBerry、Samsung、Motorola、Sprint PCS、Immersion | 为已有游戏提供；无硬件调用按文档化 no-op |
| 执行引擎 | 解释器，另有可选的 RV32、ARM64、x86-64 和 MIPS32 JIT |

兼容性是测出来的，不是声称的：[docs/CORPUS.md](docs/CORPUS.md) 的 404 个游戏语料
中 **399 个可运行**；其余行都是游戏自身原因（一个在自己的线程里抛异常，一个绘制
91 帧后自行退出，两个不显示画面，一个包是截断的 ZIP）。
各平台的实测结果、测试清单和已知限制见
[docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) 与
[docs/VERIFICATION.md](docs/VERIFICATION.md)。

## 设计承诺

- **纯 C99，零依赖。** 不用 C++，不要求 libc（`-DNJ_USE_LIBC=0`），不依赖外部
  解码库。
- **零可写全局状态。** 所有状态都属于一个 `nj_vm`。任何目标文件出现可写符号，
  `tools/check_no_statics.sh` 都会让构建失败。
- **移植只需一个文件。** `include/nj2me/nj_port.h` 就是整个操作系统接口；新平台
  只是一份新的 `nj_port`，不需要改别处。
- **先正确，再求小。** 解释器会处理小型 JVM 常故意跳过的指令——`long`、
  `double`、`synchronized`、`jsr`/`ret`——因为老游戏真的会用到它们。

## 仓库结构

```
include/nj2me/      公共头文件；nj_port.h 是移植契约
src/core/           VM：堆、类加载器、解释器、线程、应用、存档
src/midp/           类库：LCDUI、game、RMS、媒体、M3G、Micro3D、io、util
src/midp/m3g/      M3G 内部渲染流程、软件光栅化与硬件提交
src/gfx/            软件光栅器、字体、PNG/JPEG/GIF 解码器
src/zip/            DEFLATE 与 ZIP/JAR 读取器
src/port/           headless、SDL2、Android、libretro、ESP32、web、GLES2
src/runner/         把移植层和 MIDlet 接起来的运行器
web/                内置的浏览器外壳（HTML/CSS/ES module）
cmake/              平台、运行器和音源构建配置，tests/ 按主题注册测试
tests/              断言式测试程序与测试数据
tools/              构建、验证与移植工具
docs/               架构、移植、兼容性、性能文档
```

[维护指南](docs/MAINTENANCE.md) · [版本记录](docs/releases/) · [历次优化](docs/benchmarks/)

## 文档

| 文档 | 内容 |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | VM、类库和光栅器如何协作 |
| [docs/PORTING.md](docs/PORTING.md) | 把运行时带到新板子或新前端 |
| [docs/WEB.md](docs/WEB.md) | WebAssembly 移植：接口、持久化、验证 |
| [docs/LIBRETRO.md](docs/LIBRETRO.md) | 构建与使用 RetroArch 核心 |
| [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) | 已实现与未实现的内容，以及游戏如何失败 |
| [docs/CORPUS.md](docs/CORPUS.md) | 404 个游戏的兼容性语料、抓取批次与 API 链接扫描 |
| [docs/PERFORMANCE.md](docs/PERFORMANCE.md) | 各平台的实测性能 |
| [docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) | 各平台支持矩阵与已知缺口 |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | 测试清单：在哪个构建上跑过什么 |
| [docs/notes/2026-12-25-language-support.md](docs/notes/2026-12-25-language-support.md) | 桌面、Android 与网页英文支持：语言检测、覆盖范围与测试 |

## 许可

运行时代码以 [MIT 许可证](LICENSE) 发布，包含的第三方 MIT 代码见
[第三方代码声明](docs/licenses/third-party-code-MIT.txt)。AMR 回退路径使用
[Apache-2.0 授权的数值数据](docs/AMR_DATA_LICENSES.md)，内置的 Liberation Mono /
思源黑体字形数据保留其 [SIL OFL 1.1 声明](docs/FONT_LICENSES.md)。编解码器的
来源、版本固定与实现说明记录在
[docs/CODEC_PROVENANCE.md](docs/CODEC_PROVENANCE.md)。测试用的游戏 JAR 均为第三
方内容，不在本仓库中分发。
