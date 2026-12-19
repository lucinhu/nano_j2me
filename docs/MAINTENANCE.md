# nano_j2me 维护指南

从[中文首页](../README.zh-CN.md)了解如何运行程序，从[架构说明](ARCHITECTURE.md)了解 VM 和移植层。下面按要修改的功能列出入口和验证方法。

## 构建与测试

| 任务 | 修改位置 |
| --- | --- |
| 新增公共构建选项、核心编译单元 | [CMakeLists.txt](../CMakeLists.txt) 的选项和 `NJ_SOURCES`。移植层若手工枚举源码，还要更新相应清单并运行 `python3 tools/check_port_sources.py` |
| 修改桌面、网络、嵌入式或 GLES2 移植层 | [NjPorts.cmake](../cmake/NjPorts.cmake) |
| 修改 CLI、Web 或 libretro 构建目标 | [NjRunners.cmake](../cmake/NjRunners.cmake) |
| 修改 MIDI 音色生成 | [NjGm.cmake](../cmake/NjGm.cmake) 和[音源说明](GM_BANK.md) |
| 添加测试数据 | [Fixtures.cmake](../cmake/tests/Fixtures.cmake) 和 [tools](../tools/) |
| 添加测试 | [cmake/tests](../cmake/tests/) 中对应的 Runtime、Integration、Formats、Media、Midlets 或 Libretro 模块。原生调用约定检查在 NativeChecks 中 |

各模块通过 `include` 共享项目根目录、构建目标和选项。保留原有的命令行选项和测试名，方便旧构建目录继续增量编译。嵌入到其他工程时可使用 `-DNJ_BUILD_TESTS=OFF`，避免向父项目注册测试。

## C 调用 Java 时的方法查找

[nj_vm.c](../src/core/nj_vm.c) 的 `vm_invoke` 处理普通虚调用、指定类调用和静态调用。`bridge_lookup` 缓存查找起点和命中的方法。继承的方法可能定义在父类中，所以查找起点必须单独保存。调用方可以复用同一块内存传入不同的方法名或签名。指针只用于选择槽，命中时还要检查字符串和静态标记。

缓存属于单个 VM，恢复快照时由 [nj_save.c](../src/core/nj_save.c) 清空。`NJ_BRIDGE_CACHE_SLOTS` 默认为 64，在 32 位平台上占 512 字节。可用 `-DNJ_BRIDGE_CACHE_SLOTS=1` 构建来强制所有调用共用一个槽，再运行 `test_vm` 和存档测试。修改缓存布局时，所有包含内部头文件的目标必须使用同一配置。

## LCDUI 模块

[入口文件](../src/midp/nj_lib_lcdui.c)保留共享字段、Java 类注册和静态初始化。下面的私有实现由入口按依赖顺序包含。添加移植时只编译入口文件。源码审计工具也会展开这些文件。

| 要修改的行为 | 对应实现 |
| --- | --- |
| 图像存储、屏幕、像素读写 | [绘图目标](../src/midp/lcdui/surfaces.inc)、[Image](../src/midp/lcdui/images.inc) |
| 基本图元、裁剪、贴图、字体、Nokia 扩展 | [Graphics](../src/midp/lcdui/graphics.inc)、[字体](../src/midp/lcdui/fonts.inc)、[DirectGraphics](../src/midp/lcdui/direct_graphics.inc) |
| 画布生命周期和首次显示、帧提交 | [Canvas](../src/midp/lcdui/canvas.inc)、[Display](../src/midp/lcdui/display.inc) |
| 命令、按键、触摸和内置界面绘制 | [命令](../src/midp/lcdui/commands.inc)、[事件分发](../src/midp/lcdui/input.inc)、[控件绘制](../src/midp/lcdui/widget_paint.inc) |
| Item、输入与选择、Form 和 List | [基础控件](../src/midp/lcdui/items.inc)、[编辑控件](../src/midp/lcdui/editors.inc)、[界面容器](../src/midp/lcdui/screens.inc) |

裁剪和坐标平移只读取目标、原点和必要的裁剪信息。[Graphics](../src/midp/lcdui/graphics.inc) 中的 `GFX_REPLACE_CLIP` 用于替换原裁剪框，`GFX_CLIP` 用于求交或平移。这两种模式只初始化几何字段，不能把返回值传给绘图函数。颜色、描边和异或状态保留在 Java 对象里。

## drawRGB 与 RGB565

