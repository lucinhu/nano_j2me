# GLES2 高清批次跳过重复校验

日期：2026-12-03

## 问题

0.5.63 让 GLES2 端口默认把高清镜像的面片按批提交（`gfx_hd_journal = 1`），
但 GLES2 端口没有实现 `gfx_triangles_list_trusted`。于是 M3G 日志每次
flush 都走 `nj_gfx_triangles_list_validate`，把队列里的每个包重新完整
校验一遍——包括深度键全表扫描——而这些包在入队时（`src/midp/nj_lib_m3g.c`
的 `journaled` 分支）已经用 `nj_gfx_triangles_validate_fast` 校验过。

Vulkan 后端早已实现 trusted 入口（`triangles_list_trusted`），GLES2 缺这一步。

## 定位

1. gprof（`-pg -O2`，SDL2 offscreen GLES2，2× 300 帧）：
   `nj_gles2_triangles_end` 12.00 %、`sw_span` 10.00 %、
   `validate_impl` 7.33 %（52650 次调用）、`nj_gles2_triangles_begin` 7.33 %、
   `m3g_background_image` 6.67 %、`commit_rgba` 6.00 %、`nj_region_draw` 6.00 %。
   300 帧 52650 次校验 ≈ 每帧 175 次。
2. 临时计数构建（在 `nj_gfx_triangles_list_validate` 外包一层计数器）：
   `LISTVAL ok=746 bad=0` —— 校验从未拒绝过任何批次，纯属开销。

## 修改

- `src/port/gles2/nj_gfx_triangles_gles2.inc`：新增
  `int nj_gles2_triangles_list_trusted(void *ud, const nj_gfx_triangles_list *l, nj_u4 *submitted)`，
  与 `nj_gles2_triangles_list` 相同，只是跳过整体校验；后端仍然在
  `triangles_run()` / `triangle_session_submit()` 里执行自己的容量与
  目标矩形限制，超限照样 DECLINE 并由核心回放。
- `include/nj2me/nj_gfx_gles2.h`：声明新入口。
- `src/port/posix/nj_port_sdl2.c`：`sdl2_gles2_triangles_list_trusted`
  包装（同样的 enter/leave 与统计），注册到
  `out->gfx_triangles_list_trusted` / `_ud`。
- `src/port/android/nj_android_gles2.c`：`triangles_list_trusted`
  包装（同样的互斥与统计），注册到端口。

## 结果

确定性回放（SDL2 offscreen GLES2，Doom3 300 帧，无键位）：

| 缩放 | 修改前 | 修改后 | 变化 |
| --- | --- | --- | --- |
| 2× | 20.56 / 20.40 / 20.12 s | 15.49 / 15.38 / 15.34 s | −25 % |
| 4× | 26.15 / 25.82 / 25.49 s | 25.56 / 25.76 / 25.90 s | 持平（填充受限） |

像素：两版在 `NJ_M3G_FORCE_ACCEL=1` 下 2× 与 4× 各 8/8 帧逐字节一致。
注意 1× 逻辑表面的渲染器选择来自一次性的 M3G 加速标定，它按实测耗时
决定走 GPU 还是软件，CPU 变快时结果可能改变，因此跨构建比较像素时必须
固定 `NJ_M3G_FORCE_ACCEL=1`（本改动前后各自的重复运行本身都稳定）。

## 复现

```bash
# 计数（可选）：包装 nj_gfx_triangles_list_validate，退出时打印 LISTVAL
SDL_VIDEODRIVER=offscreen NJ_SDL2_GFX=gles2 \
  /tmp/nj-rel/nj2me --deterministic --port sdl2 --graphics gles2 \
  --render-scale 2 --ssaa 1 --asset-filter nearest --size 240x320 \
  --heap 16 --no-heap-grow --fps 1000 --run-frames 300 \
  --keys '200:down:down,205:down:up,215:fire:down,216:fire:up' \
  --fs-dir .local-tools/debug-runs/game-api-replay/retail/doom3/fs \
  --rms-dir .local-tools/debug-runs/game-api-replay/retail/doom3/rms \
  tests/games/毁灭战士3_10598.jar

# 像素对照（强制固定渲染器）
NJ_M3G_FORCE_ACCEL=1 NJ_SDL2_CAPTURE=/tmp/a/f- \
  NJ_SDL2_CAPTURE_EVERY=30 NJ_SDL2_CAPTURE_COUNT=8 ...
```

## 模拟器

2× 默认档在 AVD 上被 vsync 封顶（约 60 fps），这个改动在设备上看不到
帧率差异；它的价值在 3×–8× 与低端设备上（每帧 100–200 次校验约
0.5–2 ms）。设备侧只做回归确认：默认档仍 58–60 fps、无 EGL 错误、
画面与此前一致。
