package com.lucinhu.nj2me;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.HashMap;
import java.util.Map;

/** Exercise the same preference keys that survive an APK upgrade. */
public final class PadDefaultsTest {
    private static final String A = "Alpha.jar";
    private static final String B = "Beta.jar";

    /** Synchronous store for the host tests. No Android runtime needed. */
    private static final class Store extends Context implements SharedPreferences, SharedPreferences.Editor {
        private final Map<String, Object> data = new HashMap<>();

        public SharedPreferences getSharedPreferences(String name, int mode) {
            if (!"pad".equals(name)) throw new AssertionError(name);
            return this;
        }

        public Map<String, ?> getAll() { return data; }
        public String getString(String k, String d) { return (String) data.getOrDefault(k, d); }
        public float getFloat(String k, float d) { return (Float) data.getOrDefault(k, d); }
        public boolean getBoolean(String k, boolean d) { return (Boolean) data.getOrDefault(k, d); }
        public int getInt(String k, int d) { return (Integer) data.getOrDefault(k, d); }
        public Editor edit() { return this; }
        public Editor putString(String k, String v) { data.put(k, v); return this; }
        public Editor putFloat(String k, float v) { data.put(k, v); return this; }
        public Editor putBoolean(String k, boolean v) { data.put(k, v); return this; }
        public Editor putInt(String k, int v) { data.put(k, v); return this; }
        public Editor remove(String k) { data.remove(k); return this; }
        public Editor clear() { data.clear(); return this; }
        public void apply() {}
        public boolean commit() { return true; }
    }

    public static void main(String[] args) {
        Store ctx = new Store();
        PadConfig first = PadConfig.forGame(ctx, A);
        first.fitDefault(1280, 720);
        PadConfig.saveForGame(ctx, A, first, 1280, 720);
        Check.isTrue("saving the factory pad creates no private keys", ctx.getAll().isEmpty());

        ctx.putString("keys", "menu=0.85,0.1,1;");
        Check.eq("old empty default survives upgrade", PadConfig.forGame(ctx, A).keys.size(), 0);
        Check.eq("second game uses the same default", PadConfig.forGame(ctx, B).keys.size(), 0);
        Check.eq("corrupt menu is not an empty layout", PadConfig.parse("menu=NaN,0,1;"), null);
        Check.eq("malformed keys are ignored", PadConfig.parse("broken;"), null);
        Check.eq("legacy key without handle", PadConfig.parse("23,0.2,0.3,0.1,0.1;").keys.size(), 1);

        String digits = "8,0.1,0.6,0.1,0.1;8,0.6,0.6,0.1,0.1;23,0.7,0.7,0.1,0.1;";
        Check.eq("old classic gets diagonals", PadConfig.parse(digits).keys.get(1).code2, 19);
        Check.eq("custom duplicate remains a digit", PadConfig.parse("v2;" + digits).keys.get(1).code, 8);
        String full = PadConfig.full().blob();
        Check.eq("old right-hand digits survive", PadConfig.parse(full.substring(3)).blob(), full);
        for (int id : PadConfig.PRESET_IDS) {
            String blob = PadConfig.byId(id, 1280, 720).blob();
            Check.eq("preset round trip " + id, PadConfig.parse(blob).blob(), blob);
        }

        PadConfig blank = PadConfig.blank();
        blank.menuVisible = false;
        PadConfig.saveLayout(ctx, "controller", blank);
        PadConfig.full().save(ctx);
        PadConfig.setDefaultLayout(ctx, "controller");
        Check.eq("named default beats stale keys", PadConfig.forGame(ctx, A).blob(), blank.blob());
        PadConfig.deleteLayout(ctx, "controller");
        Check.eq("missing named layout falls back", PadConfig.load(ctx).blob(), PadConfig.full().blob());
        blank.save(ctx);
        Check.eq("saving clears the named selection", PadConfig.defaultLayout(ctx), null);

        PadConfig.setGameMenu(ctx, A, true);
        PadConfig shared = PadConfig.full();
        shared.menuVisible = false;
        shared.opacity = 0.4f;
        shared.save(ctx);
        PadConfig a = PadConfig.forGame(ctx, A);
        Check.eq("handle does not freeze keys", a.keys.size(), shared.keys.size());
        Check.isTrue("private handle", a.menuVisible && !PadConfig.forGame(ctx, B).menuVisible);
        a.opacity = 0.8f;
        PadConfig.saveForGame(ctx, A, a, 1280, 720);
        Check.eq("private opacity", PadConfig.forGame(ctx, A).opacity, 0.8f);
        Check.eq("default opacity unchanged", PadConfig.forGame(ctx, B).opacity, 0.4f);
        blank.save(ctx);
        Check.eq("opacity does not freeze keys", PadConfig.forGame(ctx, A).keys.size(), 0);

        PadConfig own = PadConfig.byId(PadConfig.PRESET_DPAD, 1280, 720);
        PadConfig.saveForGame(ctx, A, own, 1280, 720);
        shared.save(ctx);
        Check.eq("own keys win", PadConfig.forGame(ctx, A).blob(), own.blob());
        Check.eq("own preset wins", PadConfig.forGame(ctx, A).preset, own.preset);
        Check.eq("other game follows edits", PadConfig.forGame(ctx, B).blob(), shared.blob());
        PadConfig.saveForGame(ctx, B, blank, 1280, 720);
        Check.eq("private empty pad survives", PadConfig.forGame(ctx, B).keys.size(), 0);
        PadConfig.forgetGame(ctx, A);
        Check.eq("follow restores keys and handle", PadConfig.forGame(ctx, A).blob(), shared.blob());
        Check.eq("follow restores opacity", PadConfig.forGame(ctx, A).opacity, shared.opacity);
        Check.eq("follow does not reset other games", PadConfig.forGame(ctx, B).keys.size(), 0);

        Check.eq("auto fit before user choice", PadConfig.Picture.load(ctx), null);
        new PadConfig.Picture(PictureFit.MODE_CUSTOM, 1.25f, 18f, -4f).save(ctx);
        PadConfig.forgetGame(ctx, B);
        PadConfig.Picture picture = PadConfig.Picture.load(ctx);
        Check.eq("shared mode", picture.mode, PictureFit.MODE_CUSTOM);
        Check.eq("shared zoom", picture.zoom, 1.25f);
        Check.eq("shared X", picture.panX, 18f);
        Check.eq("shared Y", picture.panY, -4f);
        PadConfig.Picture.clear(ctx);
        Check.eq("reset restores auto fit", PadConfig.Picture.load(ctx), null);
        Check.done();
    }
}
