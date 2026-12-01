# 全屏画布直接呈现：省掉每帧 19.7 MB 的第二次放大

`傲世三国志－群雄争霸_5633` 在自旋限速之后（见
`docs/notes/2026-11-29-yield-spin-pacing.md`）8× 还剩约 5.1 ms/帧。这篇笔记把它
定位到 **present 里把画布逻辑像素再放大进屏幕镜像的那一次拷贝**：8× 下
1920×2560×4 = 19.7 MB/帧，实测 6.8 ms。而 paint 期间每个绘制操作已经各自把
结果放大进了画布自己的物理镜像；全屏、不透明、整数倍时，这次拷贝在数学上
不可能改变一个像素。现在直接从画布镜像呈现，8× 降到 **约 2 ms/帧**，抽帧逐位
不变，Doom3 确定性闸门不变。

## 一、测量装置

与 11-27 面片笔记同一装置（桌面 headless + 确定性 + 常驻 Vulkan 镜面）：

```bash
./nj2me --port headless --size 240x320 --render-scale K --graphics vulkan \
  --resident --deterministic --run-frames 900 --fps 0 --stats \
  tests/games/傲世三国志－群雄争霸_5633.jar
```

对比二进制是同一份源码的两个构建：`/tmp/nj-r21-nodirect` 用
`-DNJ_PRESENT_CANVAS_DIRECT=0` 关掉新路径，`/tmp/nj-r21-vk` 是默认构建。

| 倍率 | 旧路径 user | 直接呈现 user | 旧路径 ms/帧 | 新 ms/帧 |
| --- | ---: | ---: | ---: | ---: |
| 1× | 0.092 s | 0.087 s | 0.10 | 0.10 |
| 2× | 0.227 s | 0.200 s | 0.25 | 0.22 |
| 4× | 0.573 s | 0.368 s | 0.64 | 0.41 |
| 8× | 6.605 s | **1.861 s** | 7.34 | **2.07** |

900 帧、`user` 时间；两边 `frames=900 paints=901 gfx=44084 tris=0 m3g=0
time=29.702s bytecodes=5,254,874 natives=1,851,558` 完全一致。低倍率省得少
（拷贝量按 k² 增长），8× 省下约 5.3 ms/帧（同机重复 ±10%）。

把 `clock()` 包在旧路径 present 的拷贝处（900 次）测得平均 **6.78 ms/次**，
与 19.7 MB 的读+写在标量代码下的量级吻合；上表的整 run 差值（约 5.3 ms/帧）
扣除测量噪声后一致。

## 二、为什么这次拷贝是纯浪费

- paint 期间每个 `drawImage`/`fillRect` 已经经 `hd_blit` 展开进画布自己的
  物理镜像（`nj_midp_gfx_init()` 在 `scale > 1` 时把 `g->mirror` 指向画布镜像），
  present 里的 `nj_gfx_draw_image(canvas → screen)` 是**第二次**展开。
- 整数倍最近邻满足「先合成后展开 == 先展开后合成」：每个逻辑像素的合成结果
  相同，物理像素只是把它复制 k×k 份。
- 画布不透明时，屏幕镜像里原来的内容（上一帧、3D 场景）不会透出，所以直接
  呈现画布镜像与旧路径逐像素相同。

半透明画布不满足第二条：旧路径把画布混到**屏幕镜像当前内容**上，而画布镜像
的背景是画布自己的上一帧。SSAA 的屏幕镜像是超采样目标，要先 resolve 才能呈现。

素材滤波不构成障碍（最初保守地把它列进条件，后来放开）：滤波是在 paint 期间
对**每次绘制**做的，画布镜像里存的已经是滤波后的结果；旧路径的
`drawImage(canvas → screen)` 源和目标都是 k 倍，走的是 `hd_image()` 命中的
1:1 行拷贝，没有再滤波。所以「呈现画布镜像」与「拷贝画布镜像再呈现」逐像素
相同，NEAREST / 平滑 / pixel-art / FSR1 都一样。

