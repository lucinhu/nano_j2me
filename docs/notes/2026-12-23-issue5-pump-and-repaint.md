# issue #5：libretro 加载慢与按键被隐式重绘吞掉

日期：2026-12-23（2026-12-24 合入远端修复）。对应 issue #5（BetterCallShiv 报告的两个问题及补丁）。

## 根因与远端修复

1. **libretro 下加载慢/黑屏。** `scheduler_step()` 在嵌套 C 调用（典型是
   `paint()`）耗尽一个字节码 quantum 后，每个 quantum 都调用
   `port_idle()`/`port_sleep()`。libretro 的 idle 会等到下一帧
   `retro_run()`，于是 `paint()` 里的加载循环每帧只前进一个 quantum。
   远端提交 `2b2c7ccc` 在 `src/core/nj_thread.c` 增加
   `pump_should_wait()`：只在 `in_call_pump` 且非确定性模式下，对时钟
   未前进的连续 256 个 quantum 跳过错峰等待，到阈值才让出给宿主，同时
   继续每轮轮询其他线程；时钟前进、普通阻塞等待和确定性步进保持原样。
   状态字段 `pump_clock_ms`/`pump_quanta` 在 `src/core/nj_internal.h`。
2. **按键被隐式重绘吞掉。** 普通 `Canvas` 自己通过 `serviceRepaints()`
   驱动重绘时，按键回调后的隐式 `nj_midp_repaint()` 可能先跑完 `paint()`，
   把游戏还没读到的按键消费掉。远端提交 `2ed2a03d` 在
   `src/midp/lcdui/input.inc` 增加 `app_paints_itself()`：`GameCanvas` 的
   `app_painted & 2`，或普通 `Canvas` 的 `app_painted & 1` 且
   `nj_midp_recent_paint()` 时，不再为按键字符、按键重复和指针事件排队
   隐式重绘。`nj_midp_recent_paint()` 定义在 `src/midp/nj_midp.h`，帧循环
   `src/midp/nj_lib_midlet.c` 共用同一判定；显式重绘请求与空闲后的回退
   补画保持不变。

## 合并说明

本地 12-23 的草稿修复与远端的 `2b2c7ccc`/`2ed2a03d` 重复：按用户要求
丢弃本地 `src/` 修改，以及重复的 `tests/test_scheduler_pump.c`、
`tests/test_lcdui.c` 用例，以远端实现和 `tests/test_thread_lifecycle.c`、
`tests/test_display_serially.c` 中的回归用例为准。保留本地新增的 libretro
端到端回归：`tests/slowpaint/SlowPaintDemo.java`、
`tools/make_slowpaint_jar.sh`、`tools/check_libretro_slowpaint.sh` 及
`cmake/tests/Fixtures.cmake`、`cmake/tests/Libretro.cmake` 的接入。

## 验证

- `tests/test_thread_lifecycle.c` 的 parked-callback/pump 用例通过。
- `tests/test_display_serially.c` 的 `test_canvas_input_cadence` 通过。
- `check_libretro_slowpaint`：`paint()` 循环 200 万次后填绿，libretro 跑
  60 帧时第 60 帧已为绿色（基线逐 quantum 让出时第 60 帧仍为黑色）。
- 重新运行 `tools/make_sensor_jar.sh` 生成 JSR 256 夹具后，完整 CTest
  234/234 通过。
- 报告者提到的具体游戏不在本地语料库中，实体设备/真实手柄尚未验证。
