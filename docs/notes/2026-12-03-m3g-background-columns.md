# M3G 背景图采样：按列预计算映射表

## 问题

`m3g_background_image()`（`src/midp/nj_lib_m3g.c`）在软件/GLES2 路径上把 MIDP
`Background` 的图片视图逐像素采样到渲染目标。采样列只由输出列决定，但旧实现把
「两个 double + 一次除法」放在每行每像素的内层循环里重算一遍：

```c
double sxf = ((double)x - (double)vx + 0.5) * (double)cw / (double)vw;
```

1080p 级别的目标、两倍镜像尺寸时这是一帧数十万次浮点除法。

## 改动

进入行循环前先按输出列算一次源列，存进 `int *cols`（`span = x1 - x0`，
上限 1 MiB 列，超出或分配失败时退回原循环）。表项使用**与旧代码完全相同的表达式与
截断规则**，因此采样到的 texel 与逐像素版本逐一相同；REPEAT（immode 33）的取模、
裁剪越界（-1）也都在建表时处理。

## 证据

确定性回放（`--deterministic --port headless --graphics software`，软件镜像路径与
GLES2 端口走同一段 CPU 代码），Doom3：

- 2× 进入游戏后第 40/80/120/160/200/240 帧与原实现**逐字节相同**（sha256 一致），
  `stats` 的 `frames/paints/gfx/tris` 也完全一致。
- 2×/4× 标题帧（40/80/…/200）逐字节相同。
- 400 帧进入游戏的回放（RTX 5080，`--fps 1000`）CPU 时间：原实现
  user 5.823/6.021/5.960 s（中位 5.960），新实现 5.624/5.833/5.638 s（中位 5.638）
  ⇒ **−5.4 %**；墙钟 6.001 → 5.812 s（−2.9 %）。标题画面无可测差异（该场景不依赖
  背景图采样）。
- Android 标准包 2× Doom3 标题已被垂直同步钉在约 60 fps，设备端该场景测不出差异；
  收益出现在 CPU 更紧张的重场景/低端机上。

## 验证

- 确定性像素对照：2×/4× 标题帧与 2× 进入游戏帧全部一致。
- `ctest`：GPU 238/238、软件 224/224；`tools/check_android_java.sh` ok。
- 回退路径：`span > (1 << 20)` 或 `malloc` 失败时仍走旧循环，行为不变。

## 复现

```sh
ninja -C .local-tools/debug-runs/fsr-quality-gl/build   # 或任一构建树
./build/nj2me --deterministic --port headless --graphics software \
  --render-scale 2 --ssaa 1 --asset-filter pixel-art --size 240x320 \
  --heap 16 --no-heap-grow --fps 1000 --run-frames 240 --dump-every 40 \
  --dump-frames /tmp/frames/ \
  --keys '200:down:down,205:down:up,215:fire:down,216:fire:up' \
  --fs-dir .local-tools/debug-runs/game-api-replay/retail/doom3/fs \
  --rms-dir .local-tools/debug-runs/game-api-replay/retail/doom3/rms \
  tests/games/毁灭战士3_10598.jar
```
