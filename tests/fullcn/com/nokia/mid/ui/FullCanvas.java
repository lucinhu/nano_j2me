package com.nokia.mid.ui;

import com.hellomoto.fullscreen.FullCn;

/*
 * The fixture JAR's own FullCanvas.  It must shadow the runtime's built-in
 * class only when the JAR also carries its FullCn superclass.
 */
public abstract class FullCanvas extends FullCn {
    protected FullCanvas() {
        super();
    }
}
