# nano_j2me 0.6.3 测试版

0.6.3 是 0.6.2 之后的测试版更新，主要修复 GitHub issue #3 报告的「长按方向键
无法持续移动」问题。这一版以 **GitHub pre-release（测试版）** 发布，便于在
libretro、独立客户端和目标设备上验证修复；0.6.2 的 Android 手柄映射与其他
平台功能保持不变。

## 修复

### 所有平台为按住的按键合成重复回调

- 0.6.0 起 `Canvas.hasRepeatEvents()` 返回 `true`，主机提供的按键重复事件会
  转发给 `Canvas.keyRepeated()`。此前只有 SDL2 桌面键盘能产生系统级自动重复；
  libretro、Android、Web、headless 等输入路径只发送按下和抬起事件，因此游戏
  （例如 《Aladdin》）按住方向键时只走一步就停下。
- MIDP 帧循环现在为所有按住的合法 MIDP 按键合成重复事件：首次延迟 **500 ms**，
  之后每 **50 ms** 一次，使用 MIDlet 虚拟时钟 `nj_now_ms()` 计时，每个按键每帧
  最多触发一次。抬起按键后立即停止。
- 合成事件沿用既有 `nj_midp_key_repeat()` 分发路径：`Canvas` 与 `GameCanvas`
  调用 `keyRepeated()`，`CustomItem` 调用其重复回调，表单/列表/进度条的方向
  导航照常工作；按下/抬起状态不会被重复事件改写。
- 主机显式发送的重复事件（如 SDL2 键盘的系统自动重复）仍立即转发，并把合成
  重复的下次触发时间重置为 50 ms 后，避免同一按键被重复投递两次。
- 恢复即时存档时清除按住/重复定时状态，避免把快照恢复前的按键带入合成重复。
- 更新了 `docs/COMPATIBILITY.md`、`docs/VERIFICATION.md` 及相关输入说明文档。

## 验证

- `python3 tools/check_release_version.py`：版本 0.6.3，Android `versionCode`
  **603**。
- `cmake --build build -j8` 成功；`ctest --test-dir build -j8
  --output-on-failure`：**232/232** 通过（36.80 秒）。
- `./build/test_text_input`：**1061 项检查，0 失败**；新增的合成重复测试覆盖
  500 ms 首次延迟、50 ms 间隔、抬起停止、主机重复事件重置且不重复投递，以及
  长时间停顿后每帧只补发一次。`tools/check_android_java.sh` 通过。
- 原始 Alladin JAR 的 headless 对照：0.6.2 基线与修复版在前 700 帧一致；长按
  右方向键后，修复版在 720–870 帧持续产生整屏画面变化并进入下一场景，0.6.2
  基线仍停留在初始房间并只有待机动画。最终 0.6.3 Linux x86_64 发布二进制也
  复跑通过同一脚本。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22**；
  `--dist build/libretro-dist-0.6.3`：**38/38**；八个平台的 libretro 核心全部
  构建成功。
- `tools/build_android_apks.sh --out build/release-0.6.3 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功，并通过
  versionName、versionCode、minSdk、ABI 与签名检查。
- Linux x86_64 发布包：`--version` 输出 `nano_j2me 0.6.3`，120 帧 headless
  `keysdemo.jar` 冒烟退出码 0；动态符号最高 GLIBC 版本为 2.17。
- Windows x86_64 发布包：Wine 下 `--version` 输出 `nano_j2me 0.6.3`，60 帧
  headless `keysdemo.jar` 冒烟退出码 0。
- Web 构建通过 `tools/check_web.sh --all --smoke`：Node API 36/36、语料
  47/47、真实浏览器 45/45、smoke 7/7、主题检查通过；运行时会话报告版本 0.6.3。
- `build/release-0.6.3/SHA256SUMS-0.6.3.txt` 覆盖全部 10 个二进制发布资产，
  `sha256sum -c` 全部通过。
- **尚待在目标设备验证**：真实 libretro / 独立掌机及实体 Android 设备上的
  按键重复表现尚未实测；本测试版正是为收集这些设备上的反馈而发布，欢迎在
  [issue #3](https://github.com/lucinhu/nano_j2me/issues/3) 回报结果。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.3-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.3-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.3-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.3-x86.apk` | x86 设备 |
| `nj2me-0.6.3-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.3-legacy.apk` | ARMv5 老设备（API 5，不含手柄映射） |
| `nj2me-0.6.3-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.3-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.3-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.3-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.3.txt` | 全部资产的校验和 |

`versionCode` 为 **603**（由 `major * 10000 + minor * 100 + patch` 计算）。
签名与 0.6.0 及 0.5.50 起各版一致，可直接覆盖升级。现代 APK 的系统下限为
**API 24**，FSR2 增强包为 **API 28**，老设备继续使用 legacy 包（API 5）。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2、libcurl 与 zlib。Windows 包包含 `nj2me.exe`、`SDL2.dll`、
`README.txt` 与相同示例，不包含 libcurl。Web 包解压后可用任意 HTTP 服务器
打开；在线版本位于 <https://lucinhu.github.io/nano_j2me/>。

## 其它

- 这是用于验证 issue #3 的 pre-release 测试版；如目标设备确认修复有效，可将
  本版本转为正式版。
- 0.6.2 的 Android 蓝牙/有线手柄支持与按键映射、文档化的放大与 HD 渲染说明
  保持不变。
- 长按重复是运行时行为，适用于所有平台与输入来源（键盘、libretro 手柄、
  Android 实体/屏幕按键、Web 键盘与触屏、headless 脚本长按）；不会修改游戏
  自身的按键状态机。
