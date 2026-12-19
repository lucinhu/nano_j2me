# nano_j2me 0.5.55

这版把 2D 标题的时间还给了游戏自己：先给「等时钟的 `Thread.yield()` 自旋」
限速，再去掉全屏画布到屏幕镜像的**第二次 8× 放大**。两处都逐位保持画面不变，
《傲世三国志－群雄争霸》8× 900 帧从 21.91 s 降到 1.86 s（约 12×），真实时钟
从 73.7 fps 升到 177.4 fps。

## 一、`Thread.yield()` 等时钟：限速，而不是改变语义

有些标题不睡觉，而是拿 `currentTimeMillis()` + `Thread.yield()` 等下一拍的
开始：

    while (!done) {
        long deadline = System.currentTimeMillis() + 70;
        repaint();
        while (System.currentTimeMillis() < deadline) Thread.yield();
    }

《傲世三国志－群雄争霸_5633》每帧约 **100 万次 `yield()` + 100 万次
`currentTimeMillis()`**，而 `paint()` 每帧只有一次。在单核的解释器调度里，
自旋线程每轮拿到的 quantum 和真正画帧的线程一样多——gprof 显示每帧 512 次
`nj_exec` 里大约一半来自自旋。

现在 `Thread.yield()` 在**每个显示帧内**前 `NJ_YIELD_SPIN_LIMIT`（1000）次仍是
原来的 no-op，之后非主线程 park 1 ms；主线程、UI 回调与正在 paint 的线程不
限速（它们要推进帧），计数器在 `nj_vm_frame_done()` 每帧清零。

| 傲世三国志 8×、900 帧、resident、deterministic | 墙钟 |
| --- | ---: |
| 0.5.54 | 21.91 s |
| 本版 | **5.45 s**（约 6.1 ms/帧） |

| 同一标题、8×、300 帧、真实时钟（`--fps 0`） | 墙钟 | fps |
| --- | ---: | ---: |
| 0.5.54 | 4.331 s | 73.7 |
| 本版 | **1.865 s** | **177.4** |

`paints`/`gfx` 计数与抽帧全部不变；没有自旋的标题（例如 Doom3）只在每帧
yield 219 次，远低于阈值，逐位与 0.5.54 相同。为什么不干脆把 `yield()`
一律改成长睡：那会改变这些标题的加载/动画节奏——实测无条件 park 会让
Doom3 的 `gfx` 从 625 掉到 401、`tris` 从 168946 掉到 89931。

## 二、全屏画布不再被放大两次

`paint` 期间每个绘制已经展开进画布自己的 8× 镜像；present 又把这个逻辑画布
再放大一次进屏幕镜像，8× 下每帧 **1920×2560×4 = 19.7 MB**、实测 **6.78 ms**。
对全屏、不透明、整数倍、NEAREST、无 SSAA、无视频 overlay 的画布，两幅图
逐像素相同，现在直接把画布镜像交给显示端口（`NJ_PRESENT_CANVAS_DIRECT`，
默认开）；其余情况与镜像缺失时回退旧路径，半透明/滤波/非全屏的标题行为不变。

| 傲世三国志、900 帧、8× | 旧路径 | 本版 |
| --- | ---: | ---: |
| user 时间 | 6.605 s | **1.861 s** |
| 每帧 | 7.34 ms | **2.07 ms** |

1×/2×/4× 也从 0.092/0.227/0.573 s 降到 0.087/0.200/0.368 s。8× 剩下的约
2 ms/帧是 paint 里那一次 8× 展开（每帧约 4.98 M 物理像素，已接近单核内存
带宽），只有把 2D 绘制搬上 GPU（M3.2）才能继续往下压。

## 合计效果

| 傲世三国志 8×、900 帧、user 时间 | 1× | 2× | 4× | 8× |
| --- | ---: | ---: | ---: | ---: |
| 0.5.54 | 0.092 s | 0.227 s | 0.573 s | 6.605 s |
| 本版 | 0.087 s | 0.200 s | 0.368 s | **1.861 s** |

