package com.hellomoto.fullscreen;

import javax.microedition.lcdui.Canvas;

/*
 * Fixture-only stand-in for the full-screen Canvas base class some Motorola
 * MIDlets bundle.  A JAR shipping both this class and FullCanvas must get its
 * own hierarchy at runtime instead of the built-in Nokia FullCanvas.
 */
public abstract class FullCn extends Canvas {
    protected FullCn() {
        super();
    }

    public int getWidth() {
        return 176;
    }

    public int getHeight() {
        return 220;
    }
}
