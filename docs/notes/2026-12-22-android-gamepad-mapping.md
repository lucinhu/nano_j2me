# Android 手柄支持与按键映射

日期：2026-12-22。对应 issue #4（手柄映射；自由缩放已由双指缩放/平移实现）。

## 之前的状态

`src/port/android/nj_port_android.c` 里有一张硬编码的 `k_gamepadmap[]`，只覆盖
10 个按键代码，玩家不能修改。它把 Android 的 `KEYCODE_BUTTON_C`（98）当成左软键、
`KEYCODE_BUTTON_X`（99）当成游戏 A，与常见手柄的 A/B/X/Y 布局对不上；Y（100）、
Z（101）、L3/R3、Mode 以及 HID 的扩展键（188–203）也没有覆盖。

## 现在的行为

- 新增 `GamepadMap.java`：纯 Java 的物理手柄按键 → 手机按键表，存放在
  `SharedPreferences("pad")` 的 `gamepad` 键下（全局，不随游戏改变），格式为
  `code:target;`。损坏或旧版数据逐条忽略，缺失项保持默认。
- 默认映射：

  | 手柄按键 | 发送的手机键 |
  |---|---|
  | A、R2 | 确定（23） |
  | B、Select | 右软键（4） |
  | X、Start | 左软键（82） |
  | Y | 游戏 A（29） |
  | L1 / R1 / L2 | 游戏 B / C / D（30 / 31 / 32） |
  | C、Z、L3、R3、Mode、扩展 1–16 | 不映射（忽略） |

- 游戏内面板「游戏」区新增**手柄映射**。每个按键一行，点开从 `KeyCatalog`
  （与屏幕键盘同一张 `k_keymap`）选择目标，支持“不映射”和“恢复默认映射”。
- 十字键和左摇杆固定对应上下左右：方向键按键事件走原有 `dispatchKeyEvent`；
  左摇杆与 hat 轴由 `dispatchGenericMotionEvent` 读取（0.5 死区），合成为
  `DPAD_UP/DOWN/LEFT/RIGHT`，覆盖已有方向键状态，不会出现只发按下不发抬起。
- 物理手机键与手柄键指向同一目标时按引用计数合并：第一个来源按下才向 MIDlet
  发 down，最后一个来源松开才发 up。
- 面板打开、Activity 暂停、输入设备被移除（`InputDeviceListener`）都会释放当前
  持有键，避免蓝牙手柄断连后按键卡住。
- 删除了 native 层的 `k_gamepadmap`：手柄按键在 Java 层已经翻译成 `k_keymap`
  中的手机键代码，再经 `nativeKey` 交给原生键盘表，避免两张表不一致。

## 验证

- `tools/check_android_java.sh`：全部通过；新增 `GamepadMapTest` 108 项检查
  （默认布局、全部 31 个按键代码、改键、重置、持久化往返、损坏数据回退）。
- Java 源码用 `android-35/android.jar` 以 `-source 8 -target 8` 编译通过。
- x86_64 debug APK 构建成功（`tools/build_android_apk.sh --abi x86_64`）。在
  `OpenHV_API36_googleapis`（Android 16，320×640）上安装并以《1942》验证：面板
  「手柄映射」可打开；把 A 从默认的“确定”改成“右软键”并确认写入
  `SharedPreferences("pad")`；执行 `adb shell input keyevent 96` 后游戏从音效
  询问页进入标题页；点“恢复默认映射”后重新读回 `96:23`（A→确定）。
- 尚未连接真实蓝牙/有线手柄；左摇杆与 hat 轴由 `dispatchGenericMotionEvent`
  读取，只做了构建与代码路径检查，没有在实体手柄上验证。
