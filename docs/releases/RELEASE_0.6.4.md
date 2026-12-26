# nano_j2me 0.6.4

0.6.4 是 0.6.2 之后的正式版，包含 0.6.3 测试版对 GitHub issue #3「长按方向键
无法持续移动」的修复，以及自 v0.6.3 以来的 53 个提交。这一版主要带来更完整的
厂商 API 兼容性、JAR 内资源音频、Vodafone J3D、应用自带 `FullCanvas` 支持、
中英文界面补全、网页版设备档案，以及一批运行时和性能改进。

## 兼容性与运行时

### Vodafone V10 J3D

- 新增 `com.vodafone.v10.graphics.j3d` 包：`Vector3D`、`AffineTrans`、`Figure`、
  `ActionTable`、`FigureLayout`、`Texture`、`Light`、`Effect3D`、`Util3D` 与
  `Graphics3D` 接口（47 个常量、6 个方法），由现有 Mascot Micro3D 引擎驱动。
- `Graphics` 在 Mascot 可用时实现 `Graphics3D`；`3DBoxing` 等使用 J3D 的游戏
  可以正常渲染。旧版即时存档继续兼容 Graphics 方法表扩容。
- `test_mascot` 的 J3D 覆盖为 **333 项检查，0 失败**；`3DBoxing` 通过无头语料
  回归。

### `resource://` 音频

- `Manager.createPlayer("resource://...")` 现在可以加载 JAR 内资源（WAV、MIDI 等），
  与 `tone://` / `device://tone` 共用现有 Player 实现。
- 3DBoxing 的背景音乐与音效不再触发 `MediaException: unsupported protocol:
  resource`；缺失资源会抛出 `ConnectionNotFoundException`，`http://` 等未实现
  协议仍明确报错。
- `test_audio` 为 **80 项检查，0 失败**。

### 应用自带 `FullCanvas`

- 当 JAR 同时附带 `com.nokia.mid.ui.FullCanvas` 与
  `com.hellomoto.fullscreen.FullCn` 时，运行时采用 JAR 内的类继承关系，避免
  `ClassCastException`；没有附带这些类的游戏继续使用内置实现。
- 在语料中扫描到的 53 个同时包含两者的 JAR 上执行 150 帧无头压力检查，0 个致命
  错误；`3D FerrariExperience` 及新增的 FullCanvas 覆盖/回落测试均通过。

### API 补齐与其它兼容修复

- 补齐 `javax.microedition.media.control.StopTimeControl`；补充
  `SoundPlayer.disposeTrack(SoundTrack)` 与 `Vibrator.vibratorOff()` 等厂商方法。
- 扩展 Siemens API：`ui.Image`（含 `createImageFromBitmap`）、`color_game`、
  `game`、`media`、`io` 等包更完整；补齐 Vodafone `DeviceControl` 与 RIM
  `KeyListener` / `Application` 兼容类。
- 运行时可加载的类上限提高，缓解大型游戏（如 `365BoardGames`）的类表耗尽问题。
- 内置 BMP 解码器、FileConnection 完整语义、资源路径反斜杠规范化、Siemens
  2bpp 图像、JSR-256 传感器元数据与 `sensor:` URL 支持已加入。
- 修复 `Form` 空 items、`DirectGraphics` 显示格式、Nokia Sound 异常数据、
  `GameCanvas` 保留更新等兼容问题；修复运行时创建的数组缺少 array class 的
  内部错误。
- 端口声明按平台拆分到独立头文件，便于不同平台的移植与维护；`nj_port.h` 保留
  通用 port 契约。

## 性能

- **M3G 软件光栅化**：新增 RGB565 Gouraud 纹理/背景图快速路径与平铺重复纹理
  快速路径；在《毁灭战士3》3000 帧、5 次交替测量的基准中，Gouraud/背景优化
  中位数从 3.796 s 降至 3.419 s（**-9.9%**），flat repeat 优化中位数从 3.334 s
  降至 3.172 s（**-4.9%**）；确定性帧摘要一致。
- 同一发布周期还包括 M3G 三角形可见面积均衡、纹理行复用、深度清屏、批处理与
  场景遍历优化，opt-in 的固定点/半分辨率世界渲染与纹理投影路径，以及 RGB565
  填充/变换 sprite 批处理。
- **JIT 与 RV32**：减少冷热路径开销，缓存 RV32 帧寄存器与守卫检查，改进循环块
  链接与探测。
- **MIDI**：只混合活跃压缩声部并收窄安全的衰减除法；全 32 声部与槽复用有测试
  覆盖。
- **I/O**：固定宽度读取直接从绑定字节数组流取值。
- Android 端按游戏保存屏幕方向，Vulkan 画面保持正向，并继承按键/画面默认设置
  （Refs #4）。

## 界面与网页版

- 桌面客户端「设置 → 语言」提供 **自动 / 中文 / English**；自动模式依次检查
  `LC_ALL`、`LC_MESSAGES`、`LANG`，`C`/`POSIX` 或其它非中文 locale 使用英文，
  未设置 locale 时回退中文。
