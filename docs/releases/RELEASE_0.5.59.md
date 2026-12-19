# nano_j2me 0.5.59

0.5.58 之后这一版只修一个问题：Android 上默认开启的「常驻高清镜面」在
带 3D 内容、同时又用 CPU 光栅画精灵与 HUD 的混合场景里会丢画面。典型症状
是《孤岛余生2 时间之谜 3D 版》进入游戏后丛林地形与角色消失，只剩 HUD 和
对话框；`debug.nj2me.vk_resident=0` 或关闭 8× 放大就正常。

## 一、根因

问题由两处叠加而成，都在「8× 高清 journal + 常驻 GPU 镜面」这条路径上：

1. **3D 地形丢失**：M3G journal 入队时，`m3g_journal_append` 给调用方的
   `nj_surface` 做了一份结构体快照（历史上因为调用方可能传栈上副本）。
   常驻镜面后端会把真实高清 surface 的 `pixels` 别名到 GPU 读回缓冲，
   GPU 画的是 journal 快照副本里的地址；present 时的 `sync` 找的是存储里
   的另一个 surface，像素对不上，地形没有被导出回 CPU 帧。
2. **角色被世界覆盖**：这个游戏的绘制顺序是「3D 网格 → CPU 光栅的
   Sprite3D 角色 → HUD」。常驻模式下 journal 把网格推迟到 present 才提交，
   于是实际顺序变成「角色 → 网格」，网格把角色覆盖掉。

两者叠加时，修复前桌面 8× 的帧 2400 与软件路径相差 68,566 像素
（4,915,200 像素中），视觉上就是 3D 世界整个消失。

## 二、修复

- HD journal 直接使用存储中的真实镜像 surface，不再做结构体快照；非 HD
  路径保持原来的快照语义。
- `jr_sprite` 的 CPU 光栅之前先 flush journal 并 sync（几何先提交、导出，
  再画角色）；`jr_hd_mesh` 的软件回退路径同样先 flush，恢复与软件渲染一致
  的绘制顺序。
- 修复只作用于「HD journal + 常驻」路径；默认 8× 非常驻回放逐位不变。

## 三、验证

桌面 8× 逐帧对比（《孤岛余生2 时间之谜 3D 版》，2401 帧确定性回放，
dump-every 150）：

| 帧 | 修复前差异 | 修复后差异 |
| --- | ---: | ---: |
| 150–2400 共 16 个采样帧 | —— | 14 帧逐位相同 |
| 2250 | —— | 9 像素 |
| 2400 | 68,566 像素 | 10 像素 |

帧 2400 最大通道差 144，平均通道差 < 0.01，属于既有「常驻会话保持浮点
深度、不逐包 requantize」的量化语义差，与之前记录的情形一致。

确定性闸门（Doom3 200 帧、8×、dump-every 60，sha256 前 16 位）：

- 默认：`846057676cfed67a` / `592ff63b84141e8a` / `cd089a3251b0c691`，
  两次运行逐位一致；把本修复 `git stash` 掉后同值，证明默认路径不变。
- 常驻：`846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047`。

测试：GPU 套件 238/238、软件套件 224/224、`no_statics`、
`check_android_java` 全部通过。

AVD（Goldfish GFXStream、1080x2400、x86_64 Vulkan 构建）：安装后从资料库
启动《孤岛余生2 时间之谜 3D 版》，进入游戏即可看到完整的丛林 3D 场景、
角色、HUD 与对话框；日志确认 `vulkan: resident HD mirror enabled` 与
`vulkan: 3D triangles: Vulkan ready`、`present ok`。

桌面性能（同一游戏 2401 帧确定性回放）：常驻 17.7 s、非常驻 15.9 s。
逐帧 flush 在「网格与精灵交错」的场景里会增加少量开销，但输出正确优先；
纯 3D 标题的常驻加速路径逻辑未变。

## 四、下载

| 文件 | 说明 |
| --- | --- |
| `nj2me-0.5.59-arm64-v8a.apk` | arm64 通用（软件/GLES2） |
| `nj2me-0.5.59-arm64-v8a-vulkan-fsr2.apk` | arm64 + Vulkan + FSR2 |
| `nj2me-0.5.59-armeabi-v7a.apk` | armv7 通用 |
| `nj2me-0.5.59-x86.apk` | x86 模拟器 |
| `nj2me-0.5.59-x86_64.apk` | x86_64 模拟器（含 Vulkan 直呈） |
| `nj2me-0.5.59-legacy.apk` | 旧设备（minSdk 5） |
| `nj2me-0.5.59-libretro-cores.zip` | 八个 libretro 平台核心 |
| `SHA256SUMS-0.5.59.txt` | 以上文件的校验和 |