## 三、判定条件与回退

`present_canvas_direct()`（`src/midp/nj_lib_lcdui.c`）要求全部成立：

- `port->display_hd` 存在，`render_quality.scale >= 2`，`ssaa == 1`；
- 呈现后端接受任意表面（`port->hd_present_any_surface`，见第六节的更正：
  Vulkan 常驻呈现只 blit 它自己 adopt 的屏幕镜像，因此不满足）；
- 画布尺寸等于屏幕（`view->width == scr->width` 等）；
- 画布不透明（ARGB8888 扫 alpha，非 ARGB 视为不透明）；
- 当前没有视频 overlay（`nj_media_video_overlay()` 为 0，overlay 画在画布之后）；
- 画布镜像存在且 `mirror.scale` 等于屏幕镜像的 scale。

任一条件不满足就走原来的 `nj_gfx_draw_image(canvas → screen)`。
`nj_midp_hd_present_image()` 在呈现时还会再查一次镜像（scale 可能因改画质或
常驻同步失败而变），失败则当场补一次展开再走 `nj_midp_hd_present()`。

开关是 `include/nj2me/nj_config.h` 的 `NJ_PRESENT_CANVAS_DIRECT`（默认 1，
编译期），方便同一份源码做 A/B。

## 四、实现

- `src/midp/nj_hd_surfaces.c`：`nj_midp_hd_present()` 的主体抽成
  `static int hd_present_frame(nj_vm *, nj_render_mirror *)`（sync → ssaa==2 的
  resolve → `display_hd`）；新增
  `int nj_midp_hd_present_image(nj_vm *, const nj_image *)`，按 `image->pixels`
  在 `vm->hd_store` 的 entries[1..31] 里找画布镜像，要求尺寸与 scale 匹配。
- `src/midp/nj_lib_lcdui.c`：`nj_midp_present()` 里先算 `video_active`，画布
  blit 处决定 `direct`；`direct` 时把 blit 的 `mirror` 置空（只更新逻辑屏
  给 `display_present()`/截图/回退用），末尾先试
  `nj_midp_hd_present_image()`，失败再补展开。
- `src/midp/nj_midp.h`：新增声明与注释。

逻辑屏仍然每帧更新（约 77 K 像素，0.1 ms），所以非 HD 端口、`display_present()`
与所有回退看到的都是同一幅图。

## 五、验证

- 与 HEAD `fff914b6` 的干净构建 `/tmp/nj-gate/nj2me-base` 比 8× 抽帧
  （120 帧、dump-every 10，12 个 PPM）全部逐字节相同；
- Doom3 确定性闸门（200 帧、8×、resident、dump-every 60）三帧
  `846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047`，与 HEAD 基线
  一致（Doom3 的画布是透明的，本路径不生效）；
- `合金弹头4(完美汉化版)_4053`、`合金弹头2011_5629`、`1942空战_10403`
  同装置 60 帧、dump-every 20，旧/新路径全部逐字节相同；
- 素材采样放开后（2026-11-29 晚）再验：同一 2D 标题 120 帧、dump-every 40、
  8×，`--asset-filter` 取 `nearest` / `fsr1` / `pixel-art` 三种，各自与
  `/tmp/nj-gate/nj2me-base`（旧 present 路径）逐字节相同；200 帧 user 时间
  `fsr1` 3.950 → 2.820 s、`pixel-art` 2.617 → 1.503 s（`nearest` 0.498 → 0.493 s）；
- `build/`（软件）223/223、`/tmp/nj-r21-vk`（Vulkan）225/225，
  含 `check_yield_pace`、`check_android_java`、`test_gfx_vulkan`；
- `bash tools/corpus_fatal.sh build/nj2me tests/games 8`：fatal 0 / 404，known 2。

## 六、后续

