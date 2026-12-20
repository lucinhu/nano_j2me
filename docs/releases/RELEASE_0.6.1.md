# nano_j2me 0.6.1

0.6.1 是 0.6.0 之后的修订版本，加入 Android 存档导出与分享，修复 GPU
呈现器与 Canvas 直通绘制的冲突、3D 纹理锐化默认开启导致的边缘异常，以及
FSR1 强过滤设置在虚拟机初始化时丢失的问题；同时补上 Windows MinGW 下
环境变量设置的构建修复。

## 新特性

### Android 存档导出

- 「存档」面板新增「导出存档」按钮：把现有手动存档槽和非空的 RMS 存档
  打包成一个 ZIP，包含 `manifest.txt`、`states/` 和 `rms/` 条目，再通过
  系统分享面板发送。
- 分享使用私有只读 `ContentProvider`（不导出，仅临时授予 URI 读权限），
  文件名和 ZIP 内容在应用缓存目录生成；没有可导出的存档时拒绝分享。
- `docs/SAVE_SLOTS.md` 说明手动存档槽位于应用的外部文件目录
  （内部存储作为回退）。

## 修复

- **GPU 呈现器不再走 Canvas 直通路径**：当呈现器由 GPU 管理（例如 Vulkan
  常驻镜面或 FSR2）时，`present_canvas_direct()` 返回失败，保留屏幕镜像
  扩展流程；Vulkan 挂接时同时关闭 `hd_present_any_surface`。修复 0.6.0 中
  GPU 呈现器与 Canvas 图层冲突导致的 HUD 闪烁/图层丢失。
- **3D 纹理锐化改为显式开启**：`unsharp` 滤镜在所有平台默认关闭，修复
  0.6.0 在 Android 上默认启用固定强度锐化时，高对比纹理边缘出现彩色描边
  的问题。仍可通过环境变量 `NJ_VK_TEX_SHARP=1` 或 Android 调试属性
  `debug.nj2me.vk_tex_sharp=1` 开启；Android 上属性优先于环境变量。
- **保留 FSR1 强过滤模式**：虚拟机初始化不再把
  `NJ_ASSET_FSR1_STRONG` 归并成普通平滑过滤，强过滤会按原值传给渲染器；
  并补充了全部资产过滤枚举值的测试。
- **Windows MinGW 构建修复**：不再直接调用 `setenv()`，改用跨平台的
  `NJ_CLI_SETENV()`（Windows 映射到 `_putenv_s`）。
- 发布包 README 与 libretro 元数据快照同步到 0.6.1。

## 验证

- `cmake --build build -j8` 成功；`ctest --test-dir build -j8
  --output-on-failure`：**232/232** 通过（37.99 秒），包含
  `check_release_version`、`check_android_java` 与新增的 Canvas 直通回归
  测试。
- `python3 tools/check_release_version.py`：版本 0.6.1，Android
  `versionCode` **601**。
- `tools/check_android_java.sh`：通过（含 `SaveArchiveTest` 20 项检查）。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22**；
  `--dist build/libretro-dist`：**38/38**；八个平台的 libretro 核心全部
  构建成功。
- `tools/build_android_apks.sh --out build/release-0.6.1 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功，并通过
  versionCode、versionName、minSdk、ABI 与签名检查。
- Linux x86_64 发布包：`--version` 输出 0.6.1，120 帧 headless
  `keysdemo.jar` 冒烟退出码 0；动态符号中最高 GLIBC 版本为 2.17。
- Windows x86_64 发布包：Wine 下 `--version` 输出 0.6.1，60 帧 headless
  `keysdemo.jar` 冒烟退出码 0。
- Web 构建通过 `tools/check_web.sh --all --smoke`：Node API 36/36、42 个
  JAR 语料 47/47、真实浏览器 45/45、smoke 7/7，主题检查通过。
- `build/release-0.6.1/SHA256SUMS-0.6.1.txt` 覆盖全部 10 个二进制发布资产，
  `sha256sum -c` 全部通过。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.1-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.1-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.1-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.1-x86.apk` | x86 设备 |
| `nj2me-0.6.1-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.1-legacy.apk` | ARMv5 老设备（API 5） |
| `nj2me-0.6.1-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.1-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.1-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.1-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.1.txt` | 全部资产的校验和 |

`versionCode` 为 **601**（由 `major * 10000 + minor * 100 + patch` 计算）。
签名与 0.6.0 及 0.5.50 起各版一致，可直接覆盖升级。现代 APK 的系统下限为
**API 24**，FSR2 增强包为 **API 28**，老设备继续使用 legacy 包（API 5）。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2、libcurl 与 zlib。Windows 包包含 `nj2me.exe`、`SDL2.dll`、
`README.txt` 与相同示例，不包含 libcurl。Web 包解压后可用任意 HTTP 服务器
打开；在线版本位于 <https://lucinhu.github.io/nano_j2me/>。

## 其它

- 0.6.0 引入的 JIT、libretro 本地 JAD/联网/Bluetooth/传感器选项、内置
  General MIDI 音源及 Android 包默认使用平台 MIDI 合成器的行为均保持不变。
- 存档导出的 ZIP 不包含游戏 JAR；接收方需要自行安装游戏后再导入或查看
  `states/`、`rms/` 内容。分享失败或没有可导出内容时会给出提示，不留下
  空压缩包。
- 3D 纹理锐化仍保留为可选实验功能；如果设备上曾通过环境或调试属性显式
  启用，升级后行为不变。
