package com.lucinhu.nj2me;

import android.content.pm.ActivityInfo;

public final class ScreenOrientationTest {
    public static void main(String[] args) {
        ScreenOrientation game = ScreenOrientation.GAME;
        Check.eq("old sidecar", ScreenOrientation.parse(null), game);
        Check.eq("unknown choice", ScreenOrientation.parse("invalid"), game);
        Check.eq("portrait game", game.requestFor(240, 320),
                ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
        Check.eq("landscape game", game.requestFor(320, 240),
                ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        Check.eq("square retains the old portrait preference", game.requestFor(240, 240),
                ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
        Check.eq("system honours the user lock", ScreenOrientation.parse("system").requestFor(240, 320),
                ActivityInfo.SCREEN_ORIENTATION_FULL_USER);
        Check.eq("reverse landscape", ScreenOrientation.parse("reverse_landscape").requestFor(240, 320),
                ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE);
        Check.eq("reverse portrait", ScreenOrientation.parse("reverse_portrait").requestFor(320, 240),
                ActivityInfo.SCREEN_ORIENTATION_REVERSE_PORTRAIT);
        for (ScreenOrientation mode : ScreenOrientation.values()) {
            Check.eq("round trip " + mode, ScreenOrientation.parse(mode.key), mode);
            if (mode != game) {
                Check.eq("override ignores the canvas aspect " + mode, mode.requestFor(320, 240),
                        mode.requestFor(240, 320));
            }
        }
        Check.done();
    }
}