- 半透明与非全屏画布仍付这次拷贝（画布镜像不能单独代表整帧）。
- 滤波模式现在也只是省掉了 present 的拷贝；滤波本身在 paint 里仍按每次绘制
  跑，`fsr1` 在 8× 下仍约 14 ms/帧（`pixel-art` 约 7.5 ms）。按图像身份缓存
  滤波结果是候选方向。
- 3D 标题的成本不在这里。Doom3 8× 现在约 8.2 ms/帧（1× 1.9 ms），常驻
  导出只有约 18 帧触发了完整导出（约 1.6 ms/次），大头仍是每帧约 4.2 次
  全屏 2D 展开（gprof：`nj_region_draw` 53.85%、835 次/200 帧、约 1 ms/次）。
  那是 M3.2（GPU 2D quad）的活儿，见
  `docs/notes/2026-11-28-gpu-2d-composition-plan.md`。

## 七、更正（2026-11-30）：Vulkan 常驻呈现不接受别处的表面

0.5.55 发布后有真机报告（3× + FSR2 时域放大）：2D 标题出现人物精灵、
顶部状态面板缺失，Minecraft 显示异常。AVD 上（Goldfish GFXStream + RTX
5080）用同一配置复现不出差异：直接呈现与 `NJ_PRESENT_CANVAS_DIRECT=0` 的
构建截图逐字节相同，`tests/flashdemo` 也证明画面是逐帧更新的，不是冻结。

但读码发现一条不该被假设掉的契约：`nj_vk_renderer_present_frame()`
（`src/port/vulkan/nj_gfx_vulkan.c`）blit 的是它自己 adopt 的常驻屏幕镜像，
并且只上传 `hd_mirror_sync` 报告 touched 的 CPU 帧；把另一块同倍率表面交给
它，不在它的契约里。于是加了 `port->hd_present_any_surface`：

- headless / SDL2 / Android 的 GL 与软件呈现都直接上传传入的 `frame`，
  置 1；
- Vulkan 常驻呈现在安装 `hd_present_frame` 时置 0，VM 因此仍把画布展开进
  屏幕镜像再呈现——即 0.5.54 的老路径。

代价只有那一次 1:1 拷贝（3× 时约 1 ms/帧，8× 时约 6.8 ms/帧）；仍然逐字节
等价（同一确定性标题 8× 120 帧，直接路径与 `-DNJ_PRESENT_CANVAS_DIRECT=0`
构建的抽帧完全相同）。要恢复这项优化，得先让 Vulkan 呈现按传入表面工作
（上传/绑定该表面的纹理），再在真机上验证 FSR2 与半尺寸上传的组合。

## 八、再更正（2026-11-30 晚）：直接呈现能工作，0.5.56 的 0 是保守而非结论

第七节的结论是「要恢复这项优化，得先让 Vulkan 呈现按传入表面工作」。实现了
这版契约并在 AVD 上重测，结论是：**它能工作，而且 8× 下快 6.7×**。

实现（当前工作树，准备提交）：

- `nj_vk_renderer_present_frame()` 识别 `foreign = resident->surface != frame`；
  半尺寸上传与整帧 `mirror_import_rect()` 都接受外来帧，导入后置
  `resident_dirty`，保证下一次 CPU 访问先导出；
- 半尺寸采样表按源帧尺寸重建（`present_src_w/present_src_h`）；
- attach 时 `hd_present_any_surface = port->render_fsr2 ? 0 : 1`；
- VM 侧 `present_canvas_direct()` 在 `render_quality.fsr2` 时返回 0。

AVD 实测（x86_64、Goldfish GFXStream、8×、resident、半尺寸上传默认开）：

- 0.5.56 发布版（`hd_present_any_surface=0`，画布展开进屏幕镜像）：
  `tests/flashdemo` **53.8 fps**；
- 本补丁（直接呈现）：**351–362 fps**，同场景隔 2 秒的两张截图不同（逐帧
  更新）；`small dedupe src=1920x2560 dst=540x720` 的 import 次数与 flashdemo
  的 100 ms 重绘节拍一致（约 3% 的调用）；
