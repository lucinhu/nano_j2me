# nano_j2me 0.6.5

0.6.5 是 0.6.4 之后的正式版，包含自 v0.6.4 以来的 140 个提交。这一版的核心是
JSR-226 M2G / SVG 的完整落地，同时修正了一批 LCDUI、JSR-75 与 RMS 的语义问题，
加入 Android 12+ 蓝牙运行时权限，修复 Vulkan 呈现路径的文字锯齿，并继续改进
M3G / Mascot、JIT、运行时与 I/O 的性能。

## 兼容性与运行时

### JSR-226 M2G / SVG

- 补齐 `javax.microedition.m2g`（`SVGImage`、`SVGAnimator`、`SVGEventListener`）、
  `org.w3c.dom` / `org.w3c.dom.events` / `org.w3c.dom.svg` 共 23 个公开类型及其
  DOM/SVG 元素实现，`119.jar` 等原先缺类的游戏可以正常链接。
- 内置 SVG Tiny XML 解析器与 2D 渲染器：支持路径、形状、文本、`<tspan>`、`<use>`、
  `<image>`、样式继承、transform、裁剪、透明度、嵌套 `<svg>`/`viewBox`/
  `preserveAspectRatio`，并实现 `getBBox`/`getScreenCTM`/`getScreenBBox` 与点击
  命中测试。
- 支持最小 SMIL 动画子集：`animate`、`set`、`animateColor`、`animateTransform`，
  覆盖 `begin`/`end`/`dur`/`repeatCount`/`fill`/`calcMode`、`keyTimes`/`keySplines`、
  `discrete`/`spline`/`paced` 插值，以及 `SVGAnimator` 定时器与 Canvas 重绘。
- 已记录的限制：完整 SVG SMIL 1.2/1.1（`accessKey` 事件触发、动画元素自身的
  `beginEvent`/`endEvent`/`repeatEvent`）与 SVG 1.2 全规范（滤镜、渐变/图案绘制、
  CSS 样式表）尚未实现。
- `test_m2g` 为 **605 项检查，0 失败**。

### LCDUI 语义修正

- `Alert`：始终保留至少一个命令（无应用命令时恢复隐式 `DISMISS_COMMAND`），两个及以上
  命令时进入模态并报告 `FOREVER` 超时；`setCommandListener(null)` 恢复内置监听器；
  修复图像快照以及 null 标题/类型的处理。
- `Command` / `Item` / `Form`：校验 `Command` 类型；`Item` 命令按对象身份维护；校验
  `Item` 首选尺寸与 `Alert` 指示器规则；强制 `Form` 的 item 归属规则；修正
  `StringItem` 首选字体回退、`ChoiceGroup`/`List` 的选中标志与逐元素字体；修复
  `List` 的 `SELECT_COMMAND` 语义（仅 `IMPLICIT` 有效、`null` 可禁用、空列表不触发）。
- 文本、日期与显示：`TextField`/`TextBox` 的约束组合、校验、插入/删除/清空、`maxSize`
  与越界行为按 MIDP 规范处理；`DateField` 初始为未初始化状态，并按输入模式与时区
  计算；修正 `Display` 常量、图像类型及背光/振动 API；`Ticker.setString` 会重置文本并
  重绘。
- 图像与画布：`Image.getRGB` 校验源区域、扫描步长与目标数组边界，并在越界时保持数组
  不变；`ImageItem` 快照可变图像并修正外观模式与 `Spacer` 限制；忽略绘制区域外的
  `Canvas` 重绘矩形；校验按键码与游戏动作；`GameCanvas` 的按键抑制仅针对游戏键，
  隐藏画布上的 `getKeyStates()` 返回 0，切回可见时清空按键状态。

### JSR-75 FileConnection 与 RMS

- `FileConnection` 在路径、目录大小、列表过滤器、模式权限、隐藏文件与 URL 转义上的
  行为更接近规范：拒绝 `.`/`..` 路径段、越界前缀与删除沙箱根目录；支持 percent-encoded
  文件名及 RFC 2396 转义的 `getURL()`；`list()` 过滤器不再截断，目录大小可递推。
- 同一连接每个方向（输入/输出）只允许一个打开的流；`openOutputStream` 按规范从文件
  开头或指定偏移覆盖且不自动截断；重命名/删除会关闭已交付的流；`Connector` 的
  `openInputStream`/`openOutputStream`/`openDataInputStream`/`openDataOutputStream`
  现在返回真实的流对象。
- `Connector.open` 对所有协议统一校验 mode；`RecordStore` 校验 1–32 字符的存储名与
  `AUTHMODE_PRIVATE`/`AUTHMODE_ANY` 认证模式。

### Android 端口

- 在 Android 12 及以上，首次实际使用 JSR-82 蓝牙时才会弹出“附近设备”运行时权限请求
  （`BLUETOOTH_CONNECT`/`SCAN`/`ADVERTISE`，同一权限组一次确认）；拒绝或超时沿用
  `BluetoothStateException` 的无 radio 回退，游戏继续运行；不使用蓝牙的 MIDlet 不会
  看到弹窗，已授权的应用不会重复询问。
