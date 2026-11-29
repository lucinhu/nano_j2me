# Thread.yield() 自旋限速：2D 标题的帧时间其实是它自己的等时钟循环

`傲世三国志－群雄争霸_5633` 在 8× 下 900 帧要 22.4 s（24.9 ms/帧），而 1× 也要 16.6 s
（18.5 ms/帧）——倍率几乎不影响耗时，这一点此前一直解释不了。这份笔记把时间定位到
**游戏自己的 `Thread.yield()` 等时钟循环**：运行时把 `yield()` 当成立即返回的调度提示，
于是自旋线程整帧保持可运行，与绘制线程平分解释器时片；实际绘制只占 6 ms 左右。
处理方式不是把 `yield()` 变成阻塞（那样会改变普通标题的时序，见第三节），而是
**每显示帧内允许 `NJ_YIELD_SPIN_LIMIT` 次空转，超过后 park 1 ms**。

## 一、测量装置

桌面 headless + 确定性 + 常驻 Vulkan 镜面（与 11-27 面片笔记同一装置）：

```bash
./nj2me --port headless --size 240x320 --render-scale K --graphics vulkan \
  --resident --deterministic --run-frames 900 --fps 0 --stats \
  tests/games/傲世三国志－群雄争霸_5633.jar
```

对比二进制：`/tmp/nj-gate/nj2me-base` 是 HEAD `fff914b6` 的干净构建，
`/tmp/nj-r21-vk/nj2me` 是本次改动后的构建。

| 倍率 | HEAD（900 帧 wall） | 限速后（900 帧 wall） | HEAD ms/帧 | 限速后 ms/帧 |
| --- | ---: | ---: | ---: | ---: |
| 1× | 16.62 s | 0.287 s | 18.5 | 0.32 |
| 2× | 16.77 s | 0.388 s | 18.6 | 0.43 |
| 4× | 17.75 s | 0.687 s | 19.7 | 0.76 |
| 8× | 22.39 s | 4.594 s | 24.9 | 5.10 |

两边的可见输出完全一致：`frames=900 paints=901 gfx=44084 tris=0 m3g=0`；
8× 与 1× 各抽帧 10/20/30 逐字节 `cmp` 相同。差异全在 VM 内部：
`bytecodes` 4,603,707,373 → 5,254,874，`natives` 1,841,232,557 → 1,851,558。

限速后 1× 的 0.32 ms/帧才是这个标题真正的逻辑成本；8× 多出的约 4.8 ms/帧是
2D 放大/呈现路径（`hd_art_span` 标量放大 + 上传），不再是 VM。其中 present 的
第二次放大随后在 `docs/notes/2026-11-29-direct-canvas-present.md` 里去掉，
8× 进一步降到约 2 ms/帧。

换成真实时钟（去掉 `--deterministic`、`--fps 0`、8×、300 帧）也一样：墙钟
4.331 s（73.7 fps）→ **1.865 s（177.4 fps）**，`paints=301`、`gfx=14084` 不变；
省下的 CPU 直接变成了帧率。这一跑里 `bytecodes` 从 391 M（约 130 万/帧，全是自旋）
降到 1.79 M。

## 二、定位

`gprof`（900 帧、8×、常驻镜面）的平坦剖析：

| 函数 | 占比 | 调用次数 |
| --- | ---: | ---: |
| `nj_interp_run` | 33.00 % | — |
| `nj_region_draw` | 18.48 % | — |
| `nj_invoke_native` | 13.64 % | 1,841,232,557 |
| `nj_frame_push` | 11.13 % | 1,841,257,308 |
| `_init` | 9.81 % | — |
| `nj_now_ms` | 4.46 % | 920,592,905 |
| `hl_millis` | 3.39 % | 921,053,201 |
| `sys_currentTimeMillis` | 2.20 % | 920,592,002 |
| `thread_yield` | 1.32 % | 920,591,400 |

每帧约 100 万次 `Thread.yield()` 与 100 万次 `currentTimeMillis()`，而 `paint` 只有
1 次/帧（`paints=901`）。调用图显示这些 native 全部由 `nj_interp_run` 直接发起——
即游戏线程在跑 Java 字节码，不是运行时在调度里空转。

从 JAR 里反汇编游戏类（`javap -p -c k.class`，`k extends com.nokia.mid.ui.FullCanvas
implements Runnable`）可以直接看到循环：

```java
while (!j) {
    long deadline = System.currentTimeMillis() + 70;
    repaint();
    while (deadline > System.currentTimeMillis()) {
        Thread.yield();            // 每帧约 100 万次
    }
}
```

70 ms 的节拍约合 14 fps，中间的空档用 `yield()` 等。真机上这没问题：`yield()` 只让出
一次时间片，调度器仍按时间片给绘制线程份额；而本运行时在 native 里无法切线程
（解释器没有"native 中途恢复"的机制），`yield()` 返回后同一线程继续持有 quantum，
于是自旋与绘制各占约一半时片——8× 的 24.9 ms/帧里约 18 ms 是这场等时钟。

