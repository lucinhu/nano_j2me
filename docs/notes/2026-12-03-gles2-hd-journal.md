# GLES2 高清面片按批提交：J2ME 3D 的 CPU 侧回读成本

## 一、问题

高清（HD）镜像路径上，M3G 每个 pass 都单独提交一次三角形成交：

- 颜色与深度各导入一次、各回读一次；
- 每个 pass 一次 `glDrawElements` + 一次 `ReadPixels`（颜色与深度）；
- 一次提交一次同步。

在一台 x86_64 桌面 + RTX 5080（SDL2 offscreen GLES2）上，2×《毁灭战士3》4 秒回放（400 帧）的
`NJ_GLES2_PROFILE=1` 统计是：

```
PROF final flushes=38112 px=265597131 tri=700443 total=19944.0ms
prep=2781.4 setup=5121.9 import_c=872.8 up_c=157.0 pack_d=144.8 up_d=2546.2
seed=737.1 views=15.3 vbuf=25.9 draw=239.4 read_c=3770.1 read_d=2122.4 commit=1391.7
per_flush_us=523.3
```

约 95 次/帧，单次 523 µs；其中 `setup`（FBO/纹理/缓冲准备）与颜色/深度回读是主要部分。
软件回放同一场景约 2.7–3.0 s/400 帧，所以这段开销就是 GLES2 高清路径比软件路径慢的原因。

## 二、改动

GLES2 端口本来就注册了 `gfx_triangles_list/begin/end/abort` 与 `gfx_triangles_auto`，
但把高清镜像的日志开关（`nj_port.gfx_hd_journal`）留在了关闭状态。现在两处打开：

- `src/port/posix/nj_port_sdl2.c`：`out->gfx_hd_journal = 1;`
- `src/port/android/nj_android_gles2.c`：`port->gfx_hd_journal = 1;`

于是 M3G 把一帧内的多个高清 pass 攒成一个列表，由一个常驻会话一次导入、逐 pass 绘制、
一次回读提交。日志机制与 1× 路径早已逐位验证过（`tests/test_gfx_triangles`、
`test_gfx_triangles_gles2`、`test_m3g_triangles`）。

同时修掉一个会让批处理失效的问题：在启用 FSR2 的构建里，`jr_hd_mesh` 每次高清绘制前都会
无条件提交排队批次（为了给时域捕捉让路），结果列表永远只有一包。现在只有真正启用
`render_quality.fsr2` 时才提交：

```c
if (r->vm->render_quality.fsr2) jr_hd_flush_queued(r);
hd.hd_temporal = r->vm->render_quality.fsr2 && m3g_temporal_mesh(&hd);
```

没有这条修复，带 Vulkan+FSR2 的模拟器/发布包（GLES2 回退路径）完全吃不到批处理收益：
同一构建下 `PROF final flushes` 仍是 38113，耗时 36–40 s。

## 三、桌面证据

确定性回放（Doom3，`--deterministic --port sdl2 --graphics gles2 --render-scale N --ssaa 1
--asset-filter pixel-art --size 240x320 --heap 16 --no-heap-grow --fps 1000 --run-frames 400
--keys '200:down:down,205:down:up,215:fire:down,216:fire:up'`，SDL 离屏 + RTX 5080）：

| 尺度 | 改动前 | 改动后 | 变化 |
| --- | --- | --- | --- |
| 2× | 36 304 ms | 19 578 ms | −46 % |
| 4× | 55 704 ms | 57 637 ms | 无收益（GPU 填充受限） |

窗口截帧（`NJ_SDL2_CAPTURE_EVERY=20 NJ_SDL2_CAPTURE_COUNT=10`）在 2× 与 4× 上都是
10/10 逐字节一致，几何计数（`tri=700443`）不变。2× 下会话把 38 112 次提交压到 569 次。

## 四、模拟器实测

Android 14 / API 36 模拟器（`-gpu host`，1080×2400），标准 x86_64 包（GLES2 呈现）：

| 场景 | 0.5.62 | 本改动 | 说明 |
| --- | --- | --- | --- |
| Doom3 2× 标题 | frame 中位 16.5–19.8 ms | 16.6–16.8 ms | 垂直同步 60 fps 封顶，无法体现差异 |
| 8× 标题 | frame 中位 136.2 ms | 137.5 ms | 该场景受 GPU 填充限制，批处理不改变填充量 |

也就是说模拟器上没有可测收益：低尺度被 vsync 封顶，高尺度被 GPU 填充占满；收益出现在
提交次数多、且帧时间尚未被打满的场景（桌面 2× 是 46 %，中低端手机上预期同向）。
这也是高清批处理在 2×/3× 才明显、4× 以上无感的原因。

## 五、复现

```sh
# 桌面 A/B（需要带 GLES2 的构建）
cmake -S . -B /tmp/gles2 -DCMAKE_BUILD_TYPE=Release -DNJ_BUILD_TESTS=OFF \
  -DNJ_BUILD_SDL2=ON -DNJ_BUILD_CLI=ON -DNJ_BUILD_GLES2_ACCEL=ON \
  -DNJ_ENABLE_GFX_ACCEL=1 -DNJ_PIXFMT=NJ_PIXFMT_RGB565
cmake --build /tmp/gles2 -j
SDL_VIDEODRIVER=offscreen NJ_SDL2_GFX=gles2 \
__NV_PRIME_RENDER_OFFLOAD=1 \
__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json \
/tmp/gles2/nj2me --deterministic --port sdl2 --graphics gles2 --render-scale 2 --ssaa 1 \
  --asset-filter pixel-art --size 240x320 --heap 16 --no-heap-grow --fps 1000 --run-frames 400 \
  --keys '200:down:down,205:down:up,215:fire:down,216:fire:up' \
  --fs-dir .local-tools/debug-runs/game-api-replay/retail/doom3/fs \
  --rms-dir .local-tools/debug-runs/game-api-replay/retail/doom3/rms \
  tests/games/毁灭战士3_10598.jar
```

带 `NJ_GLES2_PROFILE=1`（`-DCMAKE_C_FLAGS="-DNJ_GLES2_PROFILE=1"`）能看到
`PROF final flushes=…`；改成 `-DNJ_BUILD_GLES2_ACCEL=OFF` 或把 `gfx_hd_journal` 置 0
即为对照。

## 六、结论

- 高清镜像的每 pass 提交是 GLES2 路径的主要 CPU 侧浪费；按批提交把桌面 2× 直接减半，
  像素完全不变。
- 4× 以上受 GPU 填充限制，批处理无感；模拟器场景同样被 vsync/填充限制掩盖。
- 该功能依赖已有的 1× 日志机制，不需要新的端口接口。
