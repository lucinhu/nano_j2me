package com.lucinhu.nj2me;

import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Player-visible text for the legacy Android frontend.
 *
 * <p>The app follows the device language. Chinese is the source language and the
 * fallback; any non-Chinese system language selects the English table below.
 * All code-facing identifiers stay language-neutral; strings built from display
 * fragments pass through {@link #t} at the literal that forms the fragment.
 */
final class Loc {
    private static final Map<String, String> EN = new HashMap<String, String>();
    static {
        EN.put("J2ME 堆内存（低内存手机建议 8 / 16 MB）", "J2ME heap memory (8 / 16 MB for low-memory phones)");
        EN.put("JAR 已就绪：", "JAR ready:");
        EN.put("JAR 数据损坏：", "JAR data corrupt:");
        EN.put("JAR 文件超过导入上限（64 MiB）。", "JAR file exceeds import limit (64 MiB).");
        EN.put("JAR 条目超过导入上限（65536 个）。", "JAR has too many entries (limit 65536).");
        EN.put("JAR 累计解压数据超过导入上限（256 MiB）。", "JAR total uncompressed size exceeds import limit (256 MiB).");
        EN.put("[.. 上级目录]", "[.. Parent directory]");
        EN.put("\n也可点“导入 JAR”浏览文件或输入路径，导入后启动。", "\nYou can also tap \"Import JAR\" to browse or enter a path, then launch after import.");
        EN.put("\n存档和 RMS 保存在应用私有目录。", "\nSaves and RMS data are stored in the app's private directory.");
        EN.put("\n尚未找到可读的 JAR。", "\nNo readable JAR found yet.");
        EN.put("上一游戏仍在关闭，请返回游戏库稍后重试。", "The previous game is still closing; return to the library and try again later.");
        EN.put("上次导入被系统中断，请重新选择文件；已完成的文件会保留在库中。", "The last import was interrupted; choose the file again. Completed files stay in the library.");
        EN.put("不是可用的 JAR：缺少 META-INF/MANIFEST.MF。", "Not a usable JAR: missing META-INF/MANIFEST.MF.");
        EN.put("使用系统文件选择器", "Use system file picker");
        EN.put("保存", "Save");
        EN.put("保存即时存档", "Save quick save");
        EN.put("内存不足，无法校验该 JAR。", "Not enough memory to verify this JAR.");
        EN.put("删除", "Delete");
        EN.put("刷新", "Refresh");
        EN.put("即时存档失败（", "Save state failed (");
        EN.put("即时存档已保存", "Quick save saved");
        EN.put("取消", "Cancel");
        EN.put("只支持 file:// 或 content:// 文件。", "Only file:// or content:// files are supported.");
        EN.put("右软", "Soft R");
        EN.put("声音（PCM16 / 44100Hz）", "Sound (PCM16 / 44100Hz)");
        EN.put("外部应用提供了无效的文件地址。", "The external app provided an invalid file URI.");
        EN.put("外部应用未提供文件地址。", "The external app did not provide a file URI.");
        EN.put("实体方向键/数字键可用；Back 为游戏右软键，Menu 打开控制菜单。\n", "Hardware D-pad/number keys work; Back is the game's right soft key, Menu opens the control menu.\n");
        EN.put("导入 JAR", "Import JAR");
        EN.put("导入后启动 JAR", "Import and launch JAR");
        EN.put("导入失败：", "Import failed:");
        EN.put("将 .jar 放入以下任一目录：\n", "Put .jar files in any of these directories:\n");
        EN.put("左软", "Soft L");
        EN.put("打开", "Open");
        EN.put("文件已在游戏库中。请先退出当前游戏，再点选启动。", "The file is already in the library. Exit the current game first, then select it to launch.");
        EN.put("文件路径为空。", "The file path is empty.");
        EN.put("文件选择器未返回文件地址。", "The file picker returned no file URI.");
        EN.put("无效的文件地址：", "Invalid file URI:");
        EN.put("无法使用系统文件选择器，使用内置浏览器。", "Cannot use the system file picker; using the built-in browser.");
        EN.put("无法创建游戏，可能内存不足。", "Cannot create the game; memory may be low.");
        EN.put("无法加载旧版 libnj2me.so：\n", "Cannot load legacy libnj2me.so:\n");
        EN.put("无法启动游戏", "Cannot launch game");
        EN.put("无法完成导入，请检查应用存储空间。", "Cannot complete the import; check app storage space.");
        EN.put("无法打开所选文件。", "Cannot open the selected file.");
        EN.put("无法解析 JAR 清单。", "Cannot parse the JAR manifest.");
        EN.put("无法读取 JAR：", "Cannot read JAR:");
        EN.put("无法读取文件。", "Cannot read the file.");
        EN.put("无法读取此目录；可返回上级或输入其他路径。", "Cannot read this directory; go up or enter another path.");
        EN.put("旧版 JNI 接口不完整：", "Legacy JNI interface incomplete:");
        EN.put("旧版与现代版使用同一包名，安装时互相替换。", "Legacy and modern builds use the same package name and replace each other on install.");
        EN.put("显示触摸键盘", "Show touch keyboard");
        EN.put("显示键盘", "Show keyboard");
        EN.put("未安装文件选择器，使用内置浏览器。", "No file picker installed; using the built-in browser.");
        EN.put("未指定 JAR 文件。", "No JAR file specified.");
        EN.put("正在复制并校验，请稍候…", "Copying and verifying, please wait…");
        EN.put("正在导入文件，请完成后重新打开下一个文件。", "Importing a file; reopen the next file when this completes.");
        EN.put("正在退出…", "Exiting…");
        EN.put("此 APK 混入了现代 native 库；请使用 legacy 构建（需要 nativeLegacyVersion / blitFrame）。", "This APK contains modern native libraries; use a legacy build (requires nativeLegacyVersion / blitFrame).");
        EN.put("此 APK 需要支持 API5 bitmap 回调的 legacy native 库。", "This APK needs a legacy native library with API5 bitmap callbacks.");
        EN.put("此精简版不提供平台 MP3/AMR/AAC、网络、蓝牙及传感器桥接；", "This trimmed build omits platform MP3/AMR/AAC, network, Bluetooth, and sensor bridges;");
        EN.put("此设备无法开启 PCM 声音，继续静音运行。", "This device cannot enable PCM sound; continuing muted.");
        EN.put("没有读取该文件的权限，请重新选择文件，或复制到 SD 卡后导入。", "No permission to read that file; choose it again or copy it to an SD card before importing.");
        EN.put("浏览文件与目录", "Browse files and directories");
        EN.put("游戏屏幕（下次启动生效）", "Game screen (takes effect next launch)");
        EN.put("游戏菜单", "Game menu");
        EN.put("继续即时存档", "Resume quick save");
        EN.put("继续游戏", "Resume game");
        EN.put("菜单", "Menu");
        EN.put("菜单 / 存档 / 返回游戏库", "Menu / saves / back to library");
        EN.put("设置", "Settings");
        EN.put("请先退出当前游戏，再点选启动。", "Exit the current game first, then select it to launch.");
        EN.put("请输入路径。", "Enter a path.");
        EN.put("输入 JAR 或目录的完整路径", "Enter the full path to a JAR or directory");
        EN.put("输入文件或目录路径", "Enter a file or directory path");
        EN.put("输入路径", "Enter path");
        EN.put("返回", "Back");
        EN.put("退出并返回游戏库", "Exit and return to library");
        EN.put("重新启动", "Restart");
        EN.put("隐藏", "Hide");
        EN.put("隐藏键盘", "Hide keyboard");
        EN.put("音频依赖核心自带解码/合成。即时存档失败时请使用游戏内 RMS 存档。\n", "Audio uses the core's own decoding/synthesis. If save state fails, use in-game RMS saves.\n");
        EN.put("），请用游戏内存档。", "), use an in-game save instead.");
    }

    private Loc() {
    }

    /** English unless the device language starts with Chinese. */
    static boolean english() {
        String language = Locale.getDefault().getLanguage();
        return language == null || !language.startsWith("zh");
    }

    /** Translate a player-visible string; unknown ids pass through. */
    static String t(String chinese) {
        if (!english()) {
            return chinese;
        }
        String english = EN.get(chinese);
        return english != null ? english : chinese;
    }
}
