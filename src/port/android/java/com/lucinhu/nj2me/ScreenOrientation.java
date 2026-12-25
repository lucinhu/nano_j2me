package com.lucinhu.nj2me;

import android.content.pm.ActivityInfo;

/** The host window can rotate independently of the MIDlet's logical canvas. */
enum ScreenOrientation {
    GAME("game", Loc.t("按游戏比例"), ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED),
    SYSTEM("system", Loc.t("跟随系统"), ActivityInfo.SCREEN_ORIENTATION_FULL_USER),
    LANDSCAPE("landscape", Loc.t("横屏"), ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE),
    REVERSE_LANDSCAPE("reverse_landscape", Loc.t("反向横屏"),
            ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE),
    PORTRAIT("portrait", Loc.t("竖屏"), ActivityInfo.SCREEN_ORIENTATION_PORTRAIT),
    REVERSE_PORTRAIT("reverse_portrait", Loc.t("反向竖屏"),
            ActivityInfo.SCREEN_ORIENTATION_REVERSE_PORTRAIT);

    final String key;
    private final String title;
    private final int request;

    ScreenOrientation(String key, String title, int request) {
        this.key = key;
        this.title = title;
        this.request = request;
    }

    static ScreenOrientation parse(String key) {
        for (ScreenOrientation mode : values()) {
            if (mode.key.equals(key)) return mode;
        }
        return GAME;
    }

    static String[] labels() {
        ScreenOrientation[] modes = values();
        String[] labels = new String[modes.length];
        for (int i = 0; i < modes.length; i++) labels[i] = modes[i].title;
        return labels;
    }

    int requestFor(int width, int height) {
        if (this != GAME) return request;
        return width > height ? LANDSCAPE.request : PORTRAIT.request;
    }
}