- Android 跟随系统语言：以 `zh` 开头使用中文，否则使用英文；标准版与 legacy
  轻量版均已本地化。
- 网页版使用已保存的语言选择，首次访问按浏览器语言决定，并在游戏库标题栏提供
  **中文 / English** 切换（保存在 `localStorage`）。manifest 与页面初始标题不
  预设语言，启动脚本在样式表加载前设置文档语言与标题。
- 网页版新增「设备档案」选择：自动，或 Nokia 6230、Sony Ericsson K750i、
  Motorola E398、Samsung SGH-E700、Siemens S65；按游戏保存，并可通过
  `NJW_OPT_DEVICE` 传给引擎。重新导入同一 JAR 不再覆盖收藏、屏幕尺寸、设备档案、
  速度/帧率、键位与游玩记录等既有设置。
- README（中英文）、兼容性与网页版文档同步更新；中文 README 完成整体语感润色，
  并补充 J3D 等新增能力。

## 验证

- `python3 tools/check_release_version.py`：版本 **0.6.4**，Android `versionCode`
  **604**。
- `cmake --build build -j8` 成功；`ctest --test-dir build -j8
  --output-on-failure`：**237/237** 通过（48.57 秒），包含
  `check_release_version`、`check_android_java`、FullCanvas、J3D 与 M3G 目标测试。
- 定向测试：`build/test_mascot` **333 checks, 0 failures**；`build/test_audio` **80
  checks, 0 failures**；`build/test_m3g_targets` **2,458,626 checks** 通过。
- `tools/check_android_java.sh` 通过。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22**；
  `--dist build/libretro-dist-0.6.4`：**38/38**；八个平台的 libretro 核心全部构建
  成功。
- `tools/build_android_apks.sh --out build/release-0.6.4 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功，并通过
  versionName、versionCode、minSdk、ABI 与签名检查。
- Linux x86_64 发布包：`--version` 输出 `nano_j2me 0.6.4`，最高动态符号版本为
  **GLIBC_2.17**；120 帧 headless `keysdemo.jar` 冒烟退出码 0。
- Windows x86_64 发布包：Wine 下 `--version` 输出 `nano_j2me 0.6.4`，60 帧
  headless `keysdemo.jar` 冒烟退出码 0。
- Web 构建通过 `tools/check_web.sh --all --smoke`：Node API **37/37**、语料
  **47/47**、真实浏览器 **46/46**、smoke **7/7**、主题检查通过；运行时报告版本
  0.6.4。
- `build/release-0.6.4/SHA256SUMS-0.6.4.txt` 覆盖全部 10 个二进制发布资产，
  `sha256sum -c` 全部通过。
- **尚未完成的设备验证**：本轮未在实体 Android 设备、真实 RetroArch 前端或独立
  掌机上做人工回归；Android APK 经过构建脚本的静态校验和自动测试，libretro 通过
  提交包与自动测试检查。欢迎在 [issues](https://github.com/lucinhu/nano_j2me/issues)
  反馈设备运行结果；Android 屏幕方向与输入设置的相关反馈可继续追加到
  [issue #4](https://github.com/lucinhu/nano_j2me/issues/4)。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.4-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.4-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.4-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.4-x86.apk` | x86 设备 |
| `nj2me-0.6.4-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.4-legacy.apk` | ARMv5 老设备（API 5，不含手柄映射） |
| `nj2me-0.6.4-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.4-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.4-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.4-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.4.txt` | 全部资产的校验和 |

`versionCode` 为 **604**（`major * 10000 + minor * 100 + patch`）。签名与 0.6.0
及 0.5.50 起各版一致，可直接覆盖升级。现代 APK 的系统下限为 **API 24**，FSR2
增强包为 **API 28**，老设备继续使用 legacy 包（API 5）。0.6.3 测试版的用户可
直接升级到本正式版。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2、libcurl 与 zlib。Windows 包包含 `nj2me.exe`、`SDL2.dll`、
`README.txt` 与相同示例，不包含 libcurl。Web 包解压后可用任意 HTTP 服务器打开；
在线版本位于 <https://lucinhu.github.io/nano_j2me/>。

## 其它

- 0.6.3 测试版引入的按住按键合成重复（首次 500 ms，之后每 50 ms 一次）随本正式版
  一起发布，修复 issue #3 描述的长按方向键无法持续移动问题。
- 已知兼容性缺口：`javax.microedition.m2g.SVGAnimator`、`SVGEventListener` 与
  `SVGImage` 仍未实现；对应入口目前无法链接。J3D 已覆盖原先 3DBoxing 的 9 个类
  缺口。
- 详细设计与证据见 [docs/VERIFICATION.md](../VERIFICATION.md)、
  [docs/PERFORMANCE.md](../PERFORMANCE.md) 与 `docs/notes/` 下的对应记录。