桌面 Doom3 8× 不受影响：它的 Canvas 是透明的，present 本来就只有 3 次
`paint`，两条新路径都不介入，8× 场内 100 帧约 8.2 ms/帧。

## 下载与升级

| 设备 | 下载 | 要求 |
| --- | --- | --- |
| 常见 64 位 ARM 手机 | [Android arm64 标准版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-arm64-v8a.apk) | Android 5.0+，软件或 GLES2，默认解释器 |
| 64 位 ARM 手机，需要 JIT、Vulkan 或 AMD FSR2 | [Android arm64 增强版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-arm64-v8a-vulkan-fsr2.apk) | Android 9.0+，FSR2 需要支持 Vulkan 1.2 的设备和兼容的 M3G 场景 |
| 其他 Android 设备及模拟器 | [ARMv7](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-armeabi-v7a.apk) · [x86](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-x86.apk) · [x86_64](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-x86_64.apk) | Android 5.0+，选择对应架构 |
| 早期 ARM 设备 | [Android legacy](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-legacy.apk) | Android API 5+，ARMv5 |
| RetroArch / libretro | [八平台核心](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.55/nj2me-0.5.55-libretro-cores.zip) | Linux x86_64、AArch64、ARMv7，Android arm64、ARMv7、x86_64，Windows x86、x86_64 |

六个 APK 的 `versionCode` 均为 555，签名证书与 v0.5.51–v0.5.54 发行包一致，支持
直接覆盖安装。下载全部发行包后，可在同一目录运行
`sha256sum -c SHA256SUMS-0.5.55.txt`。

## 发行验证

- 纯软件构建通过 223 项测试；启用 JIT、GLES2、Vulkan 与 FSR2 的构建通过 225 项。
- `tools/check_no_statics.sh`、`tools/check_android_java.sh` 通过；corpus fatal
  gate 为 `fatal 0 / 404, known 2`。
- 逐字节：傲世三国志 8×、120 帧、每 10 帧一抽，12 个 PPM 与 0.5.54 相同；
  合金弹头4/2011、1942空战抽帧相同；Doom3 确定性闸门三帧
  `846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047` 不变。
- 新增 `tests/yielddemo` fixture 与 `check_yield_pace` 回归测试（自旋标题
  40 帧必须跑完、`spins/frame < 5000`、末帧红色像素完整）。

## 发布包实测

- 安装 `nj2me-0.5.55-x86_64.apk`（Android 16 / API 36 模拟器 `Medium_Phone_API_36.1`，1080x2400，
  `-gpu host`）：`versionCode=555`、`versionName=0.5.55`，覆盖安装成功。把《傲世三国志－群雄争霸》
  设为 8× + 「原始像素」素材采样后启动，logcat 显示
  `display_init: logical 240x320, window 1080x2400`、
  `present: GL first frame buf=1080x2400 surface=1080x2400 vp=60,88 960x1280 view=0 zoom=1.000`；
  开场询问「要打开音效吗?」时 `stats` 为 46–49 fps，进入标题循环后 31–32 fps（0.5.54 的
  AVD 2D 8× 记录是 30.3–34.4 fps），无 FATAL、无未捕获异常。
- 画面正确：标题画面在 8×「原始像素」下是清晰的像素放大（此前 FSR1 素材采样是柔化后的版本），
  按键后 16% 的画面像素发生变化，确认呈现的是当前帧而不是陈旧镜像。
- 六个 APK 逐一核对：包名 `com.lucinhu.nj2me`、`versionCode=555`、ABI 正确（arm64-v8a 两份、
  armeabi-v7a、x86、x86_64，legacy 为 armeabi），minSdk 分别 21/28/5，签名证书校验通过，
  与 v0.5.51–v0.5.54 一致。

## 已知余量

- 8× 下 paint 的单次展开约 2 ms/帧，是单核内存带宽，不是分支或浮点；下一步是
  M3.2：把 drawImage/drawRegion/fillRect/glyph 变成 GPU quad，按帧批处理。
- 素材滤波（pixel-art/FSR1）、半透明或非全屏画布仍走旧呈现路径，仍付那 19.7 MB
  拷贝；这部分要靠 GPU 合成，不适合在 CPU 上再切。
