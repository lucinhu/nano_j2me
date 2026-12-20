# nano_j2me 0.6.0

0.6.0 是 0.5.68 之后的下一个版本。这一版新增小端 MIPS32
JIT，扩展 x86-64 JIT，加入 libretro 的本地 JAD、网络、Bluetooth 与设备输入
支持，以及原创的 MIT General MIDI 音源；同时集中优化 VM/JIT、M3G/Lcdui
光栅和图像绘制，并修复兼容性与发布构建中的若干问题。本版同时提供 Linux
x86_64、Windows x86_64 与 Web 预构建包。

## 新特性

### JIT 与执行引擎

- 新增小端 MIPS32（O32 ABI）基线 JIT 后端，只使用 MIPS-I 整数指令，不依赖
  FPU；用 `NJ_ENABLE_JIT=1` 选择。
- x86-64 JIT 扩展静态字段、类型化数组、long 算术与向后跳转，并加入
  leaf/loop 方法准入、two-way inline cache 和更轻量的 probe-mask 刷新。
- VM 缓存已解析的 C-to-Java 方法引用，避免重复的虚拟分派；解释器为受保护
  短循环加入帧槽执行，并共享字节码元数据。
- JIT 仍是可选项，默认使用解释器。发布包中只有
  `nj2me-0.6.0-arm64-v8a-vulkan-fsr2.apk` 打开 arm64 JIT；其余包使用解释器。

### libretro

- 可直接加载本地 `.jad` 套件：JAR 需位于同目录，按 `MIDlet-Jar-URL` 解析，
  并检查 `MIDlet-Jar-Size`；JAD 属性会覆盖 JAR manifest。JAD 上限 65,535
  字节，JAR 上限 64 MiB，远程 URL 和目录加载仍不支持。
- 新增可选的 Network（HTTP/HTTPS/TCP，需要 libcurl 构建）、Linux BlueZ
  Bluetooth（查询适配器与已配对设备，支持 `btspp://` 直连，频道 1–30）、
  设备传感器（加速度计、陀螺仪、环境光）和震动选项。
- 这些选项默认关闭；确定性时序会强制关闭网络、Bluetooth 和传感器。网络或
  Bluetooth 后端启用后，该会话不能使用手动即时存档与 rewind，游戏自身的
  RecordStore 存档不受影响。
- HTTP/HTTPS 在游戏会话内复用连接；卸载内容会中断尚未完成的 HTTP、TCP
  与 Bluetooth 等待。
- `nano_j2me_libretro.info` 的 `supported_extensions` 增加 `jad`，配套手册、
  libretro-super 补丁与仓库内的上游提交快照同步更新到 0.6.0。

### MIDI

- 新增原创的 MIT General MIDI 音源，由构建时的 Python 脚本合成；本机非交叉
  构建默认启用，交叉构建需显式打开 `NJ_MIDI_GM`。Android APK 不带生成的
  乐器库，仍优先使用平台合成器，内置渲染器作为回退。
- 改进 MIDI 时序与兼容性，修复 Nokia Sound 与部分 Canvas 重复输入、音效
  问题。

### 性能与兼容性

- M3G 光栅：跨不相交扫描线带并行批处理、复用变换后的顶点、固定点深度步进、
  整数像素运算、跳过被完全遮挡的等深度 span、复用水平面扫描线深度，并优化
  纹理坐标边界与 RGBA span。小批次（可见像素工作量低于 8192）改为串行，
  避免只有一个大三角时白付线程调度成本。
- Lcdui/drawRGB：裁剪后再暂存、单遍 RGB565 绘制、可选图形加速路径与并行
  行转换；Canvas 边界计算也做了精简。
- 图像解码与 HD 过滤路径优化；保存状态恢复跳过空闲堆后缀，复用释放后内存，
  并保留已恢复会话的 libretro 时钟。
- RMS 保存合并小字段写入并缓冲；内置 `Vector`/`Integer` 布局安全时走无 Java
  调用的快速读取。常量池缓存满 8192 项时会清空重试，而不是让正常解析失败。
- CMake 按端口、runner 和测试注册拆分模块；ELF 符号检查改为单遍扫描，减少
  重复编译公共头文件。

## 修复

- 修复 `GameCanvas` 在首次显示绘制前提前 flush 时丢失重绘的问题。
- 修复客户端路径拼接的边界检查，避免过长目录名或文件名在复制前溢出。
- 修复 M3G 等深度遮挡中的深度并列处理，以及 FSR2 构建中
  `src/midp/m3g/temporal.inc` 调用 `sw_tri_band` 少传 `cut` 参数导致的编译
  失败；`nj2me-0.6.0-arm64-v8a-vulkan-fsr2.apk` 现在可以正常构建。
- 修复测试与 sanitizer 检查：`test_mascot_accel` 在销毁 VM 后补上
  `nj_port_shutdown()`，消除 headless 端口泄漏；sanitized 构建中的
  `test_libretro_frontend` 链接 ASan/UBSan 运行时，修复 5 个前端测试因
  `ASan runtime does not come first` 失败的问题。
