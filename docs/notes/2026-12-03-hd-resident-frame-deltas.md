# 常驻高清镜像与逐包路径的帧差异（2026-12-03）

常驻高清镜像（`--resident` / Android `debug.nj2me.vk_resident`）把颜色和深度留在
GPU 上，桌面 8× 场内比逐包路径快 2–2.5×，但一直是 opt-in。一直没有默认开启的原因
不是性能，而是**它不可能与逐包路径逐位相同**：逐包路径每个包都把深度从 CPU 的
24 位 depth key 数组导入、再导出，而常驻路径一直持有 GPU 的 float32 深度。落在两种
网格之间的深度比较会给出不同结果，剪影与半透明 cutout 粒子的层叠就会差一两个 level。
另外 2D 与 3D 写同一面镜子的交错顺序在两条路径上不同，合成过程中的舍入也会有微小差别。

本文件量化这个差异，并给出一个可重复的容差闸门，供后续把常驻路径从 opt-in 推成默认
（或者发现某次改动把它推坏）时使用。

## 一、测量方法

`tools/check_hd_resident_frames.py`（本轮新增）：

```bash
tools/check_hd_resident_frames.py --nj2me /tmp/nj-suite-gpu/nj2me \
    --jar tests/games/毁灭战士3_10598.jar --scale 4 --frames 200 --every 40 \
    --keep /tmp/gate
```

它用 `--deterministic` 分别跑逐包与 `--resident` 两遍，同一 `--dump-every` 转储帧，
然后逐帧比较：

- 两次运行的 `stats:` 几何量（frames/paints/gfx/tris/m3g）必须相同——少画或多画
  一个三角形是硬失败，不是容差问题；
- 变化像素占比不得超过 `--max-changed`（默认 4.0%）；
- 单通道最大差不得超过 `--max-delta`（默认 64）；
- `tris=0` 的纯 2D 帧必须逐字节相同。

## 二、结果

夹具：`tests/games/毁灭战士3_10598.jar`，确定性回放，pixel-art 素材采样，
`--deterministic`，帧号取转储点。差异统计为「任一通道不同」的像素。

| 场景 | 帧 | 变化像素 | 最大差 | p99 | 结论 |
| --- | --- | --- | --- | --- | --- |
| 1×（无高清放大） | 80/160 | 0 | 0 | 0 | 逐字节相同 |
| 4×，2D 标题帧（未进 3D） | 40/80 | 0 | 0 | 0 | 逐字节相同 |
| 4×，第一个 3D 帧（标题动画淡入） | 120 | 3.20% | 10 | 7 | 全画面低幅度抖动 |
| 4×，3D 标题动画稳定段 | 160/200 | 1.35% | 39 | 23 | 限制在 logo 区域（y ≤ 828） |
| 4×，游戏中（进 NEW GAME 后） | 240/320 | 0.03% | 12 | — | 只有极小区域（约 370 px） |
| 2×，3D 标题动画 | 160 | 1.34% | 39 | 23 | 与 4× 同量级 |

同一闸门带按键跑进 NEW GAME（`--keys '200:down:down,205:down:up,215:fire:down,216:fire:up'`，
帧 80/160/240/320）：变化率 0 / 1.35% / 0.03% / 0.03%，最大差 0/39/12/12，
几何量始终 `paints=3 gfx=1345 tris=568730 m3g=36866`——确定性回放在转场之后仍然可复现，
说明转场不会污染结论。

补充证据：

- 两次运行的几何计数完全一致（4×、320 帧：`paints=3 gfx=1345 tris=568730 m3g=36866`），
  说明差异不是「少画了东西」，而是同一批提交在两条路径上解析不同。
- 1× 与纯 2D 帧逐位相同，说明差异来自高清 3D 的深度/合成语义，而不是导出或转储路径。
- 帧 120 的对比图（左逐包、中常驻、右 16× 放大差异）：
  `.local-tools/debug-runs/hd-resident-frame120.png`；两侧平均亮度都是 6.23，
  视觉上无法区分。
- 平移搜索显示差异不在 xy 方向错位（dy=dx=0 时平均差 0.055，其它 8 个方向 ≥3.4），
  即不是半像素/一像素的几何偏移。