- 修复启用 Vulkan 3D 面片渲染后 2D 文字缺笔画/锯齿：默认按显示尺寸上传 CPU 帧，仅对
  真正超采样的帧运行锐化后处理；半尺寸上传改为显式 opt-in
  （`debug.nj2me.vk_present_soft=1` / `NJ_VK_PRESENT_SOFT=1`）。

## 性能

- **M3G / Mascot**：为 RGB565 重复纹理、Gouraud/背景、深度测试、替换与 cutout 面片、
  变换 sprite 行等增加快速路径；复用背景行、模糊/裁剪顶点与纹理映射计算；均衡多线程
  可见扫描线批次，并在 RISC-V 上缓存矩阵操作数与加速边/深度计算。
- **JIT 与解释器**：RV32 支持 `long` 运算、移位、比较与转换，并新增 RV32M
  `MULH`/`MUL`、八路 JIT 集合与 live map 复用；x86-64 保留有符号 `iinc` 立即数；
  短小链接算术/谓词方法可直接执行而无需 Java 栈帧；图像填充/遮罩循环、类型检查与
  解释器到 JIT 边界的直接分派获得优化。
- **MIDI / DEFLATE / I/O**：MIDI 按事件边界混合活跃声部并特化干声锯齿/三角波；
  DEFLATE 批量化动态查找表、解码固定块并共享反转前缀；绑定资源流的固定宽度读取
  直接取字节数组。
- **其它**：即时存档序列化会清零空闲块中丢弃的对象数据；PNG 索引调色板只展开一次，
  长 DEFLATE 码可在查表前缀后继续恢复。

## 验证

- `python3 tools/check_release_version.py`：版本 **0.6.5**，Android `versionCode`
  **605**。
- `cmake --build build -j$(nproc)` 成功；`ctest --test-dir build -j$(nproc)
  --output-on-failure`：**240/240** 通过（37.46 秒），包含版本检查、Android Java
  检查、M2G、三帧 FreeJ2ME 对照、J3D 与 M3G 目标测试。
- 定向测试：`build/test_m2g` **605 checks, 0 failures**；
  `build/test_m3g_targets` **4,786,842 checks** 通过；
  `tools/check_android_java.sh` 通过（20 checks + 19 checks）。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22**；
  `--dist build/libretro-dist`：**38/38**；八个平台的 libretro 核心全部构建成功。
- `tools/build_android_apks.sh --out build/release-0.6.5 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功，并通过 versionName、
  versionCode、minSdk、ABI 与签名检查。
- Linux x86_64 发布包：`--version` 输出 `nano_j2me 0.6.5`，最高动态符号版本为
  **GLIBC_2.17**；120 帧 headless `keysdemo.jar` 冒烟退出码 0。
- Windows x86_64 发布包：Wine 下 `--version` 输出 `nano_j2me 0.6.5`，60 帧
  headless `keysdemo.jar` 冒烟退出码 0。
- Web 构建通过 `tools/check_web.sh --all` 与 `--smoke`：Node API **37/37**、语料
  **47/47**、真实浏览器 **46/46**、主题检查通过、smoke **7/7**；运行时报告版本 0.6.5。
- `build/release-0.6.5/SHA256SUMS-0.6.5.txt` 覆盖全部 10 个二进制发布资产，
  `sha256sum -c` 全部通过。
- **尚未完成的设备验证**：本轮未在实体 Android 设备、真实 RetroArch 前端或独立
  掌机上做人工回归；Android APK 经过构建脚本的静态校验和自动测试，libretro 通过
  提交包与自动测试检查。欢迎在 [issues](https://github.com/lucinhu/nano_j2me/issues)
  反馈设备运行结果。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.5-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.5-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.5-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.5-x86.apk` | x86 设备 |
| `nj2me-0.6.5-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.5-legacy.apk` | ARMv5 老设备（API 5，不含手柄映射） |
| `nj2me-0.6.5-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.5-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.5-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.5-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.5.txt` | 全部资产的校验和 |

`versionCode` 为 **605**（`major * 10000 + minor * 100 + patch`）。签名与 0.6.0
及 0.5.50 起各版一致，可直接覆盖升级 0.6.4。现代 APK 的系统下限为 **API 24**，
FSR2 增强包为 **API 28**，老设备继续使用 legacy 包（API 5）。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2、libcurl 与 zlib。Windows 包包含 `nj2me.exe`、`SDL2.dll`、
`README.txt` 与相同示例，不包含 libcurl。Web 包解压后可用任意 HTTP 服务器打开；
在线版本位于 <https://lucinhu.github.io/nano_j2me/>。

## 其它

- 0.6.4 记录中“`SVGImage`、`SVGAnimator` 与 `SVGEventListener` 未实现”的三项缺口
  在本版关闭；M2G 已明确未实现的 SMIL/SVG 子集见本节开头及
  [M2G 记录](../notes/2026-12-27-m2g-jsr226.md)。
- 详细设计与证据见 [docs/VERIFICATION.md](../VERIFICATION.md)、
  [docs/PERFORMANCE.md](../PERFORMANCE.md) 与 `docs/notes/` 下的对应记录。