- 修复 Windows MinGW 构建中直接调用 `setenv()` 导致的编译失败：改用跨平台的
  `NJ_CLI_SETENV()`（Windows 使用 `_putenv_s`）。
- Linux 桌面包按文档声明的 glibc 2.17 符号基线构建（Zig
  `x86_64-linux-gnu.2.17`），不再继承构建机的较新 glibc 要求。
- 0.5.68 的 Vulkan 常驻镜面暂存缓冲 flush 与子矩形纹理采样修复保持有效。

## 验证

- `cmake --build build -j 24` 与 `ctest --test-dir build --output-on-failure
  -j 24`：规范套件 **231/231** 通过。
- `NJ_SAN_BUILD=/tmp/nj2me-sanitize-0.6.0 tools/run_sanitized_tests.sh`：
  ASan + UBSan + LSan 全量 **231/231** 通过。
- `tools/check_android_java.sh`：**1423** 项检查通过，0 失败。
- `tools/check_libretro_submission_bundle.sh --source-only`：**22/22** 通过。
- 八个平台的 libretro 核心全部构建成功；`tools/check_libretro_submission_bundle.sh
  --dist build/libretro-dist`：**38/38** 通过。
- `tools/build_android_apks.sh --out build/release-0.6.0 --fsr2-sdk
  .local-tools/debug-runs/fsr2-sdk/install`：6 个 APK 构建成功并通过
  versionCode、versionName、minSdk、ABI 与签名检查。
- Linux x86_64 发布包通过 `--version` 与 120 帧 headless `keysdemo.jar` 冒烟
  测试；`objdump -T` 显示所需最高 GLIBC 符号为 2.17。
- Windows x86_64 发布包在 Wine 下通过 `nj2me.exe --version` 与 60 帧
  headless `keysdemo.jar` 冒烟测试。
- Web 构建通过 `tools/check_web.sh --all --smoke`：Node API 36/36、42-title
  corpus 47/47、真实浏览器 45/45、smoke 7/7，主题检查通过。
- 新增并运行 `tools/check_release_version.py`，校验 CMake、头文件、libretro
  `.info` 和 Android 版本码之间的关系。

## 下载与升级

| 文件 | 适用 |
| --- | --- |
| `nj2me-0.6.0-arm64-v8a.apk` | 现代 arm64 手机（推荐） |
| `nj2me-0.6.0-armeabi-v7a.apk` | 32 位 arm 设备 |
| `nj2me-0.6.0-x86_64.apk` | x86_64 平板 / 模拟器 |
| `nj2me-0.6.0-x86.apk` | x86 设备 |
| `nj2me-0.6.0-arm64-v8a-vulkan-fsr2.apk` | arm64 + AMD FSR2 时域放大 + JIT（实验性） |
| `nj2me-0.6.0-legacy.apk` | ARMv5 老设备（API 5） |
| `nj2me-0.6.0-linux-x86_64.tar.gz` | Linux x86_64 桌面客户端 |
| `nj2me-0.6.0-windows-x86_64.zip` | Windows x86_64 桌面客户端 |
| `nj2me-0.6.0-web.zip` | Web 版静态站点（WASM） |
| `nj2me-0.6.0-libretro-cores.zip` | 八个平台的 libretro 核心（含许可证文档） |
| `SHA256SUMS-0.6.0.txt` | 全部资产的校验和 |

`versionCode` 为 **600**。Android 版本码现在按
`major * 10000 + minor * 100 + patch` 计算（0.5.68 为 568，0.6.0 为 600），
不再把点号直接删掉；从 0.5.x 安装包可以直接升级。签名与 0.5.50 起各版一致。

现代 APK 的系统下限为 **API 24**，FSR2 增强包为 **API 28**，老设备继续使用
legacy 包（API 5）。

Linux 桌面包包含 `nj2me`、`README.txt`、`LICENSE` 和五个示例 JAR；运行时使用
系统的 SDL2（建议 2.0.18+）、libcurl 7.85+ 与 zlib。Windows 包包含
`nj2me.exe`、`SDL2.dll`、`README.txt` 与相同示例，不包含 libcurl，因此
HTTP/datagram 等联网功能不可用。Web 包是静态站点，解压后可用任意 HTTP
服务器打开；在线版本位于 <https://lucinhu.github.io/nano_j2me/>。Arch Linux
用户可以从 AUR 安装 `nano-j2me`。

## 其它

- JIT 与 libretro 的网络、Bluetooth、传感器、震动都为显式选项；默认解释器
  和关闭状态保持不变。确定性回放会关闭上述外部输入。
- `nj2me-0.6.0-arm64-v8a-vulkan-fsr2.apk` 仍是实验性组合包，只在 arm64、
  API 28+ 设备上使用。
- Android APK 不携带构建时生成的 General MIDI 乐器库；平台 MIDI 合成器仍是
  首选，内置渲染器保留为回退，并继续支持 `MIDIControl`。
- libretro 的网络/Bluetooth 选项依赖构建后端：没有 libcurl 或 BlueZ 的构建
  不会显示对应选项；已启用的引擎不会因卸载内容而保留连接。