## 三、性能对照（同一夹具，外部墙钟）

4×、200 帧、`--deterministic`、`--asset-filter pixel-art`、Doom3 标题画面：

| 路径 | 第 1 次 | 第 2 次 |
| --- | --- | --- |
| 逐包 | 2.85 s | 2.72 s |
| 常驻 | 1.70 s | 1.68 s |

即 4× 下 1.6–1.7×；8× 场内 2.0–2.5× 的数据见
[高清面片批处理的取舍](2026-11-27-hd-journal-batching.md) 与
[驻留会话实验结果](2026-11-27-hd-resident-session.md)。

注意 `--deterministic` 下 `--stats` 的 `time=`/`fps=` 是虚拟时钟（两遍一模一样），
不能用来比较性能；必须用外部墙钟。

## 四、模拟器上的实机收益（Android 默认已开启常驻）

需要澄清一点：**Android 构建里常驻高清镜像本来就是默认开启的**（Vulkan 交换链呈现
直接消费常驻镜像；`src/port/vulkan/nj_gfx_vulkan.c` 的 `want_resident = 1`，
`debug.nj2me.vk_resident=0` 才回退到旧的 GL/CPU 呈现）。只有桌面 CLI/SDL 仍然用
`--resident` / `NJ_VK_RESIDENT=1` 作为实验开关。所以上面那张差异表描述的正是
Android 用户当前看到的路径与旧路径之间的差别。

在 emulator-5554（`-gpu host`，宿主 RTX 5080，Android 16）上以 Doom3 标题动画、
HD 8×、Vulkan 面片渲染打开做 A/B，用 port 自己的 `stats: N fps` 行（每 5 秒一行，
`setprop debug.nj2me.stats 1`，启动后读一次属性）取稳定段最后 3 个窗口：

| 路径 | 稳定段 fps |
| --- | --- |
| 常驻镜像（Android 默认） | 19.7 / 22.6 / 22.7 / 22.1 |
| 逐包（`debug.nj2me.vk_resident=0`） | 7.4 / 7.8 / 5.9 / 6.2 |

即模拟器上 8× 约 **3.4–3.8×**（22 → 6.4 fps），与桌面 2.0–2.5× 的方向一致、幅度更大
（模拟器的 vkQueue 往返更贵）。这是本轮对「整帧镜面 GPU 驻留」目标最直接的实机证据。

Vulkan 交换链呈现路径有自己的统计（与 GLES2 的 `present stats:` 不同）：
`setprop debug.nj2me.vk_present_stats 1` 后每 60 帧打印
`vulkan: present stats frames=N import=… blit=… acquire=… queue=… ms small=N`。
8× Doom3 标题、常驻路径实测（两个窗口）：

| import | blit | acquire | queue | 半尺寸上传帧 |
| --- | --- | --- | --- | --- |
| 2.77 ms | 1.00 ms | 1.86 ms | 0.28 ms | 465 |
| 3.03 ms | 1.15 ms | 1.77 ms | 0.38 ms | 525 |

即约 6 ms/帧的呈现成本（22 fps 时帧周期约 45 ms），呈现不是当前瓶颈，`import`
（半尺寸 CPU 帧导入）是其中最大的一项。

## 五、当前结论与下一步

- 常驻路径的差异是**深度语义差**，幅度小且视觉不可见；不能作为逐位闸门，但可以作为
  容差闸门。`tools/check_hd_resident_frames.py` 已按此实现，4× Doom3 的标题帧与
  进场后帧（`--keys`）都通过。
- Android 已默认启用；桌面保持 opt-in。桌面若要默认开启，还缺两件事：
  1. 更多「真正进入 3D 场景」的夹具（目前只有 Doom3 的标题动画与 NEW GAME 后场景；
     另外 5 个 3D 游戏的行测在前 120 帧只有启动 2D 画面，未触发常驻路径）；
  2. 桌面 SDL/GL 呈现路径上的观感 A/B（那条路径仍要把镜像导出成 CPU 像素再上传）。
- 若将来要让两条路径逐位一致，需要在常驻路径每个包边界把 float 深度量化到 24 位
  key 网格（等于每包一次深度 resolve），这会抵消常驻路径的主要收益，因此不推荐。
