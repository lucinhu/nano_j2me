# 高清档位帧预算拆分：2× 已满帧，3×–8× 卡在镜面在 CPU 与 GPU 之间的搬运

日期：2026-12-03。对应 0.5.64 发布包（默认 2× 高清 + GL 最近邻呈现 +
GLES2 高清面片按批提交）。目标：量化默认 2× 到底把 16.7 ms 花在哪，以及
3×–8× 的代价是什么。

## 模拟器：每档实际帧时间

Android 16 模拟器（1080×2400，`-gpu host`，RTX 5080），0.5.64 x86_64 发布包，
Doom3 标题动画，`debug.nj2me.present_stats=1` 读 `frame ms`：

| 高清倍率 | frame 中位 | 等效 fps | draw 中位 | swap 中位 |
| --- | --- | --- | --- | --- |
| 2×（默认） | 16.97 ms | 59 | 0.53 ms | 0.62 ms |
| 3× | 49.72 ms | 20 | 1.08 ms | 1.42 ms |
| 4× | 69.22 ms | 14.5 | 1.53 ms | 1.65 ms |
| 8× | 136.78 ms | 7.3 | 4.90 ms | 6.59 ms |

结论：2× 已经在垂直同步附近（画质/流畅度平衡点成立）；3× 以上变慢
**不是呈现路径**（draw+swap 只占 5–12 %），而是"生产"阶段。

## 桌面：M3G 生产侧拆分（`-DNJ_M3G_PROFILE=1`）

同一提交、SDL2 离屏 GLES2、Doom3 确定性回放 300 帧：

| 倍率 | 总耗时 | 日志 pump | pump 占比 | walk | commits | 追加 |
| --- | --- | --- | --- | --- | --- | --- |
| 2× | 15.3 s | 454 ms / 371 次 | 18 % | 197 ms（1.3 %） | 1036 ms（6.8 %） | 51.7 ms |
| 8× | 63.3 s | 41.3 s / 385 次 | **65 %** | 212 ms（0.3 %） | 1014 ms（1.6 %） | 70.9 ms |

`pump` 是 M3G 日志把一批高清面片交给 GLES2 后端的时刻：后端为这批面片
做一次整镜面的颜色（8× 时 19.2 MB）+ 深度（19.6 MB）导入/导出，并等待
GPU 完成。倍率每翻一倍，这笔搬运按面积增长，所以 8× 时它吃掉三分之二
的帧时间。

## 结论与下一步

1. 2× 默认档没有可观的"生产"优化空间（已满帧），继续压 2× 只会省电，
   不会更流畅。
2. 3×–8× 的瓶颈是**整镜面颜色+深度在 CPU 与 GPU 之间来回搬**，不是滤镜、
   不是呈现、不是 VM 解释器（bytecodes 仅 ~110k/300 帧）。
3. Vulkan 增强包已有"驻留镜面"路径（8× 实测 19.7–22.7 fps，比逐包快 3.4×），
   同样的思路要搬到 GLES2 默认路径：让镜面（至少颜色）跨帧驻留 GPU，
   只在 2D 层真正写入或被观察时导出脏矩形。这一步与本仓库的
   `2026-12-03-gpu-2d-composition-plan.md` 是同一件事的两个部分。

复现：

```
SDL_VIDEODRIVER=offscreen NJ_SDL2_GFX=gles2 /tmp/nj-m3gp/nj2me \
  --deterministic --graphics gles2 --port sdl2 --render-scale 8 --ssaa 1 \
  --asset-filter pixel-art --size 240x320 --heap 16 --no-heap-grow --fps 1000 \
  --run-frames 300 --stats --keys '200:down:down,205:down:up,215:fire:down,216:fire:up' \
  --fs-dir .local-tools/debug-runs/game-api-replay/retail/doom3/fs \
  --rms-dir .local-tools/debug-runs/game-api-replay/retail/doom3/rms \
  tests/games/毁灭战士3_10598.jar
```

日志末尾的 `M3GPROF exit … pump=…` 即上表的 pump 值。模拟器侧用
`adb shell setprop debug.nj2me.present_stats 1` 后读 `frame ms` 行。
