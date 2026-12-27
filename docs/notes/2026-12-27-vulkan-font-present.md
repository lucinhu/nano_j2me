# 开启 Vulkan 3D 面片渲染后的字体锯齿：呈现路径修复

2026-12-27。Android 增强包打开「Vulkan 3D 面片渲染」后，2D 文字（例如 240×320 的
TextDemo）出现缺笔画、阶梯和明显锯齿；同一 JAR 走 GLES2 时文字清晰。问题不在字体
栅格化器或 M3G 面片路径，而在 Vulkan 直呈的 CPU 帧上传选择。

## 触发条件

`present_upload_small()` 原先可以把 2D CPU 帧先按**显示矩形的一半**（`present_soft=1`，
当时缺省）用最近邻采样，再由 GPU 放大。对 2× 高清帧这并不是下采样：

* 320×640 屏幕、TextDemo 240×320：显示矩形 240×320，2× HD 帧是 480×640；半尺寸目标
  120×160 每两个显示像素才取一个源像素，4 行/列里只留 1 行/列，细笔画被直接抽掉。
* 1080×1920 屏幕、720×960 显示矩形：2× 帧 480×640 本来**小于**显示矩形，应放大，
  但旧逻辑仍先缩到 360×480，再经过锐化后处理放大，形成非整数倍相位锯齿。

同时锐化后处理（`color + (color - blur) * sharp`）对非超采样帧也会运行，进一步放大
错误的采样网格。GLES2 直呈对这类帧使用最近邻放大，因此参照路径没有这个问题。

## 修复（`src/port/vulkan/nj_gfx_vulkan.c`）

* 半尺寸上传改为显式 opt-in：新增 `present_soft_requested()`，只有
  `debug.nj2me.vk_present_soft=1` 或 `NJ_VK_PRESENT_SOFT=1` 时启用；默认在显示尺寸上传
  CPU 帧，默认锐化从 0.45 回到 0.35。
* `nj_vk_renderer_present_frame()` 计算
  `supersampled = frame->width > w || frame->height > h`。显示尺寸上传只在真正超采样
  （帧大于显示矩形）时使用；锐化后处理也只对超采样帧运行。非超采样帧直接走最近邻
  `vkCmdBlitImage`，与 GLES2 presenter 对齐。半尺寸（`present_soft=1`）只改变超采样
  帧的上传尺寸，不再影响非超采样帧。
* 日志保持原有含义：默认 `CPU frames are uploaded at the displayed size` /
  `present post pass ready sharp=0.35`；显式打开半尺寸时仍是
  `half the displayed size` / `sharp=0.45`。`debug.nj2me.vk_present_small`,
  `debug.nj2me.vk_sharp` 等既有调试开关不变。

这是在文字保真和呈现带宽之间重新选默认值：半尺寸上传在 8× 下的带宽收益仍在，需要时
可显式开启；默认优先保证 2×/3× 及小窗口下的字形完整。

## 验证

环境：AVD `OpenHV_API36_googleapis`（x86_64、`-gpu swiftshader_indirect`），
`adb root`，`setprop debug.nj2me.vk_allow_cpu 1`，prefs `hd_vulkan=1`；测试 JAR 为
`tests/fixtures/textdemo.jar`。APK：
`tools/build_android_apk.sh --abi x86_64 --vulkan --out /tmp/nj-vk-fix4`
（`/tmp/nj-vk-fix4/nj2me.apk`）。

* 默认 320×640（`wm size reset; wm density reset`）：`vulkan: resident HD mirror enabled`、
  `3D triangles: Vulkan ready`、`vulkan: CPU frames are uploaded at the displayed size`、
  `vulkan: present post pass ready sharp=0.35`、`present ok`。TextDemo 笔画完整，与 GLES2
  对照一致；旧默认图可见缺笔/块状锯齿。截图与日志：
  `.local-tools/debug-runs/vulkan-font-fix-20261227/`
  （`old_bug_vulkan.png`、`default_vk_fix4.png`、`reference_gl.png`、
  `compare_gl_fix4_default.png`、`default_vk_fix4.log`）。
  同画面文字区统计（暗像素 / 灰度梯度和）：GLES2 4125 / 759338；旧默认 Vulkan
  4167 / 513792（笔画丢失）；修复后 4258 / 786486（字形完整）。
* 1080×1920 屏幕：720×960 显示矩形（zoom 0.75）与 1080×1440（`--ef zoom 1.0`）截图
  `/tmp/fix4_1080.png`、`/tmp/fix4_1080_zoom1.png` 均清晰无块状锯齿
  （后者复制为证据目录 `view1080_zoom1.png`）；此时 2× 帧非超采样，日志没有 half-size
  上传，走与 GL 相同的最近邻直放。
* 显式 `setprop debug.nj2me.vk_present_soft 1` 复测：日志恢复
  `CPU frames are uploaded at half the displayed size` / `sharp=0.45`，验证半尺寸 opt-in
  仍可用；随后已把属性恢复为 `0`。
* 3D 面片路径回归：`tests/fixtures/m3gdemo.jar` 在 Vulkan 下运行，日志有
  `renderer ready on SwiftShader Device (Subzero)`、`resident HD mirror enabled`、
  `3D triangles: Vulkan ready`，结果 `M3G checks=148 failures=0 first=-`。
* 该改动只在 `__ANDROID__` Vulkan presenter 内；桌面 Vulkan/GLES2 路径不受影响。

旧的默认值记录在 [Vulkan 直呈性能记录](2026-11-28-framerate-quality-plan.md) §8.12–8.13，
本次将其默认值回退并增加超采样门控；带宽数字仍可供 opt-in 参考。