## 三、不能直接把 `yield()` 变成阻塞

第一版改动把非主线程的 `yield()` 直接改成 `nj_thread_sleep(1)`。Doom3 的确定性闸门
立刻暴露出问题：帧 60 相同，帧 120/180 与基线不同，`gfx` 625 → 401、`tris` 168946 →
89931、`m3g` 436 → 212。用 gdb 断点计数（`break thread_yield` 加计数器）测得
Doom3 在 200 帧里只调用 `Thread.yield()` **219 次**，调用栈是
`thread_yield ← nj_invoke_native ← nj_interp_run ← scheduler_step ← nj_midp_frame /
nj_vm_new_midlet`：它用 `yield()` 做加载/动画的握手，每次 park 1 ms 都会把节奏推向下一帧，
累积起来改变了游戏行为。

结论：`yield()` 的普遍语义不能动，只能针对"病态自旋"限速；而且必须保证
普通握手的 `yield()` 语义与之前逐位一致。

## 四、实现

- `include/nj2me/nj_config.h`：`#define NJ_YIELD_SPIN_LIMIT 1000`（编译期，可被移植层覆盖）。
- `struct nj_thread`：新增 `nj_u2 yield_spins`，记录当前显示帧内的 `yield()` 次数。
- `src/core/nj_lib_thread.c` `NJFN(thread_yield)`：
  - 主线程、UI 回调中的线程、正在执行 `paint()` 的线程直接返回 `NJ_OK`
    （前者的 `startApp()` 跑在帧循环之前；后两者 park 会导致帧无人收尾，
    与 `serviceRepaints()` 的排除项相同）；
  - `yield_spins < NJ_YIELD_SPIN_LIMIT` 时照旧立即返回；
  - 超过阈值后 `nj_thread_sleep(vm, th, 1)`，即 park 1 ms。
- `nj_vm_frame_done()`：每呈现一帧把所有线程的 `yield_spins` 清零（循环变量由
  `nj_u1` 改为 `nj_u2`）。

`nj_thread_sleep()` 返回 `NJ_ERR_TIMEOUT` 后，解释器的恢复点在**调用之后**（只有
monitor wait 会重试 invoke，见 `src/core/nj_interp.c:305-321`），因此不会无限重入。

阈值 1000 的依据：真机上任何握手/加载器每帧的 `yield()` 都远小于这个量级（Doom3 全程
219 次），而该标题每帧约 100 万次；1000 次空转的字节码成本约 4.5 M/900 帧，可忽略。

## 五、验证

- **2D 标题**：上表；`paints`/`gfx` 计数与抽帧逐字节不变。
- **Doom3 闸门**（8×、`--resident`、200 帧、`--dump-every 60`，`/tmp/jars/doom3.jar`）：
  限速后 `stats` 与 HEAD 完全一致（`paints=3 gfx=625 tris=168946 m3g=436`），
  帧 60/120/180 的 sha256 前缀逐位相同：`846057676cfed67a` / `543cc0ea37d9d37d` /
  `30564de52ed86047`。

  注意：`docs/notes/2026-11-27-hd-triangle-transfer.md` 里记的帧 120/180 值
  （resident `b2f32d1c682185d3` / `695e0c5a49938a7f`，plain `c65baebe4730fcbe` /
  `dc5cb60109dd03cb`）在**未改动的 HEAD 构建上就已经对不上**（只有帧 60 相符），
  是文档过期或 11-27 之后某次提交改变了输出；判定画面是否变化时请用同机
  base vs 改动逐字节比较。
- **新 fixture** `tests/yielddemo/YieldDemo.java`（ctest `check_yield_pace`）：复刻
  同样的 70 ms/`yield()` 循环，`paint()` 每帧打印 `YIELD frame=<n> spins=<m>`。
  检查器要求 40 帧内 `spins`/帧 < 5000、总 `bytecodes` < 2 M、最后一帧仍是
  `paint()` 画的红色。限速后约 976 spins/帧、`bytecodes=361,997`；未限速的 HEAD
  在 5 帧内已达 170 万 spins（约 57 万/帧）且 40 帧跑不完，测试能可靠抓到回归。

## 六、后续

- 这个标题 8× 剩下的约 4.8 ms/帧在 2D 放大/呈现（`hd_art_span` 标量放大 + 上传），
  与 `docs/notes/2026-11-28-gpu-2d-composition-plan.md` 的 L2 同一方向。
- 限速是编译期常量，未加运行时开关；如果某个移植层要保留"纯空转"行为，
  在工具链里覆盖 `NJ_YIELD_SPIN_LIMIT` 即可。
- 确定性回放的 `ms/frame` 里仍可能包含标题自己的等时钟循环；判断"慢"之前先看
  `paints`/`gfx` 与 `currentTimeMillis`/`yield` 的 native 计数（沿用 round 95 的规则）。
