# nano_j2me 0.6.2

0.6.2 是 0.6.1 之后的更新，为 Android 标准 APK 增加蓝牙/有线手柄支持与逐键
映射；同时把放大与 HD 渲染的对照文档、截图和视频加入仓库。桌面、Web、libretro
和 legacy 轻量包的行为不变。

## 新特性

### Android 手柄与按键映射

- Android 标准 APK（minSdk API 24）支持系统识别为手柄或摇杆的蓝牙、有线控制器。
  手柄按键先按映射表转换为 J2ME 手机按键，再交给游戏；不映射的按键会被忽略，
  不会误触发其他功能。
- 游戏内「≡」面板的「游戏」分组新增「手柄映射」。默认映射为：
  A→确定、B→右软键、X→左软键、Y→游戏 A、L1→游戏 B、R1→游戏 C、
  L2→游戏 D、R2→确定、Start→左软键、Select→右软键；C、Z、L3、R3、
  Mode 和扩展按键 1–16 默认不映射。
- 每个手柄按键都可以在对话框里改映射到任意手机按键（方向键、确定、左右软键、
  清除、音量、数字、`*`/`#`、游戏 A–D），或设为「不映射」；映射全局保存，
  对所有游戏生效，并可用「恢复默认映射」一键还原。
- 十字键和左摇杆固定对应四个方向键；实体十字键的方向按键事件与左摇杆轴输入
  都会转换为方向键。右摇杆不参与映射。手柄断开时释放其按住的按键。
- Android 原生的硬编码手柄表已移除，由 Java 层的可编辑映射表统一负责；
  `KeyCatalog` 中游戏按键标签改为「游戏 A」到「游戏 D」，避免与手柄 A/B/C/D
  混淆。
- legacy 轻量 APK 未包含这套完整游戏界面，行为与 0.6.1 相同。

### 放大与 HD 渲染文档

- README 和 README.zh-CN.md 新增放大与 HD 渲染章节，补充 FSR1/FSR2 等模式的
  对照截图，并随仓库提供 `upscale-video/` 下的对比视频与预览图。这些是文档与
  对比素材，不改变运行时行为。

## 验证

- `python3 tools/check_release_version.py`：版本 0.6.2，Android `versionCode`
  **602**。
- `cmake --build build -j8` 成功；`ctest --test-dir build -j8
  --output-on-failure`：**232/232** 通过（38.57 秒），包含
  `check_release_version`、`check_android_java`（内含新增的 `GamepadMapTest`
  108 项检查）等。
- `tools/check_android_java.sh` 通过，包含新增 `GamepadMapTest` 的 108 项检查
  （全部 31 个标准手柄键码、默认映射、改键、恢复默认、序列化往返、损坏配置
  回退）。
- Android `OpenHV_API36_googleapis` x86_64 模拟器（320×640，x86_64 debug APK）
  验证：面板「游戏 → 手柄映射」打开默认映射对话框；把 A 改为右软键后
  `SharedPreferences("pad")` 保存 `96:4`；`adb shell input keyevent 96` 使
  1942 测试游戏从声音提示进入标题画面；恢复默认后回到 `96:23`。
- **未在真机验证**：实体蓝牙/有线手柄及左摇杆/十字键轴输入路径已编译并通过
  单元测试与按键事件模拟，但本轮没有实体手柄，仍需真机确认。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22**；
  `--dist build/libretro-dist-0.6.2`：**38/38**；八个平台的 libretro 核心全部
  构建成功。
- `tools/build_android_apks.sh --out build/release-0.6.2 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功，并通过
  versionCode、versionName、minSdk、ABI 与签名检查。
- Linux x86_64 发布包：`--version` 输出 0.6.2，120 帧 headless
  `keysdemo.jar` 冒烟退出码 0；动态符号中最高 GLIBC 版本为 2.17。
- Windows x86_64 发布包：Wine 下 `--version` 输出 0.6.2，60 帧 headless
  `keysdemo.jar` 冒烟退出码 0。
- Web 构建通过 `tools/check_web.sh --all --smoke`：Node API 36/36、42 个
  JAR 语料 47/47、真实浏览器 45/45、smoke 7/7，主题检查通过。
- `build/release-0.6.2/SHA256SUMS-0.6.2.txt` 覆盖全部 10 个二进制发布资产，
  `sha256sum -c` 全部通过。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.2-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.2-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.2-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.2-x86.apk` | x86 设备 |
| `nj2me-0.6.2-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.2-legacy.apk` | ARMv5 老设备（API 5，不含手柄映射） |
| `nj2me-0.6.2-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.2-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.2-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.2-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.2.txt` | 全部资产的校验和 |

`versionCode` 为 **602**（由 `major * 10000 + minor * 100 + patch` 计算）。
签名与 0.6.0 及 0.5.50 起各版一致，可直接覆盖升级。现代 APK 的系统下限为
**API 24**，FSR2 增强包为 **API 28**，老设备继续使用 legacy 包（API 5）。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2、libcurl 与 zlib。Windows 包包含 `nj2me.exe`、`SDL2.dll`、
`README.txt` 与相同示例，不包含 libcurl。Web 包解压后可用任意 HTTP 服务器
打开；在线版本位于 <https://lucinhu.github.io/nano_j2me/>。

## 其它

- 0.6.1 引入的 Android 存档导出与分享、GPU 呈现器与 Canvas 直通绘制修复、
  FSR1 强过滤设置保留和 Windows MinGW 构建修复均保持不变。
- 手柄映射是全局设置，不按游戏分别保存；虚拟键盘与触屏按键的原有操作不变。
- 蓝牙/有线实体手柄、十字键轴输入和左摇杆轴输入尚待真机验证，欢迎在
  [issue #4](https://github.com/lucinhu/nano_j2me/issues/4) 反馈结果。
