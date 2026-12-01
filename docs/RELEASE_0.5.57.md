# nano_j2me 0.5.57

0.5.56 把"呈现器只消费自己的屏幕镜像"写进了端口契约，代价是 Vulkan 上 8× 的
画布仍要再展开一次。这版让 Vulkan 常驻呈现真正消费交给它的那一帧，并把它摆放
画面的矩形和触摸映射改成和软件路径同一套 letterbox。

## 一、Vulkan 直接呈现（非 FSR2）

`nj_vk_renderer_present_frame()` 现在区分"自己 adopt 的镜子"和"外来帧"：

    int foreign = r->resident != NULL && r->resident->mirror != NULL &&
                  r->resident->surface != frame;

外来帧走两条既有通道——半尺寸上传（`present_small_enabled`）与整帧导入
（`mirror_import_rect`）；导入之后置 `r->resident_dirty = 1`，因为 GPU 上的镜子
已经不等于 CPU 副本，下次 CPU 访问必须先导出。采样表按源帧尺寸重建，画布倍率
变化不会沿用旧的权重。安装呈现器时 `hd_present_any_surface = render_fsr2 ? 0 : 1`，
所以 8× 的 2D 标题不再付第二次展开，而请求 FSR2 的会话仍走 0.5.56 的老路径。

AVD（Goldfish GFXStream、1080x2400、8×、x86_64）：

| 构建 | 路径 | `tests/flashdemo` |
| --- | --- | ---: |
| 0.5.56 发布包 | 展开进屏幕镜像 | 53.8 fps |
| 0.5.57 直接呈现 | 半尺寸上传 | **351–362 fps** |

桌面不受影响：Doom3 8× 确定性闸门三帧
`846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047` 不变；
《傲世三国志》900 帧 8× 约 3.1 s 墙钟、2.8 s user，与 0.5.56 相同。

FSR2 的排除是有依据的保守项，不是遗漏：时域放大只挂在 M3G 的
`bindTarget`/`releaseTarget` 上（`src/midp/nj_m3g_temporal.inc`），实测
《3D城市桌球》《3D激爆拳击》在 AVD 上 `triangles=0`、从未 dispatch，纯 2D 与
自带软光栅的标题不会走到它。等 Vulkan+FSR2 的直接呈现能在真机验证后再放开。

## 二、呈现几何与触摸映射

Vulkan 常驻呈现自己按窗口纵横比居中摆放整帧，于是 1080x2400 的手机上画面
铺满整屏、Java 键区压住下半；软件与 GL 路径则用 `android_fit_view()` 把画面
放进键区上方。现在端口把算好的矩形交给呈现器：

- 新钩子 `hd_present_view(ud, x, y, w, h, win_w, win_h)`，窗口像素、一次一帧；
- 呈现器按 `swapchain extent / window` 换算并裁剪到 renderpass 范围，用完即清，
  没收到矩形的帧仍走原来的居中 fit（桌面、测试与没有该钩子的端口不受影响）；
- 同一处也调用 `android_publish_view()`，让 `view_scale`/`view_off_x/y` 与画面
  一致——直接呈现下触摸坐标以前停在默认值，letterbox 之后会点到画面外。

AVD 实测（3× / 8× / 3×+FSR2 三种配置）：画面都落在 960x1280 @ (60,88)，键区
从约 1440 开始；8× 192 fps、3× 422 fps、3×+FSR2 走展开路径。触摸在窗口
`(540,728)` 落下，运行时收到 `CANVAS down 120 160`，`tests/multitouchdemo`
把红点画在手指下。

## 三、复测与回归

真机报告点名的两款标题在 AVD 上用 0.5.57 的 x86_64 Vulkan 包复测：

- `MinecraftJ2ME_PE_0.6.1_V2.2`：菜单、`Select world`、建世界、世界生成、进入
  游戏全部正常，快捷栏与状态文字都在画面内；
- `孤岛余生2_5633`：3× 下语言选择与主菜单正常。

两款都是画布路径（Minecraft 的世界是自带软光栅），0.5.55 的症状来自未更新的
镜像，与 FSR2 无关。

## 四、可选：3D 贴图锐化（实验性，默认关）

放大倍率高时 M3G 纹理经过线性放大仍然偏软。Vulkan 的三角形片元着色器增加一个
可选的 unsharp 分支：取四邻域的均值 `n`，输出 `clamp(c + (c - n) * 0.8)`；由材质
flags 的 bit 5 控制，只有 `NJ_VK_TEX_SHARP=1`（Android 上还可用系统属性
`debug.nj2me.vk_tex_sharp=1`）才置位。

