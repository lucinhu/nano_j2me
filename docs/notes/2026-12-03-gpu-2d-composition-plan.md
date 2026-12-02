# GPU 侧 2D 合成的设计与收益估计

日期：2026-12-03。状态：设计记录（未实施），是高清驻留路径的下一步架构方案。

## 一、为什么需要它

Vulkan 驻留镜面已经让高清 3D 帧不再逐批次往返（8× 桌面/模拟器 2–3.4× 提速，见
`2026-12-03-hd-resident-frame-deltas.md`）。但 8× 帧时间仍有约 15 ms 花在
"GPU↔CPU 的镜面搬运"上：

| 单项 | 8× 每帧 | 来源 |
|------|---------|------|
| 整镜面导出（19.6 MB GPU→CPU） | 3–6 ms | CPU 2D 图层绘制前必须让 CPU 副本变新（`nj_gfx_mirror_context` → `resident_sync`） |
| 呈现 import | 2–3 ms | 小镜面上传（`present_upload_small` + `nj_vk_renderer_mirror_import_rect`） |
| 呈现 blit / acquire | 1–2 ms | 换链获取与全屏 blit |
| GPU 3D 填充 | ≈20 ms | 8× 本身的分辨率成本 |

这两笔搬运的根因相同：**2D 图层由 CPU 绘制，因此 CPU 必须读回 3D 像素、再把整帧
上载回去**。只要 2D 合成仍在 CPU 侧，这一来一回就消不掉（导出是 CPU 读 3D 的前置
条件，改按矩形导出只能省一小部分——桌面探针显示每帧那次导出正是 2D 层第一笔绘制
触发的）。

## 二、方案

把 2D 图层做成独立的 **overlay 表面**，在呈现时由 GPU 合成：

1. 高清目标增加一块与物理镜面同尺寸的 ARGB8888 overlay（懒分配；只在
   `render_quality.scale > 1` 且端口声明支持时创建）。
2. 2D 绘制写入 overlay 而不是镜面：CPU 端只做纯内存写，**不需要任何导出**；
   3D 镜面保持 GPU 驻留。
3. 呈现时一次 GPU 合成：以驻留镜面为底，叠加 overlay 四边形（straight alpha
   或 premultiplied，按现有 `hd_asset` 语义），结果写入换链图像。
4. overlay 的 CPU 缓冲只上载**脏矩形**：2D 图层的绘制矩形在 `nj_gfx_hd.inc`
   图元层已知，可像展示小镜面那样只上传变化区域。
5. 需要读回像素的观察者（截图、`getRGB`、观察者拷贝）在合成后按需回读一次，
   不在每帧路径上。

### 代码触点

- `src/midp/nj_hd_surfaces.c`：`hd_entry` 增加 overlay 表面；`nj_midp_hd_target`
  返回的镜面指针改为指向 overlay 的"贴图目标"，物理镜面仍由端口持有；
  `hd_present_frame` 不再对 2D 层导出。
- `src/gfx/nj_gfx.c` / `src/gfx/nj_gfx_hd.inc`：物理绘制目标的 alpha 语义要变成
  透明背景（2D 层未画处 alpha=0），而不是当前对底图做 SRC_OVER。
- `include/nj2me/nj_port.h`：新增能力位（例如 `hd_composite_2d`）与
  `hd_overlay_upload(ud, const nj_surface *overlay, int x, int y, int w, int h)`、
  `hd_present_composite(ud, const nj_surface *mirror, const nj_surface *overlay, ...)`。
- `src/port/vulkan/nj_gfx_vulkan.c`：overlay 图像 + 采样器 + 合成管线（现成的全屏
  四边形着色器可复用）、合成后写换链；脏矩形上载走 `mirror_import_rect` 同一套
  暂存逻辑。
- 回退：非驻留后端、GLES2 呈现、FSR2 路径保持现状；1× 路径完全不变。

## 三、预期收益与风险

- 8× 标题场景从约 20.8 fps 提升到约 24–26 fps（去掉 3–6 ms 导出，呈现 import
  由整帧 bayer 上载降为脏矩形），4× 同样受益但绝对值更小。
- 风险：2D 与 3D 的混合语义（尤其 XOR、透明 clear、直接 Canvas 路径）、
  观察者/截图的按需回读、以及 overlay 在 `display_idle` 帧上的清空时机。
- 验证：1× 帧逐位一致（合成路径在 1× 关闭）；4×/8× 用
  `tools/check_hd_resident_frames.py` 的容差门；模拟器 `present stats` 与
  `debug.nj2me.stats` 帧率；全量 238/224 套件 + `check_android_java`。

## 四、与已完成工作的关系

- 逐位证明过的 Vulkan 列表回调与单命令缓冲批处理（`f8cd96fa`）是驻留路径的基础，
  已合入。
- 驻留镜面默认在 Android 开启（8× 3.4×、3×+FSR2 1.35×，见
  `2026-12-03-hd-resident-frame-deltas.md` 第四、九节）。
- 本方案实施前，8× 的其余优化空间已接近耗尽：GPU 填充是分辨率本身的成本，
  呈现默认值已复核为最优（同文件第十一节）。