- 傲世三国志 8×：`direct: on` 每帧生效，`foreign` 恒为 0 —— 常驻镜像在第一次
  呈现时就 adopt 了画布伴生帧（`resident->surface == frame`），外来帧分支只是
  保单。

关于「冻结」的更正：上一版记录说 8× 下 flashdemo 画面冻结、半尺寸
`dedupe 598/600`，原因是我把 fixture push 成了 `flash.jar` 而不是
`flashdemo.jar`，那些运行实际重启的是傲世三国志的静态提示画面——静止画面
本来就该 dedupe。用正确的 jar 重测后，直接呈现与 0.5.56 一样逐帧更新。

FSR2 仍不放开：`present_canvas_direct()` 在 `render_quality.fsr2` 时返回 0，
因为 FSR2 后处理拥有它自己上传并放大的帧，0.5.55 的真机故障正是这个组合
（3× + FSR2），而 AVD 没有 FSR2 的 x86_64 包，无法验证。要让 FSR2 也走直接
呈现，得让后处理按传入表面绑定采样，并在真机上验证 3× + 半尺寸的组合。

桌面验证：Doom3 8× 闸门 `846057676cfed67a` / `543cc0ea37d9d37d` /
`30564de52ed86047` 不变；傲世三国志 8× 900 帧 2.53 s（与改动前一致，headless
不走 Vulkan 呈现）；`/tmp/nj-r21-vk` 全量 226/226 通过。

结论：非 FSR2 的 Vulkan 直接呈现重新启用；FSR2 保持展开路径；headless、
SDL2 与 GL 路径不变。

## 九、遗留

- ~~Vulkan 呈现把整帧画满整个窗口~~ 已修（第十节）：呈现器现在接受端口给出的
  目标矩形，与软件路径的整数 fit 一致。
- FSR2 + 直接呈现仍待真机验证（3×、半尺寸、时域放大三者一起）；验证前
  `present_canvas_direct()` 在 `render_quality.fsr2` 时保持返回 0。
- 查 FSR2 的接线（`src/midp/nj_m3g_temporal.inc`、`src/port/fsr2/`）后确认：
  时域放大只作用于 M3G 的 3D 帧（`nj_fsr2_dispatch` 写入 `hd->pixels`），纯 2D
  画布路径根本不会走到它。所以这条护栏是保险而非必要——但真机报告的组合无法
  在 AVD 上复现，仍按保守处理；若 0.5.56 之后仍有 3× + FSR2 的异常，问题应
  在 M3G 时域路径而非画布呈现，需另查。
- AVD 实测（x86_64 Vulkan + FSR2 SDK，3×）：flashdemo 693 fps、傲世三国志
  582 fps，画面正确且逐帧更新（护栏让 Vulkan 走回展开路径）。

## 十、修复（2026-12-01）：Vulkan 呈现的几何取自端口的 fit

第九节记的几何差异不是 swapchain 尺寸问题：日志 `display_init: logical 240x320,
window 1080x2400` 与 `window buffer 1080x2400` 说明窗口本身就是整屏，软件路径
靠 `android_fit_view()` 的整数倍 fit（再加上超采样/缩放/平移）把 240x320 放进
`1080x2400` 里 pad-free 的那一段（这台 1080 宽的 AVD 上是 4×、960x1280、y=88），
Vulkan 呈现却自己做了居中的 aspect-fit，于是画满整窗、被键区盖住下半。

修法：把矩形的来源统一到端口。

- `nj_port` 新增可选钩子
  `void (*hd_present_view)(void *ud, int x, int y, int w, int h, int win_w, int win_h)`；
- `src/port/android/nj_port_android.c` 在走 `hd_present_frame()` 之前，用与软件
  路径同一个 `android_fit_view(s, s->win_w, s->win_h, 0, &v)` 算矩形；只有
  「整幅逻辑屏」（`v.sx == v.sy == 0 && v.sw == s->width && v.sh == s->height`）
  才把矩形交出去——呈现器画的是整帧，检测到的子区域（`det_*`）仍回退到居中
  aspect-fit，语义不变；
