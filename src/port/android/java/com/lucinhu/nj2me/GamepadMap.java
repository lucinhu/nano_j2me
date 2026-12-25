package com.lucinhu.nj2me;

import android.content.Context;
import android.content.SharedPreferences;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * Physical gamepad buttons and the phone keys they stand for.
 *
 * <p>A Bluetooth or wired controller reaches Android as its own key codes
 * (KEYCODE_BUTTON_A and friends).  A MIDlet only understands the handset keys
 * the port's native table translates, so those buttons need a translation on
 * the Java side.  This class is that translation: the defaults follow the
 * conventional J2ME layout (A fires, B cancels, X is the left soft key, Y is
 * game button A, the shoulders and triggers fill the rest), and every button
 * can be pointed at any key the on-screen keypad can emit.
 *
 * <p>The table is global, not per game: a controller's buttons should mean the
 * same thing in every title.  It lives in the same {@code "pad"} preferences as
 * the on-screen keypad, under its own key so saving a keypad layout never
 * overwrites it.  No {@code android.view} types are used here, so the mapping
 * logic can be tested off the device.
 */
final class GamepadMap {

    /** Sentinels for "this button is deliberately not forwarded". */
    static final int NONE = 0;

    private static final String PREF = "pad";
    private static final String KEY = "gamepad";
    private static final int FIRE = 23;
    private static final int SOFT_RIGHT = 4;
    private static final int SOFT_LEFT = 82;
    private static final int GAME_A = 29;
    private static final int GAME_B = 30;
    private static final int GAME_C = 31;
    private static final int GAME_D = 32;

    /** One physical button: what Android calls it and what it currently sends. */
    static final class Button {
        final int code;
        final String label;
        final int def;
        int target;

        Button(int code, String label, int target) {
            this.code = code;
            this.label = label;
            this.def = target;
            this.target = target;
        }
    }

    private final List<Button> all = new ArrayList<Button>();

    GamepadMap() {
        /* Android key codes, written out so this class stays plain Java. */
        add(96, "A", FIRE);               /* KEYCODE_BUTTON_A */
        add(97, "B", SOFT_RIGHT);         /* KEYCODE_BUTTON_B */
        add(98, "C", NONE);               /* KEYCODE_BUTTON_C */
        add(99, "X", SOFT_LEFT);          /* KEYCODE_BUTTON_X */
        add(100, "Y", GAME_A);            /* KEYCODE_BUTTON_Y */
        add(101, "Z", NONE);              /* KEYCODE_BUTTON_Z */
        add(102, "L1", GAME_B);           /* KEYCODE_BUTTON_L1 */
        add(103, "R1", GAME_C);           /* KEYCODE_BUTTON_R1 */
        add(104, "L2", GAME_D);           /* KEYCODE_BUTTON_L2 */
        add(105, "R2", FIRE);             /* KEYCODE_BUTTON_R2 */
        add(106, "L3", NONE);             /* KEYCODE_BUTTON_THUMBL */
        add(107, "R3", NONE);             /* KEYCODE_BUTTON_THUMBR */
        add(108, "Start", SOFT_LEFT);     /* KEYCODE_BUTTON_START */
        add(109, "Select", SOFT_RIGHT);   /* KEYCODE_BUTTON_SELECT */
        add(110, "Mode", NONE);           /* KEYCODE_BUTTON_MODE */
        for (int i = 0; i < 16; i++) {
            add(188 + i, Loc.t("扩展 ") + (i + 1), NONE);  /* KEYCODE_BUTTON_1..16 */
        }
    }

    private void add(int code, String label, int target) {
        all.add(new Button(code, label, target));
    }

    /** Android gamepad button codes: 96..110 and the generic 188..203. */
    static boolean isGamepadButton(int code) {
        return (code >= 96 && code <= 110) || (code >= 188 && code <= 203);
    }

    int targetFor(int code) {
        for (int i = 0; i < all.size(); i++) {
            if (all.get(i).code == code) {
                return all.get(i).target;
            }
        }
        return NONE;
    }

    void setTarget(int code, int target) {
        for (int i = 0; i < all.size(); i++) {
            if (all.get(i).code == code) {
                all.get(i).target = Math.max(0, target);
                return;
            }
        }
    }

    void reset() {
        for (int i = 0; i < all.size(); i++) {
            all.get(i).target = all.get(i).def;
        }
    }

    int changedCount() {
        int n = 0;
        for (int i = 0; i < all.size(); i++) {
            if (all.get(i).target != all.get(i).def) {
                n++;
            }
        }
        return n;
    }

    List<Button> buttons() {
        return Collections.unmodifiableList(all);
    }

    /** The persisted form: one {@code code:target;} record per button. */
    String blob() {
        StringBuilder b = new StringBuilder(all.size() * 10);
        for (int i = 0; i < all.size(); i++) {
            Button button = all.get(i);
            b.append(button.code).append(':').append(button.target).append(';');
        }
        return b.toString();
    }

    /**
     * Reads a stored table.  Missing, unknown and malformed entries keep the
     * defaults, so an older or damaged preference can never lose the standard
     * layout.
     */
    static GamepadMap parse(String blob) {
        GamepadMap map = new GamepadMap();
        if (blob == null || blob.length() == 0) {
            return map;
        }
        String[] records = blob.split(";");
        for (int i = 0; i < records.length; i++) {
            String record = records[i].trim();
            int colon = record.indexOf(':');
            if (colon <= 0 || colon + 1 >= record.length()) {
                continue;
            }
            int code;
            int target;
            try {
                code = Integer.parseInt(record.substring(0, colon).trim());
                target = Integer.parseInt(record.substring(colon + 1).trim());
            } catch (NumberFormatException e) {
                continue;
            }
            if (!isGamepadButton(code) || target < 0) {
                continue;
            }
            map.setTarget(code, target);
        }
        return map;
    }

    static GamepadMap load(Context ctx) {
        SharedPreferences p = ctx.getSharedPreferences(PREF, Context.MODE_PRIVATE);
        return parse(p.getString(KEY, null));
    }

    void save(Context ctx) {
        ctx.getSharedPreferences(PREF, Context.MODE_PRIVATE)
                .edit().putString(KEY, blob()).apply();
    }
}