默认关闭，关闭时渲染路径与输出逐字节不变。开启后两次运行彼此逐位相同
（确定性 OK）；相对关闭，8× Doom3 第 60 帧完全相同、第 120 帧差 8,667 像素
（最大通道差 2）、第 180 帧差 417,264 像素（最大 26），灰度高通能量约 +1.1%
——轻微边缘增强，仍属实验性开关。

## 五、测试

- 纯软件构建 224/224；JIT + GLES2 + Vulkan + FSR2 构建 226/226。
- corpus fatal gate：`fatal 0 / 404, known 2`。
- `tools/check_no_statics.sh`、`tools/check_android_java.sh` 通过。

## 六、版本与兼容

- `versionCode` 557、`versionName` 0.5.57；签名与 0.5.51–0.5.56 一致，可直接
  覆盖安装。
- libretro 核心元数据随版本更新，`.info` SHA-256
  `09a16e0d0b90f6145b6238b41eb8827f45cd0df64ee75508e79ea5f0bfde9a77`。

## 下载与升级

| 设备 | 下载 | 要求 |
| --- | --- | --- |
| 常见 64 位 ARM 手机 | [Android arm64 标准版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-arm64-v8a.apk) | Android 5.0+，软件或 GLES2，默认解释器 |
| 64 位 ARM 手机，需要 JIT、Vulkan 或 AMD FSR2 | [Android arm64 增强版](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-arm64-v8a-vulkan-fsr2.apk) | Android 9.0+，FSR2 需要支持 Vulkan 1.2 的设备和兼容的 M3G 场景 |
| 其他 Android 设备及模拟器 | [ARMv7](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-armeabi-v7a.apk) · [x86](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-x86.apk) · [x86_64](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-x86_64.apk) | Android 5.0+，选择对应架构 |
| 早期 ARM 设备 | [Android legacy](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-legacy.apk) | Android API 5+，ARMv5 |
| RetroArch / libretro | [八平台核心](https://github.com/lucinhu/nano_j2me/releases/download/v0.5.57/nj2me-0.5.57-libretro-cores.zip) | Linux x86_64、AArch64、ARMv7，Android arm64、ARMv7、x86_64，Windows x86、x86_64 |

下载全部发行包后，在同一目录运行 `sha256sum -c SHA256SUMS-0.5.57.txt`。

## 发行验证

- 纯软件构建通过 224 项测试；启用 JIT、GLES2、Vulkan 与 FSR2 的构建通过 226 项。
- `tools/check_no_statics.sh`、`tools/check_android_java.sh` 通过；corpus fatal
  gate 为 `fatal 0 / 404, known 2`（连同 0.5.56 的两个已知项）。
- Doom3 8× 确定性闸门三帧 `846057676cfed67a` / `543cc0ea37d9d37d` /
  `30564de52ed86047` 与 0.5.56 相同。
- 发行包：6 个 APK（`versionCode=557`、`versionName=0.5.57`，签名证书 SHA-256
  `17c9c8ece794c402a8864acdc4603bc8f29769b530519b5899c018830aa2502b`，与
  0.5.51–0.5.56 同一把）加八平台 128 个文件的核心归档，共 12,448,335 B。

## 发布包实测

- `nj2me-0.5.57-x86_64.apk`（Android 16 / API 36 模拟器，1080x2400，`-gpu host`）
  覆盖安装成功，`dumpsys package` 报告 `versionCode=557`、`versionName=0.5.57`；
  发行前最后一次重编的六个 APK 都经 `aapt2` 读出同样的版本、`apksigner` 验证
  签名证书同为 `17c9c8ec…`。
- 3D 贴图锐化默认关闭，打开方式：`debug.nj2me.vk_tex_sharp=1`（或
  `NJ_VK_TEX_SHARP=1`），日志出现 `vulkan: 3D texture sharpening enabled`。
- 同源码的 x86_64 Vulkan 构建在 AVD 上：8× 直接呈现 `tests/flashdemo`
  351–362 fps（0.5.56 发布包 53.8 fps），3× 422 fps，3×+FSR2 走展开路径；
  三种配置画面都落在 960x1280 @ (60,88)，键区从约 1440 开始；触摸
  `(540,728)` → `CANVAS down 120 160`。

## 已知余量

- 8× 下 paint 的单次展开仍约 2 ms/帧，是单核内存带宽；下一步仍是 M3.2
  （GPU 2D quad），见 `docs/notes/2026-11-28-gpu-2d-composition-plan.md`。
- Vulkan + FSR2 与画布直接呈现的组合仍待真机验证；在那之前按会话排除。
- GL 呈现路径在 8× 下每帧仍上传整幅画面；要省掉它需要让 shader 承担放大，
  与原采样器的像素语义不同，暂不动。