- `nj_vk_renderer_present_view()` 把矩形按 `swapchain extent / window 尺寸`换算后
  存进 renderer，`present_frame()` 用完即清（一次一帧），并裁剪到 renderpass
  范围；没收到矩形的帧仍走原来的居中 fit（桌面、测试与没有该钩子的端口不受
  影响）。

AVD 实测（x86_64、Goldfish GFXStream、`window 1080x2400`、pad-free 4×）：

| 配置 | 路径 | 布局 | 呈现 |
|---|---|---|---|
| 8×、Vulkan | 直接呈现（半尺寸上传） | 960x1280 @ (60,88)，键区在下 | 192 fps（静态画面） |
| 3×、Vulkan | 直接呈现 | 同上 | 422 fps |
| 3×、Vulkan、FSR2 | 展开路径（护栏） | 同上 | 逐帧更新 |

三张截图里游戏区域都是 rows 88..1367、宽 960，与 0.5.56 软件路径逐像素同构
（`rel8.png` 的布局），键区从 ~1440 开始，不再覆盖画面。

桌面不受影响：Doom3 8× 闸门 `846057676cfed67a` / `543cc0ea37d9d37d` /
`30564de52ed86047` 不变；`/tmp/nj-r21-vk` 226/226、`build/` 224/224 通过；
傲世三国志 900 帧 3× 0.80 s、8× 3.12 s 墙钟。

同一处还有一个更隐蔽的伴生问题：触摸映射（`android_touch()` 用
`s->view_scale` / `s->view_off_x/y`）只由 `android_publish_view()` 更新，而这条
路径在直接呈现下从不调用它，于是画面被 letterbox 之后，手指落在画面上的点会
被当成画外（默认 `view_scale=1`、`view_off=0`，轻则坐标错位、重则夹到边缘）。
修法是在同一分支里把 fit 发布出去——即使呈现器回退到居中 fit 也发布，因为输入
映射与呈现器怎么摆放是两件事。

`tests/multitouchdemo` 实测（8× 路径、pad-free 4×、`view_off=(60,88)`、
`scale=4`）：在窗口 `(540,728)` 点一下，运行时打印 `CANVAS down 120 160`，fixture
把红点画在手指下——`(540-60)/4=120`、`(728-88)/4=160`。修复前同一击会被夹到
逻辑屏边角。

## 十一、复测：用户报告的两款标题

真机报告里点名的是 `孤岛余生2` 与 `MinecraftJ2ME_PE_0.6.1_V2.2`，两者都是画布
路径（后者的世界是自带软光栅，不走 M3G），所以在 AVD 上用带本节修复的
x86_64 Vulkan 包直接复测：

- `MinecraftJ2ME_PE_0.6.1_V2.2.jar`、3×、Vulkan 直接呈现：菜单、`Select world`、
  建世界、世界生成与进入游戏全部正常；游戏区仍是 960x1280 @ (60,88)，快捷栏与
  状态文字都在画面内，键区在其下方。修复前同一条路径（0.5.55）在这台模拟器上
  的画面来自未更新的镜像。
- `孤岛余生2_5633.jar`、3×：语言选择与主菜单正常（0.5.55 的精灵/状态面板缺失在
  模拟器上复现不出来，只能靠上述机制修复与真机确认）。
- FSR2 与画布直接呈现的组合仍被 `present_canvas_direct()` 排除：`FSR2` 的
  `bind/release` 只挂在 M3G 的 `bindTarget` 上（`src/midp/nj_m3g_temporal.inc`），
  实测 `3D城市桌球` 与 `3D激爆拳击` 在 AVD 上 `triangles=0`、从未 dispatch，因此
  该护栏只影响请求 FSR2 的 3D 标题，不影响上面两款。