[Graphics](../src/midp/lcdui/graphics.inc) 先验证整个 Java 数组视图，再按屏幕裁剪范围缩小读取区域。改变这个顺序会让完全离屏的调用漏报越界。零步长能用很短的数组重复铺满屏幕，负步长会反向取行。源和目标重叠时，所有可见源像素必须在写入前完成快照。

[RGB565 像素运算](../include/nj2me/nj_rgb565.h) 供[软件渲染器](../src/gfx/nj_gfx.c)和移植层共用。`nj_rgb565_paint_row` 要求源和目标分别按 4 和 2 字节对齐，且内存不重叠。行首未对齐时使用软件渲染器的安全读写路径。

修改后运行 `test_lcdui` 和 `test_gfx`。[绘制基准](../tools/bench_gfx.c) 的 `--rgb565` 比较 240×320 对齐画面及 37×29 非对齐图块，覆盖不透明、全透明、半透明和混合像素。比较每像素耗时前先确认各组输出校验值相同。

## GameCanvas 地图闪烁

游戏可以在 `setCurrent()` 后立即提交第一帧，并在系统处理首次显示请求前开始画下一帧。[显示调度](../src/midp/lcdui/display.inc)用 `NJ_MIDP_REPAINT_SHOW` 区分系统的首次显示与游戏主动调用的 `repaint()`。如果首次显示前已经 `flushGraphics()`，仍要递送可见性回调，并保留已提交的像素。局部提交只能改变指定区域。

[test_gamecanvas_flush](../tests/test_gamecanvas_flush.c) 不依赖游戏文件。它在首次显示前故意只画下一帧的上半屏，并通过输入队列发送数字键、方向键、长按重复和释放事件。修改绘制或输入分发后，运行 `ctest --test-dir build-check -R '^(test_gamecanvas_flush|check_flushdemo)$' --output-on-failure`。

本地有《鲁宾逊漂流记汉化版》702 版时，可另外启用[实包回放](../tools/check_robinson_map.py)。需要 Python 3、Pillow、NumPy 和约 420 MiB 临时空间。脚本在临时目录创建存档和逐帧图像，结束时清理。

```sh
cmake -S . -B build-check -DNJ_BUILD_TESTS=ON -DNJ_BUILD_CLI=ON \
  -DNJ_ROBINSON_JAR="/path/to/鲁宾逊漂流记汉化版_702.jar"
cmake --build build-check --target nj2me-cli test_gamecanvas_flush
ctest --test-dir build-check -R '^(test_gamecanvas_flush|check_robinson_map)$' --output-on-failure
```

回放检查第 730 到 1900 帧。它合并相邻重复画面，按地图每步 8 像素的位移对齐地形，在三张连续画面的重叠区域中检查只出现在中间一张的变化。连通区域达到 500 像素会报错。检查还要求有足够的画面变化和四向移动，避免停在剧情页时误报通过。细小闪烁和物理 LCD 扫描时序仍需结合设备观察。

## M3G 绘制字段

[字段清单](../src/core/nj_render_fields.def)同时生成内部槽号和只读查找表。每台 VM 首次访问时通过 `m3g_fof` 解析字段，失败仍抛出原异常，成功后仅缓存字段描述符。每次绘制都从当前 Java 对象重新读取数值和引用。浮点字段按位读取。恢复快照时由 [nj_save.c](../src/core/nj_save.c) 清空所有热字段。

启用 M3G 且启用热字段时，这 68 个槽在 32 位系统中额外占 272 字节。关闭任一功能就不占用这部分存储。修改清单后运行 `python3 tools/check_field_descs.py`，它会核对声明类型和静态标志。可以在另一构建目录使用 `-DNJ_ENABLE_HOT_FIELDS=0 -DNJ_M3G_FAST_PATHS=0`，分别给两个构建的 `test_m3g_targets` 传入不同的输出文件名，用 `cmp` 比较颜色和深度。

## 查找 M3G 绘制问题

[原生入口](../src/midp/nj_lib_m3g.c)保留 Java 类、字段、方法注册和场景对象管理。私有实现由同一个 C 编译单元按依赖顺序包含，移植层无需单独编译任何 `.inc` 文件。

