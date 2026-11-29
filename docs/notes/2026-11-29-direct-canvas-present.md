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
的背景是画布自己的上一帧。素材滤波也不满足：滤波按单次绘制作用在源图上，
`expand(各次滤波结果)` 与 `filter(合成结果)` 不同。SSAA 的屏幕镜像是超采样
目标，要先 resolve 才能呈现。

## 三、判定条件与回退

`present_canvas_direct()`（`src/midp/nj_lib_lcdui.c`）要求全部成立：

- `port->display_hd` 存在，`render_quality.scale >= 2`，`ssaa == 1`；
- `smooth_assets == NJ_ASSET_NEAREST`（默认值）；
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
- `build/`（软件）223/223、`/tmp/nj-r21-vk`（Vulkan）225/225，
  含 `check_yield_pace`、`check_android_java`、`test_gfx_vulkan`；
- `bash tools/corpus_fatal.sh build/nj2me tests/games 8`：fatal 0 / 404，known 2。

## 六、后续

- 素材滤波（pixel-art/FSR1）与半透明/非全屏画布仍付这次拷贝；滤波模式下
  若要省，需要让 present 直接呈现「按合成结果滤波」的镜像，而不是逐次滤波
  的合成。
- 3D 标题的成本不在这里。Doom3 8× 现在约 8.2 ms/帧（1× 1.9 ms），常驻
  导出只有约 18 帧触发了完整导出（约 1.6 ms/次），大头仍是每帧约 4.2 次
  全屏 2D 展开（gprof：`nj_region_draw` 53.85%、835 次/200 帧、约 1 ms/次）。
  那是 M3.2（GPU 2D quad）的活儿，见
  `docs/notes/2026-11-28-gpu-2d-composition-plan.md`。
