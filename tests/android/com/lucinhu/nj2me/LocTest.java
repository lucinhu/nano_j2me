package com.lucinhu.nj2me;

import java.util.Locale;

public final class LocTest {
    public static void main(String[] args) {
        Locale old = Locale.getDefault();
        try {
            Locale.setDefault(Locale.SIMPLIFIED_CHINESE);
            Check.eq("Chinese source language", Loc.t("保存"), "保存");
            Check.eq("unknown Chinese passes through", Loc.t("未知字符串"), "未知字符串");
            Check.isTrue("Chinese mode", !Loc.english());

            Locale.setDefault(Locale.US);
            Check.isTrue("English mode", Loc.english());
            Check.eq("English label", Loc.t("保存"), "Save");
            Check.eq("English sentence", Loc.t("游戏"), "Games");
            Check.eq("English number fragment", Loc.t(" 个游戏"), " games");
            Check.eq("English date pattern", Loc.t("M月d日 HH:mm"), "MMM d, HH:mm");
            Check.eq("English colon spacing", Loc.t("："), ": ");
            Check.eq("unknown English passes through", Loc.t("unknown"), "unknown");
        } finally {
            Locale.setDefault(old);
        }
        Check.done();
    }
}
