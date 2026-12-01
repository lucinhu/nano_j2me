# 帧率与高清画质目标收尾（2026-12-01）

目标：在 v0.5.54 之后继续提升 nano_j2me 的帧率与高清画质。本文件汇总四项工作的
结论、证据与遗留项，细节见 `2026-11-28-framerate-quality-plan.md` 与
`2026-11-28-gpu-2d-composition-plan.md`。

## 一、执行引擎现状与 AOT 评估（完成）

- 默认是**可移植解释器**：`nj_exec()` → `nj_interp_run()`；JIT 需
  `-DNJ_ENABLE_JIT=1 -DNJ_ENABLE_ENGINE=1`（桌面/Android 默认都关），支持
  RV32/AArch64/x86-64，Windows x64 仍解释执行；没有持久代码缓存、没有方法级
  优化器/寄存器分配，只有 per-VM 有界热块缓存。
- 7 款真实游戏实测（软件 1×、300 帧、确定性、取最小 USER CPU）解释器 vs JIT：
  傲世三国志 5.48→6.59s、真幻想三国志 3.96→5.06s、三国赤壁小乔秘史 3.71→3.26s、
  暗黑启示录2 3.26→2.59s、CCTV贺岁 2.21→2.50s、3D激爆拳击 1.79→2.61s（且**输出
  不一致**：`a58a7b30cb18b457` vs `1e8be96b66d2f4a8`）、毁灭战士3 1.304→1.283s。
- 结论：JIT 没有普适优势且存在真实游戏输出错误；AOT/持久缓存会继承同一缺陷，
  故**暂不立项**（历史上 field-cache 修复后特定 CPU 负载可达 4.55×，但游戏负载
  不成立）。证据：`2026-11-28-framerate-quality-plan.md` §1/§7、
  `docs/JIT_PERFORMANCE.md`、`docs/JIT_GAME_CACHE.md`、`docs/JIT_CACHE_LOOKUP.md`。

## 二、最慢路径优化（完成可做部分）

Android 直呈链路（L1a）：
- Vulkan 端口新增 `VkSurfaceKHR`/`VkSwapchainKHR` 直呈（`nj_gfx_renderer_present_*`
  + 端口 `hd_present_*` 钩子），CPU 帧/常驻镜面直接 blit 到窗口，不再回读+上传+
  CPU 缩放；Android 默认开启（`debug.nj2me.vk_resident=0` 可回退 GL/CPU 路径）。
- 分阶段计时（`debug.nj2me.vk_present_stats=1`）：2D 帧 import 1.9→14ms（随画面
  变化）、blit 0.5–1.9ms、acquire 0.7–2.9ms、queue 0.16ms；3D 帧 import 0.32 /
  blit 1.03 / acquire 1.40 / queue 0.25ms。
- 传输优化：
  - 显示尺寸上传（1080×1440，6.2MB）替代整帧 19.66MB（`8ee083d6`）；
  - 半尺寸上传（540×720，1.6MB）+ GPU 线性放大，AVD 2D +15~22%（`e559e922`），
    默认开启（`2ceca215`）；
  - 收缩查表替代每像素除法（`fff914b6`，+3~5%）；
  - 跳过未变化 2D 帧上传（`92c5d03e`，AVD 对话框场景 60/60→约 30/60）。
  - 小帧/显示尺寸/半尺寸的选取在 `present_upload_small()`；静态画面 present
    约 1.1–1.3ms/帧。
- 已证伪并回退：脏 tile 上传（2D 标题几乎每帧整个画面都在变，扫描反成负担，
  `6829e860`）、present 前整帧 CPU 回传（黑屏，`f4e05fc3`）。
- 端到端（AVD 默认配置）：Doom3D 8× 27.5fps（0.5.54 时代 6.9–10.5fps，约 2.6–4×）；
  2D 静态标题 183fps、动态场景 30–34fps。
- 未完成：**L2（2D 图元/素材缩放整体搬上 GPU）**仍是结构性大改，只完成了设计与
  切片 1 基础（镜像 region import/export，`55a2dad9`）。当前 2D 路径仍是 CPU
  光栅化 + 每帧（部分）上传。

## 三、高清素材放大质量（完成）

- 新增 `FSR1 超锐`（`NJ_ASSET_FSR1_STRONG`，RCAS 强度 Q8 160 vs 默认 96，
  `5d086fc7`）；默认仍是「原始像素」不改变既有观感。
- 呈现端 GPU 锐化后处理（RCAS 风格 `c+(c-blur)*sharp`，默认 0.35、半尺寸 0.45，
  `388a9eb2`/`ec5ca811`/`169ac0eb`）。
- 3D 纹理锐化（片元四邻域 unsharp 0.8，`263b8a35`），自 `a34ab369` 起 Android
  默认开启；AVD 开/关中位帧率 28.36 vs 26.68fps（噪声内，无可测代价）；
  桌面确定性对照帧 180 差 417,264px、灰度边缘能量 +1.1%。
- 直呈下采样由 NEAREST 改 LINEAR（`d3dc8a09`），避免丢超采样收益。
- 未完成：MMPX/xBR-lite 一类像素画专用放大、GPU FSR1 素材着色器（CPU 半透明合成
  已向量化 −31%、段边界复用 −12%，CPU 侧剩余 ~16ms/帧）。

## 四、验证与交付

- 确定性闸门（8× Doom3，pixel-art，帧 60/120/180）：
  - 默认/逐包路径 `846057676cfed67a`/`c65baebe4730fcbe`/`dc5cb60109dd03cb`；
  - 常驻镜面 `846057676cfed67a`/`b2f32d1c682185d3`/`695e0c5a49938a7f`。
- 每轮：GPU 套件 **238/238**、软件套件 **224/224**、`check_no_statics` OK
  （92 个目标文件）、`check_android_java` ok。
- 发行：v0.5.55、v0.5.56、v0.5.57（AVD 直呈/letterbox/触摸映射等）与
  **v0.5.58**（3D 纹理锐化默认开启），最新：
  https://github.com/lucinhu/nano_j2me/releases/tag/v0.5.58
- AVD 验证手册：`2026-11-28-framerate-quality-plan.md` §8.18/§8.18.1（标题来自
  manifest、最近使用排序需动态定位、设置持久化在 `shared_prefs/nano_j2me.xml`、
  uiautomator 需重试）。

## 五、遗留项（需要后续目标/真机）

1. L2：2D 图元（矩形/图像/glyph/曲线）GPU 管线与 region 级导入导出（显著降低
   2D 场景 CPU 与上传；设计见 `2026-11-28-gpu-2d-composition-plan.md` §8.7）。
2. arm64 NEON：FSR1 两阶段与半透明合成目前只有 SSE4.1/标量；本机无 arm64
   用户态仿真，需真机或 arm64 CI。
3. AHB/零回读 present：`VK_ANDROID_external_memory_android_hardware_buffer` 探针
   在 gfxstream 上会使模拟器崩溃，需真机验证（M4）。
4. AGP/3D 纹理锐化默认值、FSR1 超锐档的观感仍需用户反馈定档。
