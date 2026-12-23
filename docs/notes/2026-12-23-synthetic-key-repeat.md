# 长按按键时合成 keyRepeated

日期：2026-12-23。对应 issue #3（Alladin 方向键按住时不能持续移动）。

## 根因

0.6.0 起 `Canvas.hasRepeatEvents()` 返回 `true`，并实现了把宿主自动重复作为
`NJ_EV_KEY_REPEAT` 转发到 `Canvas.keyRepeated()` 的路径。但只有 SDL2 键盘会把
操作系统的自动重复事件送进运行时；libretro、Android 的实体/屏幕按键、Web
（`web/js/input.js` 会丢弃浏览器的 `event.repeat`）和 headless 按键脚本都只产生
按下和释放，不产生重复事件。因此 Alladin 在按住方向键时只收到一次
`keyRepeated()`，而它需要重复回调才能持续行走。SDL2 键盘在宿主机上正常，正是
因为宿主提供了重复事件。

## 现在的行为

- `nj_midp_frame()` 在帧边界记录按住的规范按键（`nj_key`），在按下 500 ms 后
  调用 `nj_midp_key_repeat()`，之后每 50 ms 一次，使用 MIDlet 时钟
  `nj_now_ms()`，所以暂停、调速和确定性回放都按游戏时间走。
- 每个键每帧至多合成一次重复；宿主卡顿后不会补发一串。
- 端口自己产生的 `NJ_EV_KEY_REPEAT`（SDL2 自动重复）仍然立即投递，并把下一次
  合成时间重置到 50 ms 后，避免同一次按住被重复投递两次。
- 合成事件走与宿主重复完全相同的 `nj_midp_key_repeat()` 路径：
  `Canvas`/`GameCanvas` 按 `hasRepeatEvents()` 与压制标志调用
  `keyRepeated()`，有命令时跳过软键，CustomItem 和 List/Form 的导航行为不变。
- 按键状态属于宿主实时输入，不写入存档；载入快照会清空按住的追踪状态。
- 常量是 `NJ_MIDP_KEY_REPEAT_DELAY_MS`（500）和
  `NJ_MIDP_KEY_REPEAT_INTERVAL_MS`（50），定义在 `src/midp/nj_midp.h`。

## 验证

- `tests/test_text_input.c` 的 `synthetic_repeat_test` 覆盖 500 ms 首次延迟、
  50 ms 间隔、释放停止、宿主重复重置截止时间，以及长时间卡顿后的单次合成。
  完整 CTest 232/232 通过。
- 原始 Alladin JAR 的无头对比：同一串按键先用重复 `right` 点按进入房间，再
  `700:right:down,860:right:up` 长按。0.6.2 发布版二进制（`build/linux-zig/nj2me`）
  停在第一间房并只走一步；包含本改动的 `build/nj2me` 在 700–840 帧连续穿过
  市场并到达下一段提示。证据：
  `.local-tools/debug-runs/issue3-alladin-hold-016-{baseline,fixed}/` 和
  `issue3-alladin-hold-016-compare.png`。
- 目标设备（libretro/独立版实体设备）与真实手柄尚未实际验证，需由实体设备确认。

## 限制

- 这不是游戏自己的逻辑：只提供 MIDP 标准的重复回调，不改变 `keyPressed()`/`keyReleased()`。
- 没有实现 `keyRepeated()` 或自行处理重复的游戏不受影响；报告说没有
  `keyRepeated` 的 Stranded 2 不会因此改变。