| 观察到的现象 | 优先检查 |
| --- | --- |
| 顶点变形、裁剪错误、光照异常 | [geometry.inc](../src/midp/m3g/geometry.inc) 中的顶点读取、投影、裁剪和图元遍历 |
| 切换后端才出现错误 | [draw.inc](../src/midp/m3g/draw.inc) 的路径选择，以及 [accelerator.inc](../src/midp/m3g/accelerator.inc) 的命令收集、提交和回放 |
| 遮挡错误、纹理边缘不连续 | [raster.inc](../src/midp/m3g/raster.inc) 的深度缓冲、采样、混合和雾效，以及 [像素运算](../src/midp/m3g/pixels.h) |
| 三角形边缘缺像素或重复绘制 | [triangle.inc](../src/midp/m3g/triangle.inc) 中的剔除、边界、逐行插值及着色函数选择 |
| 只在某个像素格式、过滤或混合模式下出错 | [spans.inc](../src/midp/m3g/spans.inc) 中对应的专用循环，和通用 `sw_span` 对照 |
| 仅双核渲染出错 | [batch.inc](../src/midp/m3g/batch.inc) 的分区与顺序。各核处理互不重叠的行，同一批内要按提交顺序处理重叠图元 |

修改绘制循环时，先用下面的命令跑专项测试。另建一个目录，传入 `-DNJ_M3G_FAST_PATHS=0` 可以检查通用路径。比较结果要包含颜色、深度、行尾填充及边界保护字节。重复纹理在拼接处对舍入敏感，两个坐标各自除以插值分母。

```sh
cmake -S . -B build-check -G Ninja -DCMAKE_BUILD_TYPE=Release -DNJ_BUILD_TESTS=ON
cmake --build build-check --target test_m3g_pixels test_m3g_targets test_m3g_depth_iterator test_m3g_parallel
ctest --test-dir build-check -R '^test_m3g_(pixels|targets|depth_iterator|parallel)$' --output-on-failure
```

完整回归需要[首页所列的测试输入](../README.zh-CN.md#构建)。独立检查可写全局变量时，`tools/check_no_statics.sh` 默认分批并行编译，每批最多四个任务。内存有限时可用 `NJ_STATICS_JOBS=1 bash tools/check_no_statics.sh`。也可传入已编译的目标文件进行检查。

当深度平面的水平步长精确为零时，同一行复用首个像素的深度键。不能只根据定点近似是否为零判断，接近深度分界的数值仍需保留双精度回退。`test_m3g_parallel` 对照串行与并行的颜色和深度。[深度基准](../tools/bench_m3g_depth.c) 中的 `row_depth` 两项分别检查纯色和贴图三角形。

当深度测试开启且整行的深度键相同时，[深度检查](../src/midp/m3g/depth.h) 可以提前排除完全被挡住的长扫描线。这里用反向深度键，只有已存深度键全部严格大于当前值才能跳过着色。只看两端会丢失中间可见的像素。收集硬件加速候选片段时仍保留完整覆盖范围。深度基准的 `hidden` 两项检查输出、深度缓冲和绘制标志都没有变化。

### M3G 实现对照

- [KEmulator 的 LWJGL 后端](https://github.com/shinovon/KEmulator/blob/47ade3f83a7bf670b479581011c425372a275896/src/3d/emulator/graphics3D/lwjgl/Common3D.java#L537-L727)管理纹理对象并提交索引三角带。[场景队列](https://github.com/shinovon/KEmulator/blob/47ade3f83a7bf670b479581011c425372a275896/src/3d/emulator/graphics3D/m3g/RenderPipe.java#L119-L143)区分不透明与混合物体。nano_j2me 的双核绘制使用同一个分割位置，按提交顺序写各自的行。随意重排立即模式的绘制调用可能改变透明混合、相同深度或关闭深度写入时的画面。
- [FreeJ2ME 原版](https://github.com/hex007/freej2me/blob/eb4ac87e9a0b212ba701691eb67ee4892b2b1173/src/javax/microedition/m3g/Graphics3D.java#L80-L86)这个版本的四个 `render` 入口为空。[FreeJ2ME-Plus](https://github.com/TASEmulators/freej2me-plus/blob/88aaef26dfa4ee2a568d4fda9fdaeffa04732a34/src/javax/microedition/m3g/Graphics3D.java#L1932-L1955) 在软件光栅化时提前判断整行遮挡。这里借鉴提前剔除的思路，按本项目的深度方向、精度和双核写入规则独立实现，未引入外部源码或依赖。

## 历史资料

[发布说明](releases/)按版本保留。[优化记录](benchmarks/)保存早期性能对照，[技术笔记](notes/)保留具体问题的复现过程。当前行为和限制以[兼容性说明](COMPATIBILITY.md)和[已知限制](LIMITATIONS.md)为准。
