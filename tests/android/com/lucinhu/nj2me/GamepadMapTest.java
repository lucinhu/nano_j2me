package com.lucinhu.nj2me;

import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * The controller translation table, off the device.
 *
 * <p>The player already has one place to change a mapping and expects the
 * change to stay after the game restarts.  These checks pin the default
 * layout, the full set of Android button codes a pad can send, and what a
 * damaged or older preference leaves behind.
 */
public final class GamepadMapTest {

    private GamepadMapTest() {
    }

    public static void main(String[] args) {
        Check.section("Android gamepad button codes are all covered");
        for (int code = 96; code <= 110; code++) {
            Check.isTrue(code + " is a gamepad button", GamepadMap.isGamepadButton(code));
        }
        for (int code = 188; code <= 203; code++) {
            Check.isTrue(code + " is a generic gamepad button",
                    GamepadMap.isGamepadButton(code));
        }
        int[] notGamepad = { 0, 19, 20, 21, 22, 23, 24, 25, 29, 30, 31, 32,
                66, 82, 95, 111, 187, 204 };
        for (int code : notGamepad) {
            Check.isTrue(code + " is not claimed as a gamepad button",
                    !GamepadMap.isGamepadButton(code));
        }

        Check.section("the default layout matches the J2ME convention");
        GamepadMap defaults = new GamepadMap();
        Check.eq("31 physical buttons", defaults.buttons().size(), 31);
        Check.eq("A fires", defaults.targetFor(96), 23);
        Check.eq("B is the right soft key", defaults.targetFor(97), 4);
        Check.eq("C is unmapped", defaults.targetFor(98), GamepadMap.NONE);
        Check.eq("X is the left soft key", defaults.targetFor(99), 82);
        Check.eq("Y is game button A", defaults.targetFor(100), 29);
        Check.eq("Z is unmapped", defaults.targetFor(101), GamepadMap.NONE);
        Check.eq("L1 is game button B", defaults.targetFor(102), 30);
        Check.eq("R1 is game button C", defaults.targetFor(103), 31);
        Check.eq("L2 is game button D", defaults.targetFor(104), 32);
        Check.eq("R2 fires too", defaults.targetFor(105), 23);
        Check.eq("L3 is unmapped", defaults.targetFor(106), GamepadMap.NONE);
        Check.eq("R3 is unmapped", defaults.targetFor(107), GamepadMap.NONE);
        Check.eq("Start is the left soft key", defaults.targetFor(108), 82);
        Check.eq("Select is the right soft key", defaults.targetFor(109), 4);
        Check.eq("Mode is unmapped", defaults.targetFor(110), GamepadMap.NONE);
        for (int code = 188; code <= 203; code++) {
            Check.eq("generic button " + code + " starts unmapped",
                    defaults.targetFor(code), GamepadMap.NONE);
        }
        Check.eq("an unknown code maps to nothing", defaults.targetFor(55),
                GamepadMap.NONE);
        Check.eq("a fresh table has no custom entries", defaults.changedCount(), 0);

        Check.section("remapping one button leaves the others alone");
        defaults.setTarget(98, 67);
        Check.eq("C now clears", defaults.targetFor(98), 67);
        Check.eq("one changed entry", defaults.changedCount(), 1);
        defaults.setTarget(96, GamepadMap.NONE);
        Check.eq("A can be switched off", defaults.targetFor(96), GamepadMap.NONE);
        Check.eq("two changed entries", defaults.changedCount(), 2);
        defaults.setTarget(55, 67);
        Check.eq("an unknown code cannot be added", defaults.targetFor(55),
                GamepadMap.NONE);
        defaults.setTarget(101, -9);
        Check.eq("a negative target becomes unmapped", defaults.targetFor(101),
                GamepadMap.NONE);
        defaults.reset();
        Check.eq("reset restores the defaults", defaults.blob(),
                new GamepadMap().blob());
        Check.eq("reset clears the change count", defaults.changedCount(), 0);

        Check.section("every button has a unique code and a readable name");
        Set<Integer> codes = new HashSet<Integer>();
        boolean labels = true;
        boolean targets = true;
        List<GamepadMap.Button> buttons = defaults.buttons();
        for (GamepadMap.Button b : buttons) {
            if (!codes.add(b.code)) {
                Check.isTrue("duplicate code " + b.code, false);
            }
            if (b.label == null || b.label.length() == 0) {
                labels = false;
            }
            if (b.target < 0) {
                targets = false;
            }
        }
        Check.eq("no duplicate button codes", codes.size(), buttons.size());
        Check.isTrue("every button has a name", labels);
        Check.isTrue("every target is non-negative", targets);

        Check.section("the preference blob round-trips");
        GamepadMap custom = new GamepadMap();
        custom.setTarget(100, 24);
        custom.setTarget(105, GamepadMap.NONE);
        custom.setTarget(188, 82);
        String blob = custom.blob();
        GamepadMap back = GamepadMap.parse(blob);
        Check.eq("Y sends volume up", back.targetFor(100), 24);
        Check.eq("R2 is off", back.targetFor(105), GamepadMap.NONE);
        Check.eq("extra button 1 is the left soft key", back.targetFor(188), 82);
        Check.eq("unchanged button keeps its default", back.targetFor(96), 23);
        Check.eq("changed count survives", back.changedCount(), custom.changedCount());
        Check.eq("blob round-trips exactly", back.blob(), blob);

        Check.section("missing or damaged preferences keep a usable table");
        Check.eq("a missing blob is the default", GamepadMap.parse(null).blob(),
                new GamepadMap().blob());
        Check.eq("an empty blob is the default", GamepadMap.parse("").blob(),
                new GamepadMap().blob());
        GamepadMap damaged = GamepadMap.parse(
                "bogus;96:x;97:-1;999:23;100:4;105;105:;:;188:82;");
        Check.eq("a valid record survives damage", damaged.targetFor(100), 4);
        Check.eq("generic button 1 survives", damaged.targetFor(188), 82);
        Check.eq("bad A record keeps the default", damaged.targetFor(96), 23);
        Check.eq("bad R2 record keeps the default", damaged.targetFor(105), 23);
        Check.eq("unknown code is ignored", damaged.targetFor(999),
                GamepadMap.NONE);
        Check.eq("only the two good records changed", damaged.changedCount(), 2);

        Check.done();
    }
}
