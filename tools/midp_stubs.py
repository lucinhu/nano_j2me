#!/usr/bin/env python3
"""
Generate and compile the MIDP/CLDC signature stubs needed to build MIDlets with
a modern JDK.

WHY THIS EXISTS

javax.microedition.* does not exist in Java SE, so a modern javac cannot compile
a MIDlet at all without something to compile against.  In 2004 you used the
WTK's cldcapi.jar; that toolchain is gone, so this script generates the
signatures.

The stubs are used ONLY for compilation.  They are never packaged into the
generated JAR: the real implementations are the ones in src/midp/, written in
C.  A stub body therefore throws, so that a stub accidentally ending up on a
runtime classpath fails loudly instead of silently doing nothing.

Scope: the API surface a MIDlet actually calls, plus the constants.  Anything
missing shows up as a compile error naming the member, which is a clear enough
signal to add it here.

Usage:
    python3 tools/midp_stubs.py [--out DIR] [--quiet]
Prints the classpath to put on javac's -classpath.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

# ---------------------------------------------------------------------------
# The signatures.  Kept terse: "name(args):ret" with a leading "static " or a
# "CONST type = value" form for constants.
# ---------------------------------------------------------------------------
CLASSES = {
    "javax/microedition/midlet/MIDletStateChangeException": {
        "extends": "Exception",
        "methods": ["public MIDletStateChangeException()",
                    "public MIDletStateChangeException(String)"],
    },
    "javax/microedition/midlet/MIDlet": {
        "extends": "Object", "abstract": True,
        "methods": [
            "protected MIDlet()",
            "protected abstract void startApp() throws javax.microedition.midlet.MIDletStateChangeException",
            "protected abstract void pauseApp()",
            "protected abstract void destroyApp(boolean) throws javax.microedition.midlet.MIDletStateChangeException",
            "public final void notifyDestroyed()",
            "public final void notifyPaused()",
            "public final void resumeRequest()",
            "public final String getAppProperty(String)",
            "public final boolean platformRequest(String)",
            "public final boolean checkPermission(String)",
        ],
    },
    "javax/microedition/lcdui/CommandListener": {
        "interface": True,
        "methods": ["void commandAction(Command, Displayable)"],
    },
    "javax/microedition/lcdui/ItemCommandListener": {
        "interface": True,
        "methods": ["void commandAction(Command, Item)"],
    },
    "javax/microedition/lcdui/ItemStateListener": {
        "interface": True,
        "methods": ["void itemStateChanged(Item)"],
    },
    "javax/microedition/lcdui/Command": {
        "constants": {"SCREEN": "1", "BACK": "2", "CANCEL": "3", "OK": "4",
                      "HELP": "5", "STOP": "6", "EXIT": "7", "ITEM": "8",
                      "PRIORITY_1": "1", "PRIORITY_2": "2"},
        "methods": [
            "public Command(String, int, int)",
            "public Command(String, int, int, int)",
            "public int getCommandType()",
            "public String getLabel()",
            "public String getLongLabel()",
            "public int getPriority()",
        ],
    },
    "javax/microedition/lcdui/Displayable": {
        "methods": [
            "public String getTitle()",
            "public void setTitle(String)",
            "public Ticker getTicker()",
            "public void setTicker(Ticker)",
            "public void addCommand(Command)",
            "public void removeCommand(Command)",
            "public void setCommandListener(CommandListener)",
            "public boolean isShown()",
            "public boolean isFullScreenMode()",
            "public int getWidth()",
            "public int getHeight()",
            # The character of the key that was pressed.  MIDP declares it
            # final, so a subclass cannot narrow it and a title that declares
            # its own getKeyChar() would not compile against the real API
            # either.
            "public final int getKeyChar()",
            # PROTECTED in MIDP, not public: a subclass that declares it
            # protected - which is what every MIDlet does, because that is the
            # signature the API documents - cannot narrow a public method, and
            # javac rejects the override.  Found building Game15MIDlet.
            "protected void sizeChanged(int, int)",
        ],
    },
    "javax/microedition/lcdui/Canvas": {
        "extends": "Displayable", "abstract": True,
        "constants": {"KEY_NUM0": "48", "KEY_NUM1": "49", "KEY_NUM2": "50",
                      "KEY_NUM3": "51", "KEY_NUM4": "52", "KEY_NUM5": "53",
                      "KEY_NUM6": "54", "KEY_NUM7": "55", "KEY_NUM8": "56",
                      "KEY_NUM9": "57", "KEY_STAR": "42", "KEY_POUND": "35",
                      "KEY_UP": "-1", "KEY_DOWN": "-2", "KEY_LEFT": "-3",
                      "KEY_RIGHT": "-4", "KEY_FIRE": "-5",
                      "KEY_SOFTKEY1": "-6", "KEY_SOFTKEY2": "-7",
                      "KEY_SOFTKEY3": "-8",
                      "UP": "1", "DOWN": "6", "LEFT": "2", "RIGHT": "5",
                      "FIRE": "8", "GAME_A": "9", "GAME_B": "10",
                      "GAME_C": "11", "GAME_D": "12"},
        "methods": [
            "protected Canvas()",
            "protected abstract void paint(Graphics)",
            "protected void keyPressed(int)",
            "protected void keyReleased(int)",
            "protected void keyRepeated(int)",
            "protected void pointerPressed(int, int)",
            "protected void pointerReleased(int, int)",
            "protected void pointerDragged(int, int)",
            "public final void repaint()",
            "public final void repaint(int, int, int, int)",
            "public final void serviceRepaints()",
            "public void setFullScreenMode(boolean)",
            "public boolean isFullScreenMode()",
            "public boolean hasPointerEvents()",
            "public boolean hasPointerMotionEvents()",
            "public int getGameAction(int)",
            "public int getKeyCode(int)",
            "public String getKeyName(int)",
            "public final boolean isDoubleBuffered()",
            "public int getWidth()",
            "public int getHeight()",
        ],
    },
    "javax/microedition/lcdui/Graphics": {
        "constants": {"HCENTER": "1", "VCENTER": "2", "LEFT": "4", "RIGHT": "8",
                      "TOP": "16", "BOTTOM": "32", "BASELINE": "64",
                      "SOLID": "0", "DOTTED": "1"},
        "methods": [
            "public void translate(int, int)",
            "public int getTranslateX()", "public int getTranslateY()",
            "public int getColor()",
            "public int getRedComponent()", "public int getGreenComponent()",
            "public int getBlueComponent()", "public int getAlphaComponent()",
            "public int getGrayScale()",
            "public void setColor(int)",
            "public void setColor(int, int, int)",
            "public void setGrayScale(int)",
            "public void setAlpha(int)",
            "public int getBlendMode()", "public void setBlendMode(int)",
            "public int getStrokeStyle()", "public void setStrokeStyle(int)",
            "public Font getFont()", "public void setFont(Font)",
            "public void setClip(int, int, int, int)",
            "public void clipRect(int, int, int, int)",
            "public int getClipX()", "public int getClipY()",
            "public int getClipWidth()", "public int getClipHeight()",
            "public void setXORMode(boolean)",
            "public void drawLine(int, int, int, int)",
            "public void drawRect(int, int, int, int)",
            "public void fillRect(int, int, int, int)",
            "public void drawRoundRect(int, int, int, int, int, int)",
            "public void fillRoundRect(int, int, int, int, int, int)",
            "public void drawArc(int, int, int, int, int, int)",
            "public void fillArc(int, int, int, int, int, int)",
            "public void drawTriangle(int, int, int, int, int, int)",
            "public void fillTriangle(int, int, int, int, int, int)",
            "public void drawString(String, int, int, int)",
            "public void drawString(String, int, int)",
            "public void drawSubstring(String, int, int, int, int, int)",
            "public void drawChar(char, int, int, int)",
            "public void drawChars(char[], int, int, int, int, int)",
            "public void drawImage(Image, int, int, int)",
            "public void drawRegion(Image, int, int, int, int, int, int, int, int)",
            "public void drawRegion(Image, int, int, int, int, int, int, int, int, int)",
            "public void drawRGB(int[], int, int, int, int, int, int, boolean)",
            "public void copyArea(int, int, int, int, int, int, int)",
        ],
    },
    "javax/microedition/lcdui/Image": {
        "methods": [
            "public static Image createImage(int, int)",
            "public static Image createImage(Image)",
            "public static Image createImage(int, int, int, int, int, int)",
            "public static Image createImage(byte[], int, int)",
            "public static Image createImage(byte[], int, int, int)",
            "public static Image createImage(String)",
            "public static Image createImage(java.io.InputStream)",
            "public static Image createRGBImage(int[], int, int, boolean)",
            "public static Image createImageFromBitmap(byte[], int, int)",
            "public Graphics getGraphics()",
            "public int getWidth()", "public int getHeight()",
            "public boolean isMutable()",
            "public void getRGB(int[], int, int, int, int, int, int)",
        ],
    },
    "javax/microedition/lcdui/Font": {
        "constants": {"FACE_SYSTEM": "0", "FACE_MONOSPACE": "32",
                      "FACE_PROPORTIONAL": "64",
                      "STYLE_PLAIN": "0", "STYLE_BOLD": "1",
                      "STYLE_ITALIC": "2", "STYLE_UNDERLINED": "4",
                      "SIZE_SMALL": "8", "SIZE_MEDIUM": "0", "SIZE_LARGE": "16"},
        "methods": [
            "public static Font getFont(int)",
            "public static Font getDefaultFont()",
            "public static Font getFont(int, int, int)",
            "public int getFace()", "public int getStyle()", "public int getSize()",
            "public boolean isPlain()", "public boolean isBold()",
            "public boolean isItalic()", "public boolean isUnderlined()",
            "public int getHeight()", "public int getBaselinePosition()",
            "public int charWidth(char)", "public int charsWidth(char[], int, int)",
            "public int stringWidth(String)", "public int substringWidth(String, int, int)",
            "public int getAscent()", "public int getDescent()",
        ],
    },
    "javax/microedition/lcdui/Ticker": {
        "methods": ["public Ticker(String)", "public String getString()",
                    "public void setString(String)"],
    },
    "javax/microedition/lcdui/AlertType": {
        "methods": [
            "public boolean playSound(Display)",
            "public String getTypeName(AlertType)",
        ],
    },
    "javax/microedition/lcdui/Alert": {
        "extends": "Screen",
        # DISMISS_COMMAND is a Command in the runtime, not an Object, and the
        # descriptor is part of the field's identity.
        "constants": {"FOREVER": "-2",
                      "DISMISS_COMMAND":
                          "null:Ljavax/microedition/lcdui/Command;"},
        "methods": [
            "public Alert(String)",
            "public Alert(String, String, Image, AlertType)",
            "public void setType(AlertType)", "public AlertType getType()",
            "public void setString(String)", "public String getString()",
            "public void setImage(Image)", "public Image getImage()",
            "public void setTimeout(int)", "public int getTimeout()",
            "public void setIndicator(Gauge)",
            "public static void setDefaultTimeout(int)",
            "public static int getDefaultTimeout()",
        ],
    },
    "javax/microedition/lcdui/Display": {
        "methods": [
            "public static Display getDisplay(MIDlet)",
            "public void setCurrent(Displayable)",
            "public void setCurrent(Alert, Displayable)",
            "public void setCurrentItem(Item)",
            "public Displayable getCurrent()",
            "public void callSerially(Runnable)",
            "public boolean isColor()",
            "public int numColors()", "public int numAlphaLevels()",
            "public boolean flashBacklight(int)",
            "public boolean vibrate(int)",
            "public int getBestImageWidth(int)", "public int getBestImageHeight(int)",
        ],
    },
    "javax/microedition/lcdui/Item": {
        "constants": {"LAYOUT_DEFAULT": "0", "LAYOUT_LEFT": "1",
                      "LAYOUT_RIGHT": "2", "LAYOUT_CENTER": "3",
                      "LAYOUT_TOP": "16", "LAYOUT_BOTTOM": "32",
                      "LAYOUT_VCENTER": "48", "LAYOUT_NEWLINE_BEFORE": "256",
                      "LAYOUT_NEWLINE_AFTER": "512",
                      "LAYOUT_SHRINK": "1024", "LAYOUT_VSHRINK": "4096",
                      "LAYOUT_EXPAND": "2048", "LAYOUT_VEXPAND": "8192"},
        "methods": [
            "public String getLabel()", "public void setLabel(String)",
            "public int getLayout()", "public void setLayout(int)",
            "public void addCommand(Command)", "public void removeCommand(Command)",
            "public void setItemCommandListener(ItemCommandListener)",
            "public void setPreferredSize(int, int)",
            "public int getMinimumWidth()", "public int getMinimumHeight()",
            "public int getPreferredWidth()", "public int getPreferredHeight()",
            "public void notifyStateChanged()",
            "public void setDefaultCommand(Command)",
        ],
    },
    "javax/microedition/lcdui/StringItem": {
        "extends": "Item",
        "methods": ["public StringItem(String, String)",
                    "public String getText()", "public void setText(String)",
                    "public Font getFont()", "public void setFont(Font)"],
    },
    "javax/microedition/lcdui/ImageItem": {
        "extends": "Item",
        "constants": {"LAYOUT_DEFAULT": "0", "LAYOUT_LEFT": "1",
                      "LAYOUT_RIGHT": "2", "LAYOUT_CENTER": "3",
                      "LAYOUT_NEWLINE_BEFORE": "256",
                      "LAYOUT_NEWLINE_AFTER": "512"},
        "methods": ["public ImageItem(String, Image, int, String)",
                    "public Image getImage()", "public void setImage(Image)",
                    "public String getAltText()", "public void setAltText(String)"],
    },
    "javax/microedition/lcdui/Gauge": {
        "extends": "Item",
        "constants": {"INDEFINITE": "-1", "CONTINUOUS_IDLE": "0",
                      "INCREMENTAL_IDLE": "1", "CONTINUOUS_RUNNING": "2",
                      "INCREMENTAL_UPDATING": "3"},
        "methods": ["public Gauge(String, boolean, int, int)",
                    "public int getValue()", "public void setValue(int)",
                    "public int getMaxValue()", "public void setMaxValue(int)",
                    "public boolean isInteractive()"],
    },
    "javax/microedition/lcdui/Choice": {
        "interface": True,
        "constants": {"EXCLUSIVE": "1", "MULTIPLE": "2", "IMPLICIT": "3",
                      "TEXT_WRAP_DEFAULT": "0", "TEXT_WRAP_ON": "1",
                      "TEXT_WRAP_OFF": "2"},
        "methods": [
            "int size()", "String getString(int)", "Image getImage(int)",
            "void append(String, Image)", "void insert(int, String, Image)",
            "void delete(int)", "void deleteAll()",
            "void set(int, String, Image)", "boolean isSelected(int)",
            "int getSelectedIndex()", "int getSelectedFlags(boolean[])",
            "void setSelectedIndex(int, boolean)", "void setSelectedFlags(boolean[])",
            "void setFitPolicy(int)", "int getFitPolicy()", "void setFont(int, Font)",
            "Font getFont(int)",
        ],
    },
    "javax/microedition/lcdui/ChoiceGroup": {
        "extends": "Item",
        "methods": [
            "public ChoiceGroup(String, int)",
            "public ChoiceGroup(String, int, String[], Image[])",
            "public int size()", "public String getString(int)",
            "public Image getImage(int)", "public void append(String, Image)",
            "public void insert(int, String, Image)", "public void delete(int)",
            "public void deleteAll()", "public void set(int, String, Image)",
            "public boolean isSelected(int)", "public int getSelectedIndex()",
            "public int getSelectedFlags(boolean[])",
            "public void setSelectedIndex(int, boolean)",
            "public void setSelectedFlags(boolean[])",
            "public void setFitPolicy(int)", "public int getFitPolicy()",
            "public void setFont(int, Font)", "public Font getFont(int)",
        ],
    },
    "javax/microedition/lcdui/TextField": {
        "extends": "Item",
        "constants": {"ANY": "0", "EMAILADDR": "1", "NUMERIC": "2",
                      "PHONENUMBER": "3", "URL": "4", "DECIMAL": "5",
                      "PASSWORD": "65536", "UNEDITABLE": "131072",
                      "SENSITIVE": "262144", "NON_PREDICTIVE": "524288",
                      "INITIAL_CAPS_WORD": "1048576",
                      "INITIAL_CAPS_SENTENCE": "2097152"},
        "methods": [
            "public TextField(String, String, int, int)",
            "public String getString()", "public void setString(String)",
            "public int getChars(char[])", "public void setChars(char[], int, int)",
            "public int size()", "public int getMaxSize()", "public void setMaxSize(int)",
            "public int getConstraints()", "public void setConstraints(int)",
            "public void insert(String, int)", "public void insert(char[], int, int, int)",
            "public void delete(int, int)",
            "public void setInitialInputMode(String)",
        ],
    },
    "javax/microedition/lcdui/DateField": {
        "extends": "Item",
        "constants": {"DATE": "1", "TIME": "2", "DATE_TIME": "3"},
        "methods": ["public DateField(String, int)",
                    "public DateField(String, int, java.util.TimeZone)",
                    "public java.util.Date getDate()",
                    "public void setDate(java.util.Date)",
                    "public int getInputMode()", "public void setInputMode(int)",
                    "public java.util.TimeZone getTimeZone()",
                    "public void setTimeZone(java.util.TimeZone)"],
    },
    "javax/microedition/lcdui/Spacer": {
        "extends": "Item",
        "methods": ["public Spacer(int, int)"],
    },
    "javax/microedition/lcdui/Screen": {
        "extends": "Displayable",
        "methods": ["public Ticker getTicker()", "public void setTicker(Ticker)",
                    "public String getTitle()", "public void setTitle(String)"],
    },
    "javax/microedition/lcdui/Form": {
        "extends": "Screen",
        "methods": [
            "public Form(String)", "public Form(String, Item[])",
            "public int append(Item)", "public int append(Image)",
            "public int append(String)",
            "public void insert(int, Item)", "public void delete(int)",
            "public void deleteAll()", "public void set(int, Item)",
            "public Item get(int)", "public int size()",
            "public void setItemStateListener(ItemStateListener)",
        ],
    },
    "javax/microedition/lcdui/List": {
        "extends": "Screen",
        # The three selection-mode constants.  Real MIDP has them, and a game
        # that writes List.IMPLICIT does not compile without them - the same
        # class of gap as the dropped throws clause and the dropped interface
        # parent: the stub has to be faithful or it rejects working code.
        # The REAL MIDP values.  These were 1/2/3 in the wrong order, and it
        # mattered: a `public static final int` is INLINED by javac at every use
        # site, so a MIDlet compiled against the stub passed the stub's value
        # while the runtime compared against its own.  List.IMPLICIT read as 1
        # (EXCLUSIVE) in the bytecode and 3 in the runtime, so every MIDlet
        # asking for an implicit list got an exclusive one.
        #
        # Any constant in this file is a promise about what the runtime will
        # contain; the two must agree or the stub is worse than no stub.
        "constants": {"EXCLUSIVE": "1", "MULTIPLE": "2", "IMPLICIT": "3"},
        "methods": [
            "public List(String, int)",
            "public List(String, int, String[], Image[])",
            "public int append(String, Image)", "public void insert(int, String, Image)",
            "public void delete(int)", "public void deleteAll()",
            "public void set(int, String, Image)", "public String getString(int)",
            "public Image getImage(int)", "public int size()",
            "public boolean isSelected(int)", "public int getSelectedIndex()",
            "public int getSelectedFlags(boolean[])",
            "public void setSelectedIndex(int, boolean)",
            "public void setSelectedFlags(boolean[])",
            "public void setFitPolicy(int)", "public int getFitPolicy()",
            "public void setFont(int, Font)", "public Font getFont(int)",
            "public void setSelectCommand(Command)",
        ],
    },
    "javax/microedition/lcdui/TextBox": {
        "extends": "Screen",
        "methods": [
            "public TextBox(String, String, int, int)",
            "public String getString()", "public void setString(String)",
            "public int getChars(char[])", "public void setChars(char[], int, int)",
            "public int size()", "public int getMaxSize()", "public void setMaxSize(int)",
            "public int getConstraints()", "public void setConstraints(int)",
            "public void insert(String, int)", "public void delete(int, int)",
            "public void setInitialInputMode(String)",
        ],
    },
    "javax/microedition/lcdui/game/Layer": {
        "abstract": True,
        "methods": [
            "protected Layer()",
            "public int getX()", "public int getY()",
            "public int getWidth()", "public int getHeight()",
            "public void setPosition(int, int)", "public void move(int, int)",
            "public final boolean isVisible()", "public final void setVisible(boolean)",
            "public abstract void paint(Graphics)",
        ],
    },
    "javax/microedition/lcdui/game/Sprite": {
        "extends": "Layer",
        "methods": [
            "public Sprite(Image)",
            "public Sprite(Image, int, int)",
            "public Sprite(Sprite)",
            "public void setImage(Image, int, int)",
            "public void setImage(Image)",
            "public Image getImage()",
            "public void setFrame(int)", "public int getFrame()",
            "public int getRawFrameCount()",
            "public void setFrameSequence(int[])", "public int getFrameSequenceLength()",
            "public int nextFrame()", "public int prevFrame()",
            "public int getFrameSequenceIndex()",
            "public void setTransform(int)", "public int getTransform()",
            "public void defineReferencePixel(int, int)",
            "public void setRefPixelPosition(int, int)",
            "public int getRefPixelX()", "public int getRefPixelY()",
            "public void setPosition(int, int)", "public void move(int, int)",
            "public final void paint(Graphics)",
            # The 2-argument forms are what MIDP actually documents and what
            # games call; only the Image form takes x, y and pixelLevel.
            # Found building FlappyPlaneJM, which calls collidesWith(s, true).
            "public final boolean collidesWith(Image, int, int, boolean)",
            "public final boolean collidesWith(Sprite, boolean)",
            "public final boolean collidesWith(TiledLayer, boolean)",
            "public final boolean collidesWith(Layer, boolean)",
            "public final boolean collidesWith(Sprite, boolean, boolean)",
            "public final boolean collidesWith(TiledLayer, boolean, boolean)",
            "public final boolean collidesWith(Layer, boolean, boolean)",
            "public void defineCollisionRectangle(int, int, int, int)",
            "public static final int TRANS_NONE",
            "public static final int TRANS_ROT90",
            "public static final int TRANS_ROT180",
            "public static final int TRANS_ROT270",
            "public static final int TRANS_MIRROR",
            "public static final int TRANS_MIRROR_ROT90",
            "public static final int TRANS_MIRROR_ROT180",
            "public static final int TRANS_MIRROR_ROT270",
        ],
    },
    "javax/microedition/lcdui/game/TiledLayer": {
        "extends": "Layer",
        "methods": [
            "public TiledLayer(int, int, Image, int, int)",
            "public void setStaticTileSet(Image, int, int)",
            "public void setCell(int, int, int)", "public int getCell(int, int)",
            "public void setAnimatedTile(int, int)", "public int getAnimatedTile(int)",
            "public int createAnimatedTile(int)",
            "public void fillCells(int, int, int, int, int)",
            "public void fillCells(int, int, int, int)",
            "public final int getCellWidth()", "public final int getCellHeight()",
            "public final int getColumns()", "public final int getRows()",
            "public final void paint(Graphics)",
        ],
    },
    "javax/microedition/lcdui/game/LayerManager": {
        "methods": [
            "public LayerManager()",
            "public void append(Layer)", "public void insert(Layer, int)",
            "public void remove(Layer)", "public Layer getLayerAt(int)",
            "public int getSize()",
            "public void setViewWindow(int, int, int, int)",
            "public int getViewX()", "public int getViewY()",
            "public void paint(Graphics, int, int)",
        ],
    },
    "javax/microedition/lcdui/game/GameCanvas": {
        "extends": "Canvas",
        "methods": [
            "protected GameCanvas()",
            "protected GameCanvas(boolean)",
            "public Graphics getGraphics()",
            "protected void flushGraphics()",
            "protected void flushGraphics(int, int, int, int)",
            "public void setFullScreenMode(boolean)",
            "public boolean isFullScreenMode()",
            "public int getKeyStates()",
            "protected void paint(Graphics)",
            "public static final int UP_PRESSED",
            "public static final int DOWN_PRESSED",
            "public static final int LEFT_PRESSED",
            "public static final int RIGHT_PRESSED",
            "public static final int FIRE_PRESSED",
            "public static final int GAME_A_PRESSED",
            "public static final int GAME_B_PRESSED",
            "public static final int GAME_C_PRESSED",
            "public static final int GAME_D_PRESSED",
        ],
    },
    "javax/microedition/rms/RecordStore": {
        # The throws clauses are not decoration: a game that catches
        # RecordStoreFullException - which is what every game that saves a high
        # score does - does not compile against a stub that omits it, because
        # javac rejects a catch for an exception that cannot be thrown.  Found
        # by building a real GPL game (tools/make_bubblet_jar.sh).
        "methods": [
            "public static RecordStore openRecordStore(String, boolean) throws javax.microedition.rms.RecordStoreException, javax.microedition.rms.RecordStoreFullException, javax.microedition.rms.RecordStoreNotFoundException",
            "public static RecordStore openRecordStore(String, boolean, boolean) throws javax.microedition.rms.RecordStoreException, javax.microedition.rms.RecordStoreFullException, javax.microedition.rms.RecordStoreNotFoundException",
            "public static void deleteRecordStore(String) throws javax.microedition.rms.RecordStoreException, javax.microedition.rms.RecordStoreNotFoundException",
            "public static String[] listRecordStores() throws javax.microedition.rms.RecordStoreException",
            "public String getName() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int getNumRecords() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int getSize() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int getSizeAvailable() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int getRecordSize(int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public int getNextRecordID() throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public long getLastModified() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int getVersion() throws javax.microedition.rms.RecordStoreNotOpenException",
            "public int addRecord(byte[], int, int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreFullException, javax.microedition.rms.RecordStoreException",
            "public int addRecord(byte[], int, int, int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreFullException, javax.microedition.rms.RecordStoreException",
            "public byte[] getRecord(int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public int getRecord(int, byte[], int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public void setRecord(int, byte[], int, int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreFullException, javax.microedition.rms.RecordStoreException",
            "public void deleteRecord(int) throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public void closeRecordStore() throws javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "public void addRecordListener(javax.microedition.rms.RecordListener) throws javax.microedition.rms.RecordStoreNotOpenException",
            "public void removeRecordListener(javax.microedition.rms.RecordListener) throws javax.microedition.rms.RecordStoreNotOpenException",
            "public javax.microedition.rms.RecordEnumeration enumerateRecords(javax.microedition.rms.RecordFilter, javax.microedition.rms.RecordComparator, boolean) throws javax.microedition.rms.RecordStoreNotOpenException"
        ],
    },
    # MIDP RMS enumeration.  A game that keeps a high-score table sorts and
    # filters it through these three, and 五子棋 died on the missing
    # enumerateRecords() the first time it tried to read its save file.
    "javax/microedition/rms/RecordFilter": {
        "interface": True,
        "methods": ["boolean matches(byte[])"],
    },
    "javax/microedition/rms/RecordComparator": {
        "interface": True,
        "constants": {"EQUIVALENT": "0", "PRECEDES": "-1", "FOLLOWS": "1"},
        "methods": ["int compare(byte[], byte[])"],
    },
    "javax/microedition/rms/RecordEnumeration": {
        "interface": True,
        "methods": [
            "int numRecords()",
            "byte[] nextRecord() throws javax.microedition.rms.InvalidRecordIDException, javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "int nextRecordId() throws javax.microedition.rms.InvalidRecordIDException, javax.microedition.rms.RecordStoreNotOpenException",
            "byte[] previousRecord() throws javax.microedition.rms.InvalidRecordIDException, javax.microedition.rms.RecordStoreNotOpenException, javax.microedition.rms.RecordStoreException",
            "int previousRecordId() throws javax.microedition.rms.InvalidRecordIDException, javax.microedition.rms.RecordStoreNotOpenException",
            "boolean hasNextElement()",
            "boolean hasPreviousElement()",
            "void reset()",
            "void rebuild() throws javax.microedition.rms.RecordStoreNotOpenException",
            "void destroy()",
            "boolean isKeptUpdated()",
            "void keepUpdated(boolean)",
        ],
    },
    "javax/microedition/rms/RecordListener": {
        "interface": True,
        "methods": ["void recordAdded(RecordStore, int)",
                    "void recordChanged(RecordStore, int)",
                    "void recordDeleted(RecordStore, int)"],
    },
    "javax/microedition/rms/RecordStoreException": {
        "extends": "Exception",
        "methods": ["public RecordStoreException()",
                    "public RecordStoreException(String)"],
    },
    "javax/microedition/rms/RecordStoreNotFoundException": {
        "extends": "RecordStoreException",
        "methods": ["public RecordStoreNotFoundException()",
                    "public RecordStoreNotFoundException(String)"],
    },
    "javax/microedition/rms/RecordStoreNotOpenException": {
        "extends": "RecordStoreException",
        "methods": ["public RecordStoreNotOpenException()",
                    "public RecordStoreNotOpenException(String)"],
    },
    "javax/microedition/rms/RecordStoreFullException": {
        "extends": "RecordStoreException",
        "methods": ["public RecordStoreFullException()",
                    "public RecordStoreFullException(String)"],
    },
    "javax/microedition/rms/InvalidRecordIDException": {
        "extends": "RecordStoreException",
        "methods": ["public InvalidRecordIDException()",
                    "public InvalidRecordIDException(String)"],
    },
    # java.io.Reader/Writer/InputStreamReader/OutputStreamWriter are NOT stubbed
    # here, and cannot be: javac refuses to compile classes into the java.io
    # package because it belongs to the java.base module ("package exists in
    # another module").  They come from the JDK, which is correct - all four are
    # in CLDC 1.1 - and this is exactly why tools/check_cldc_api.py audits the
    # compiled OUTPUT rather than trusting the classpath.
    "javax/microedition/io/Connector": {
        "constants": {"READ": "1", "WRITE": "2", "READ_WRITE": "3"},
        "methods": [
            "public static javax.microedition.io.Connection open(String)",
            "public static javax.microedition.io.Connection open(String, int)",
            "public static javax.microedition.io.Connection open(String, int, boolean)",
            "public static java.io.DataInputStream openDataInputStream(String)",
            "public static java.io.DataOutputStream openDataOutputStream(String)",
            "public static java.io.InputStream openInputStream(String)",
            "public static java.io.OutputStream openOutputStream(String)",
        ],
    },
    "javax/microedition/io/Connection": {
        "interface": True, "methods": ["void close()"],
    },
    "javax/microedition/io/InputConnection": {
        "interface": True, "methods": ["java.io.DataInputStream openDataInputStream()",
                                       "java.io.InputStream openInputStream()"],
    },
    "javax/microedition/io/OutputConnection": {
        "interface": True, "methods": ["java.io.DataOutputStream openDataOutputStream()",
                                       "java.io.OutputStream openOutputStream()"],
    },
    # MIDP 2.0 makes HttpConnection mandatory.  The runtime implements it on
    # top of the port's HTTP hook (src/midp/nj_lib_http.c); the fixtures that
    # exercise it are built against these stubs.
    # StreamConnection really extends InputConnection and OutputConnection;
    # the stub generator gives an interface one parent, so the four stream
    # methods are declared here, exactly as the runtime declares the union on
    # the classes it hands out.
    "javax/microedition/io/StreamConnection": {
        "interface": True, "extends": "javax.microedition.io.Connection",
        "methods": [
            "java.io.InputStream openInputStream()",
            "java.io.DataInputStream openDataInputStream()",
            "java.io.OutputStream openOutputStream()",
            "java.io.DataOutputStream openDataOutputStream()",
        ],
    },
    "javax/microedition/io/ContentConnection": {
        "interface": True, "extends": "javax.microedition.io.StreamConnection",
        "methods": ["java.lang.String getType()", "java.lang.String getEncoding()",
                    "long getLength()"],
    },
    "javax/microedition/io/SocketConnection": {
        "interface": True, "extends": "javax.microedition.io.StreamConnection",
        "constants": {"DELAY": "byte:0", "LINGER": "byte:1", "KEEPALIVE": "byte:2",
                      "RCVBUF": "byte:3", "SNDBUF": "byte:4"},
        "methods": [
            "java.io.InputStream openInputStream()",
            "java.io.OutputStream openOutputStream()",
            "java.lang.String getAddress()", "int getPort()",
            "java.lang.String getLocalAddress()", "int getLocalPort()",
            "int getSocketOption(byte)", "void setSocketOption(byte, int)",
        ],
    },
    "javax/microedition/io/HttpConnection": {
        "interface": True, "extends": "javax.microedition.io.ContentConnection",
        "constants": {"GET": '"GET"', "POST": '"POST"', "HEAD": '"HEAD"'},
        "methods": [
            "java.lang.String getURL()", "java.lang.String getProtocol()",
            "java.lang.String getHost()", "int getPort()",
            "java.lang.String getFile()", "java.lang.String getQuery()",
            "java.lang.String getRef()",
            "void setRequestMethod(java.lang.String)",
            "java.lang.String getRequestMethod()",
            "void setRequestProperty(java.lang.String, java.lang.String)",
            "java.lang.String getRequestProperty(java.lang.String)",
            "int getResponseCode()", "java.lang.String getResponseMessage()",
            "java.lang.String getHeaderField(java.lang.String)",
            "java.lang.String getHeaderField(int)",
            "java.lang.String getHeaderFieldKey(int)",
            "long getDate()", "long getExpiration()", "long getLastModified()",
            "java.io.InputStream openInputStream()",
            "java.io.DataInputStream openDataInputStream()",
            "java.io.OutputStream openOutputStream()",
            "java.io.DataOutputStream openDataOutputStream()",
        ],
    },
    # JSR 75 connection security.  https:// runs over the same port HTTP hook
    # as http://; these declarations are what lets a title name the types (and
    # ask `instanceof HttpsConnection`) without a linkage error.  The stub has
    # no throws clause on purpose - a fixture only needs the type to compile.
    "javax/microedition/io/HttpsConnection": {
        "interface": True, "extends": "javax.microedition.io.HttpConnection",
        "methods": ["javax.microedition.io.SecurityInfo getSecurityInfo() throws java.io.IOException"],
    },
    "javax/microedition/io/SecureConnection": {
        "interface": True, "extends": "javax.microedition.io.SocketConnection",
        "methods": ["javax.microedition.io.SecurityInfo getSecurityInfo() throws java.io.IOException"],
    },
    "javax/microedition/io/SecurityInfo": {
        "interface": True,
        "methods": [
            "java.lang.String getProtocolName()",
            "java.lang.String getProtocolVersion()",
            "java.lang.String getCipherSuite()",
            "javax.microedition.pki.Certificate getServerCertificate()",
        ],
    },
    "javax/microedition/pki/Certificate": {
        "interface": True,
        "methods": [
            "java.lang.String getSubject()",
            "java.lang.String getIssuer()",
            "java.lang.String getSerialNumber()",
            "java.lang.String getSigAlgName()",
            "java.lang.String getVersion()",
        ],
    },
    # JSR 75's PIM half.  The runtime keeps the contact list empty (there is no
    # contact store to configure), so the API shape is what a fixture compiles
    # against; openPIMList on a type without a store raises PIMException.
    "javax/microedition/pim/PIMException": {"extends": "java.lang.Exception"},
    "javax/microedition/pim/UnsupportedFieldException": {
        "extends": "java.lang.RuntimeException",
    },
    "javax/microedition/pim/PIM": {
        "constants": {"CONTACT_LIST": "1", "EVENT_LIST": "2", "TODO_LIST": "3",
                      "READ_ONLY": "1", "WRITE_ONLY": "2", "READ_WRITE": "3"},
        "methods": [
            "public static javax.microedition.pim.PIM getInstance()",
            "public javax.microedition.pim.PIMList openPIMList(int, int) throws javax.microedition.pim.PIMException",
            "public java.lang.String[] listPIMLists(int)",
        ],
    },
    "javax/microedition/pim/PIMList": {
        "interface": True,
        "methods": [
            "void close() throws javax.microedition.pim.PIMException",
            "java.lang.String getName()",
            "java.util.Enumeration items() throws javax.microedition.pim.PIMException",
            "boolean isSupportedField(int)",
            "java.lang.String getFieldLabel(int)",
        ],
    },
    "javax/microedition/pim/ContactList": {
        "interface": True,
        "extends": "javax.microedition.pim.PIMList",
        "methods": [
            "void close() throws javax.microedition.pim.PIMException",
            "java.lang.String getName()",
            "java.util.Enumeration items() throws javax.microedition.pim.PIMException",
            "boolean isSupportedField(int)",
            "java.lang.String getFieldLabel(int)",
        ],
    },
    "javax/microedition/pim/PIMItem": {
        "interface": True,
        "methods": ["javax.microedition.pim.PIMList getPIMList()"],
    },
    "javax/microedition/pim/Contact": {
        "interface": True,
        "extends": "javax.microedition.pim.PIMItem",
        "methods": ["javax.microedition.pim.PIMList getPIMList()",
                    "int countValues(int)", "java.lang.String getString(int, int)"],
    },
    # Samsung's short-message helper, used by three corpus titles for a
    # billing/share message.  This runtime has no SMS transport, so send()
    # throws the IOException the SDK declares and isSupported() is false.
    "com/samsung/util/SM": {
        "methods": ["public void setData(java.lang.String)",
                    "public java.lang.String getData()",
                    "public void setDestAddress(java.lang.String)",
                    "public java.lang.String getDestAddress()"],
    },
    "com/samsung/util/SMS": {
        "methods": [
            "public static boolean isSupported()",
            "public static void send(com.samsung.util.SM) throws java.io.IOException",
        ],
    },
    "javax/microedition/media/Player": {
        "interface": True,
        "constants": {"CLOSED": "0", "UNREALIZED": "100", "REALIZED": "200",
                      "PREFETCHED": "300", "STARTED": "400", "TIME_UNKNOWN": "-1"},
        "methods": [
            "void realize()", "void prefetch()", "void start()", "void stop()",
            "void deallocate()", "void close()", "void setLoopCount(int)",
            "void addPlayerListener(javax.microedition.media.PlayerListener)",
            "void removePlayerListener(javax.microedition.media.PlayerListener)",
            "int getState()", "long getDuration()", "long getMediaTime()",
            "long setMediaTime(long)",
            "javax.microedition.media.Control getControl(String)",
            "javax.microedition.media.Control[] getControls()",
        ],
    },
    "javax/microedition/media/Manager": {
        "constants": {"TONE_DEVICE_LOCATOR": '"device://tone"',
                      "TONE_STOP": "1", "TONE_BLOCKING": "2",
                      "TONE_CONSTANT_DURATION": "4"},
        "methods": [
            "public static javax.microedition.media.Player createPlayer(java.io.InputStream, String)",
            "public static javax.microedition.media.Player createPlayer(String)",
            "public static String[] getSupportedContentTypes(String)",
            "public static String[] getSupportedProtocols(String)",
            "public static void playTone(int, int, int)",
        ],
    },
    "javax/microedition/media/Control": {
        "interface": True,
        "methods": ["javax.microedition.media.Control getControl(String)"],
    },
    # Controllable lives in javax.microedition.media (not .control) and is how
    # a game reaches a control without knowing the concrete type.
    "javax/microedition/media/Controllable": {
        "interface": True,
        "methods": ["javax.microedition.media.Control getControl(String)",
                    "javax.microedition.media.Control[] getControls()"],
    },
    "javax/microedition/media/control/RateControl": {
        "interface": True,
        "methods": ["int setRate(int)", "int getRate()"],
    },
    "javax/microedition/media/control/TempoControl": {
        "interface": True,
        "extends": "javax.microedition.media.control.RateControl",
        "methods": ["int setTempo(int)", "int getTempo()"],
    },
    "javax/microedition/media/control/ToneControl": {
        "interface": True,
        "constants": {"VERSION": "byte:-2", "TEMPO": "byte:-3",
                      "RESOLUTION": "byte:-4", "BLOCK_START": "byte:-5",
                      "BLOCK_END": "byte:-6", "PLAY_BLOCK": "byte:-7",
                      "SET_VOLUME": "byte:-8", "REPEAT": "byte:-9",
                      "SILENCE": "byte:-1", "C4": "byte:60"},
        "methods": ["void setToneSequence(byte[])",
                    "byte[] getToneSequence()",
                    "void setSequence(byte[])"],
    },
    "javax/microedition/media/control/VolumeControl": {
        "interface": True,
        # MMAPI declares setLevel as returning int (the level actually set),
        # so a stub saying void makes every caller compile to setLevel(I)V and
        # the runtime - which declares setLevel(I)I - answers NoSuchMethodError.
        "methods": ["int setLevel(int)", "int getLevel()",
                    "void setMute(boolean)", "boolean isMuted()"],
    },
    "javax/microedition/media/control/StopTimeControl": {
        "interface": True,
        "extends": "javax.microedition.media.Control",
        "constants": {"RESET": "long:0x7fffffffffffffffL"},
        "methods": ["long getStopTime()", "void setStopTime(long)"],
    },
    # VideoControl: the runtime renders into the MIDlet's own Canvas
    # (USE_DIRECT_VIDEO); USE_GUI_PRIMITIVE is refused because there is no
    # host GUI toolkit to hand back a component.  The stub carries the
    # reference signatures so a fixture compiles to the same descriptors the
    # runtime registers.
    "javax/microedition/media/control/VideoControl": {
        "interface": True,
        "extends": "javax.microedition.media.Control",
        "constants": {"USE_GUI_PRIMITIVE": "0", "USE_DIRECT_VIDEO": "1"},
        "methods": ["java.lang.Object initDisplayMode(int, java.lang.Object)",
                    "void setDisplayLocation(int, int)",
                    "void setVisible(boolean)",
                    "int getDisplayWidth()", "int getDisplayHeight()",
                    "int getSourceWidth()", "int getSourceHeight()",
                    "int getDisplayX()", "int getDisplayY()"],
    },
    # MIDIControl is the one control that changes a song while it plays.  The
    # stub carries the reference signatures, and the runtime registers the
    # same names with the same descriptors (getProgram twice, because the
    # reference implementations disagree about whether it returns the program
    # or {bank, program}).
    "javax/microedition/media/control/MIDIControl": {
        "interface": True,
        "constants": {"CONTROL_CHANGE": "176", "NOTE_ON": "144"},
        "methods": ["void setChannelVolume(int, int)",
                    "int getChannelVolume(int)",
                    "void setProgram(int, int, int)",
                    "int[] getProgram(int)",
                    "int[] getBankList(boolean)",
                    "int[] getProgramList(int)",
                    "String getProgramName(int, int)",
                    "String getKeyName(int, int, int)",
                    "boolean isBankQuerySupported()",
                    "void shortMidiEvent(int, int, int)",
                    "int longMidiEvent(byte[], int, int)"],
    },
    "javax/microedition/media/MediaException": {
        "extends": "Exception",
        "methods": ["public MediaException()", "public MediaException(String)"],
    },
    # The Nokia full-screen Canvas: GameCanvas's predecessor, and what almost
    # every pre-MIDP2 Series 40 game extends.  Without it the whole superclass
    # chain breaks and every INHERITED method reports as missing, which reads
    # like twenty missing APIs instead of one.
    "com/nokia/mid/ui/FullCanvas": {
        "extends": "javax.microedition.lcdui.Canvas", "abstract": True,
        "constants": {"SOFT_KEY_LEFT": "-6", "SOFT_KEY_MIDDLE": "-7",
                      "SOFT_KEY_RIGHT": "-8", "SOFT_KEY1": "-6",
                      "SOFT_KEY2": "-7", "SOFT_KEY3": "-8",
                      "KEY_SOFTKEY1": "-6", "KEY_SOFTKEY2": "-7",
                      "KEY_SOFTKEY3": "-8"},
        "methods": ["protected FullCanvas()",
                    "protected FullCanvas(boolean)"],
    },
    # The Nokia drawing extensions.  DirectGraphics is a Graphics in disguise -
    # DirectUtils.getDirectGraphics() hands the same object back - and it is how
    # a title writes pixels itself: 74 of the collected titles call it, 73 call
    # DirectUtils, and the two are what a sprite engine uses when it wants to
    # touch the frame buffer directly.
    "com/nokia/mid/ui/DirectGraphics": {
        "interface": True,
        "constants": {"FLIP_HORIZONTAL": "0x2000", "FLIP_VERTICAL": "0x4000",
                      "ROTATE_90": "90", "ROTATE_180": "180",
                      "ROTATE_270": "270",
                      "TYPE_BYTE_1_GRAY": "1", "TYPE_BYTE_1_GRAY_VERTICAL": "-1",
                      "TYPE_BYTE_2_GRAY": "2", "TYPE_BYTE_4_GRAY": "4",
                      "TYPE_BYTE_8_GRAY": "8", "TYPE_BYTE_332_RGB": "332",
                      "TYPE_USHORT_4444_ARGB": "4444", "TYPE_USHORT_444_RGB": "444",
                      "TYPE_USHORT_555_RGB": "555", "TYPE_USHORT_565_RGB": "565",
                      "TYPE_INT_888_RGB": "888", "TYPE_INT_8888_ARGB": "8888",
                      "TYPE_USHORT_1555_ARGB": "1555"},
        "methods": [
            "void setARGBColor(int)",
            "int getNativePixelFormat()",
            "void drawImage(javax.microedition.lcdui.Image, int, int, int, int)",
            "void drawImage(int[], int, int, int, int)",
            "void drawTriangle(int, int, int, int, int, int, int)",
            "void fillTriangle(int, int, int, int, int, int, int)",
            "void drawPolygon(int[], int, int[], int, int, int)",
            "void fillPolygon(int[], int, int[], int, int, int)",
            "void drawPixels(short[], boolean, int, int, int, int, int, int, int, int)",
            "void drawPixels(int[], boolean, int, int, int, int, int, int, int, int)",
            "void drawPixels(byte[], byte[], int, int, int, int, int, int, int, int)",
            "void getPixels(short[], int, int, int, int, int, int, int)",
            "void getPixels(int[], int, int, int, int, int, int, int)",
            "void getPixels(byte[], byte[], int, int, int, int, int, int, int)",
            "int getAlphaComponent()",
        ],
    },
    "com/nokia/mid/ui/DirectUtils": {
        "methods": [
            "public static javax.microedition.lcdui.Image createImage(int, int)",
            "public static javax.microedition.lcdui.Image createImage(int, int, int)",
            "public static javax.microedition.lcdui.Image createImage(byte[], int, int)",
            "public static com.nokia.mid.ui.DirectGraphics getDirectGraphics(javax.microedition.lcdui.Graphics)",
        ],
    },
    # The side effects: vibration, the notification lights, the backlight.  Ten
    # titles call DeviceControl, and on a device every call is a side effect
    # with nothing to observe afterwards - which is exactly why a stub is
    # enough to compile against.
    "com/nokia/mid/ui/DeviceControl": {
        "methods": [
            "public static void setLights(int, int)",
            "public static void setLights(int, int, int)",
            "public static void flashLights(long)",
            "public static void flashLights(int)",
            "public static void vibrate(int)",
            "public static void startVibra(int, long)",
            "public static void stopVibra()",
            "public static void setScreenState(boolean)",
        ],
    },
    # The Nokia sound API: the Series 40 way to play a tone or a WAV before
    # MIDP 2.0's Manager existed.  Fourteen titles call it.
    "com/nokia/mid/sound/SoundListener": {
        "interface": True,
        "methods": ["void soundStateChanged(com.nokia.mid.sound.Sound, int)"],
    },
    "com/nokia/mid/sound/Sound": {
        # These four are javap -constants values from Nokia's own class library
        # (5100 SDK lib/classes.zip), not guesses: SOUND_PLAYING 0, STOPPED 1,
        # UNINITIALIZED 3.  A MIDlet compiled against these stubs inlines them,
        # so they have to agree with the runtime's table.
        "constants": {"FORMAT_TONE": "1", "FORMAT_WAV": "5",
                      "SOUND_PLAYING": "0", "SOUND_STOPPED": "1",
                      "SOUND_UNINITIALIZED": "3", "SUCCESSFUL_OPERATION": "15",
                      "FAIL_OPERATION": "16", "DEFAULT_VOLUME": "-1",
                      "TONE_VOLUME_NOT_GIVEN": "255", "FREQUENCY_LOW": "0",
                      "FREQUENCY_HIGH": "7692", "MAX_DURATION": "2000",
                      "RET_BAD_PHONE_STATE": "0", "RET_BAD_STATE": "1",
                      "RET_BAD_SEQUENCE": "2", "RET_PLAY_FAIL": "3",
                      "RET_OK": "4", "RET_NOT_READY": "5",
                      "RET_OUT_OF_MEMORY": "6", "RET_COULD_NOT_SEND": "7",
                      "TYPE_BUZZER": "8", "TYPE_TONE": "9", "TYPE_ALERT": "10",
                      "ALERT_ALARM": "0", "ALERT_CONFIRMATION": "1",
                      "ALERT_ERROR": "2", "ALERT_INFO": "3",
                      "ALERT_WARNING": "4"},
        "methods": [
            "public Sound(int, long)",
            "public Sound(byte[], int)",
            "public void init(int, long)",
            "public void init(byte[], int)",
            "public void play(int)",
            "public void stop()",
            "public void resume()",
            "public void release()",
            "public void setGain(int)",
            "public int getGain()",
            "public int getState()",
            "public void setSoundListener(com.nokia.mid.sound.SoundListener)",
            "public static int getConcurrentSoundCount(int)",
            "public static int[] getSupportedFormats()",
        ],
    },
    # The Nokia multipoint-touch extension.  One listener interface with two
    # callbacks: a device either has a multitouch panel or it does not, and a
    # Canvas that implements this and never receives a callback behaves exactly
    # like one on a single-touch phone.
    "com/nokia/mid/ui/multipointtouch/MultipointTouchListener": {
        "interface": True,
        # ONE method taking the array of active pointer ids - not three
        # pointer callback methods, which is what a first guess here produced
        # and which made a MIDlet that implements the interface fail to compile
        # for not overriding methods the real one does not have.
        "methods": ["void pointersChanged(int[])"],
    },
    "com/nokia/mid/ui/multipointtouch/MultipointTouch": {
        # The singleton API current Nokia SDKs document (getInstance() plus an
        # instance listener that receives the changed pointer ids) and the older
        # static setters.  Both are stubbed because MIDlets in the wild use
        # either, and the runtime implements both forms.
        "constants": {"POINTER_PRESSED": "0", "POINTER_DRAGGED": "1",
                      "POINTER_RELEASED": "2"},
        "methods": ["public static com.nokia.mid.ui.multipointtouch.MultipointTouch getInstance()",
                    "public void addMultipointTouchListener(com.nokia.mid.ui.multipointtouch.MultipointTouchListener)",
                    "public void removeMultipointTouchListener(com.nokia.mid.ui.multipointtouch.MultipointTouchListener)",
                    "public int getState(int)",
                    "public int getX(int)",
                    "public int getY(int)",
                    "public static void setMultipointTouchListener(com.nokia.mid.ui.multipointtouch.MultipointTouchListener)",
                    "public static void setMultipointTouchListener(com.nokia.mid.ui.multipointtouch.MultipointTouchListener, int)"],
    },
    # The Nokia Series 40 file picker.  A UI service rather than an API the
    # runtime can satisfy: it opens a device dialog over the MIDlet.  Stubbed so
    # code that calls it compiles, and the runtime REFUSES it by name rather
    # than returning an empty selection that looks like an empty directory.
    "com/nokia/mid/ui/FileSelect": {
        "constants": {"FILE_SYSTEM_PHONE": "1", "FILE_SYSTEM_MMC": "2",
                      "FILE_SYSTEM_ALL": "3",
                      "MEDIA_TYPE_IMAGE": "1", "MEDIA_TYPE_VIDEO": "2",
                      "MEDIA_TYPE_AUDIO": "4", "MEDIA_TYPE_APPLICATION": "8",
                      "MEDIA_TYPE_ALL": "16"},
        # launch returns FileSelectDetail[], and FileSelectDetail exposes its
        # data as PUBLIC FIELDS (the caller writes `selected[0].url`), which is
        # read from the usage rather than guessed.
        "methods": ["public static com.nokia.mid.ui.FileSelectDetail[] launch(int, int, boolean)"],
    },
    "com/nokia/mid/ui/FileSelectDetail": {
        "methods": ["public FileSelectDetail()"],
        "fields": [["url", "Ljava/lang/String;"],
                   ["name", "Ljava/lang/String;"],
                   ["mimeType", "Ljava/lang/String;"],
                   ["size", "J"]],
    },
    "com/nokia/mid/ui/VirtualKeyboard": {
        "methods": ["public static void hideOpenKeypadCommand(boolean)",
                    "public static void showOpenKeypadCommand(boolean)",
                    "public static void setVisibility(boolean)"],
    },
    "javax/microedition/content/ContentException": {
        "extends": "Exception",
        "methods": ["ContentException()", "ContentException(String)"],
    },
    "javax/microedition/content/Invocation": {
        "methods": ["public Invocation(String, String, String)",
                    "public void setAction(String)", "public String getAction()",
                    "public void setArgs(String[])", "public String[] getArgs()",
                    "public void setResponseRequired(boolean)",
                    "public boolean getResponseRequired()"],
    },
    "javax/microedition/content/Registry": {
        "methods": ["public static javax.microedition.content.Registry getRegistry(String)",
                    "public void invoke(javax.microedition.content.Invocation)"],
    },
    # JSR 75.  FileConnection is an INTERFACE in MIDP and the runtime supplies
    # a builtin class of the same name, which works because invokeinterface
    # resolves on the receiver's class - the same arrangement as Player.
    "javax/microedition/io/file/ConnectionClosedException": {
        "extends": "java.io.IOException",
        "methods": ["public ConnectionClosedException()",
                    "public ConnectionClosedException(String)"],
    },
    "javax/microedition/io/file/IllegalModeException": {
        "extends": "RuntimeException",
        "methods": ["public IllegalModeException()",
                    "public IllegalModeException(String)"],
    },
    "javax/microedition/io/file/FileSystemListener": {
        "interface": True,
        "methods": ["void rootChanged(int, String)"],
    },
    "javax/microedition/io/file/FileSystemRegistry": {
        "methods": [
            "public static boolean addFileSystemListener(javax.microedition.io.file.FileSystemListener)",
            "public static boolean removeFileSystemListener(javax.microedition.io.file.FileSystemListener)",
            "public static java.util.Enumeration listRoots()",
        ],
    },
    "javax/microedition/io/file/FileConnection": {
        "interface": True,
        "extends": "javax.microedition.io.Connection",
        "methods": [
            "public long availableSize() throws java.io.IOException",
            "public boolean canRead()",
            "public boolean canWrite()",
            "public void create() throws java.io.IOException",
            "public void delete() throws java.io.IOException",
            "public long directorySize(boolean) throws java.io.IOException",
            "public boolean exists()",
            "public long fileSize() throws java.io.IOException",
            "public String getName()",
            "public String getPath()",
            "public String getURL()",
            "public boolean isDirectory()",
            "public boolean isHidden()",
            "public boolean isOpen()",
            "public long lastModified() throws java.io.IOException",
            # list() returns directory entries WITH A TRAILING SLASH and file
            # entries without one - that is how a game tells them apart, since
            # the filter matches both.
            "public java.util.Enumeration list() throws java.io.IOException",
            "public java.util.Enumeration list(String, boolean) throws java.io.IOException",
            "public void mkdir() throws java.io.IOException",
            "public java.io.DataInputStream openDataInputStream() throws java.io.IOException",
            "public java.io.DataOutputStream openDataOutputStream() throws java.io.IOException",
            "public java.io.InputStream openInputStream() throws java.io.IOException",
            "public java.io.OutputStream openOutputStream() throws java.io.IOException",
            "public java.io.OutputStream openOutputStream(long) throws java.io.IOException",
            "public void rename(String) throws java.io.IOException",
            "public void setFileConnection(String) throws java.io.IOException",
            "public void setHidden(boolean) throws java.io.IOException",
            "public void setReadable(boolean) throws java.io.IOException",
            "public void setWritable(boolean) throws java.io.IOException",
            "public long totalSize()",
            "public void truncate(long) throws java.io.IOException",
            "public long usedSize()",
        ],
    },
    "javax/microedition/media/PlayerListener": {
        "interface": True,
        "methods": ["void playerUpdate(javax.microedition.media.Player, String, Object)"],
    },
    # ---- JSR 256, the sensor API -------------------------------------------
    # Zero of the 436 corpus titles use it; it is here because it is the only
    # standard way a MIDlet reaches an accelerometer, and a phone has one.
    "javax/microedition/sensor/SensorManager": {
        # A class, not an interface: the emitter writes only what it is given,
        # so every method here has to spell out "public static".
        "methods": [
            "public static javax.microedition.sensor.SensorInfo[] findSensors(java.lang.String)",
            "public static javax.microedition.sensor.SensorInfo[] findSensors(java.lang.String, java.lang.String)",
            "public static javax.microedition.sensor.SensorConnection getSensorConnection(javax.microedition.sensor.SensorInfo)",
            "public static void addSensorListener(javax.microedition.sensor.SensorListener, javax.microedition.sensor.SensorInfo)",
            "public static void addSensorListener(javax.microedition.sensor.SensorListener, java.lang.String)",
            "public static void removeSensorListener(javax.microedition.sensor.SensorListener)",
        ],
    },
    "javax/microedition/sensor/SensorInfo": {
        "interface": True,
        "constants": {
            "CONN_EMBEDDED": "1", "CONN_REMOTE": "2",
            "CONN_SHORT_RANGE_WIRELESS": "4", "CONN_WIRED": "8",
            "CONTEXT_TYPE_USER": '"user"', "CONTEXT_TYPE_AMBIENT": '"ambient"',
            "CONTEXT_TYPE_DEVICE": '"device"', "CONTEXT_TYPE_VEHICLE": '"vehicle"',
            "PROP_IS_CONTROLLABLE": '"controllable"',
            "PROP_IS_REPORTING_ERRORS": '"errorsReported"',
            "PROP_LATITUDE": '"latitude"', "PROP_LOCATION": '"location"',
            "PROP_LONGITUDE": '"longitude"', "PROP_MAX_RATE": '"maxSamplingRate"',
            "PROP_PERMISSION": '"permission"', "PROP_VENDOR": '"vendor"',
            "PROP_VERSION": '"version"',
        },
        "methods": [
            "java.lang.String getUrl()", "java.lang.String getQuantity()",
            "java.lang.String getContextType()", "java.lang.String getModel()",
            "int getConnectionType()",
            "javax.microedition.sensor.ChannelInfo[] getChannelInfos()",
            "int getMaxBufferSize()", "boolean isAvailable()",
            "boolean isAvailabilityPushSupported()",
            "boolean isConditionPushSupported()",
            "java.lang.Object getProperty(java.lang.String)",
            "java.lang.String[] getPropertyNames()",
            "java.lang.String getDescription()",
        ],
    },
    "javax/microedition/sensor/SensorConnection": {
        "interface": True, "extends": "javax.microedition.io.Connection",
        "constants": {"STATE_OPENED": "1", "STATE_LISTENING": "2",
                      "STATE_CLOSED": "4"},
        "methods": [
            "javax.microedition.sensor.SensorInfo getSensorInfo()",
            "javax.microedition.sensor.Data[] getData(int)",
            "javax.microedition.sensor.Data[] getData(int, long, boolean, boolean, boolean)",
            "void setDataListener(javax.microedition.sensor.DataListener, int)",
            "void setDataListener(javax.microedition.sensor.DataListener, int, long, boolean, boolean, boolean)",
            "void removeDataListener()",
            "javax.microedition.sensor.Channel getChannel(javax.microedition.sensor.ChannelInfo)",
            "int[] getErrorCodes()", "java.lang.String getErrorText(int)",
            "int getState()",
        ],
    },
    "javax/microedition/sensor/ChannelInfo": {
        "interface": True,
        "constants": {"TYPE_DOUBLE": "1", "TYPE_INT": "2", "TYPE_OBJECT": "4"},
        "methods": [
            "java.lang.String getName()", "int getDataType()", "int getScale()",
            "javax.microedition.sensor.Unit getUnit()", "float getAccuracy()",
            "javax.microedition.sensor.MeasurementRange[] getMeasurementRanges()",
        ],
    },
    "javax/microedition/sensor/Unit": {
        "methods": [
            "private Unit()",
            "public static javax.microedition.sensor.Unit getUnit(java.lang.String)",
            "public java.lang.String toString()",
        ],
    },
    "javax/microedition/sensor/MeasurementRange": {
        "methods": [
            "public MeasurementRange(double, double, double)",
            "public double getSmallestValue()", "public double getLargestValue()",
            "public double getResolution()",
        ],
    },
    "javax/microedition/sensor/Data": {
        "interface": True,
        "methods": [
            "javax.microedition.sensor.ChannelInfo getChannelInfo()",
            "double[] getDoubleValues()", "int[] getIntValues()",
            "java.lang.Object[] getObjectValues()", "long getTimestamp(int)",
            "float getUncertainty(int)", "boolean isValid(int)",
        ],
    },
    "javax/microedition/sensor/DataListener": {
        "interface": True,
        "methods": ["void dataReceived(javax.microedition.sensor.SensorConnection, javax.microedition.sensor.Data[], boolean)"],
    },
    "javax/microedition/sensor/DataAndErrorListener": {
        "interface": True, "extends": "javax.microedition.sensor.DataListener",
        "methods": ["void errorReceived(javax.microedition.sensor.SensorConnection, int, long)"],
    },
    "javax/microedition/sensor/SensorListener": {
        "interface": True,
        "methods": ["void sensorAvailable(javax.microedition.sensor.SensorInfo)",
                    "void sensorUnavailable(javax.microedition.sensor.SensorInfo)"],
    },
    "javax/microedition/sensor/Channel": {
        "interface": True,
        "methods": [
            "javax.microedition.sensor.ChannelInfo getChannelInfo()",
            "java.lang.String getChannelUrl()",
            "void addCondition(javax.microedition.sensor.ConditionListener, javax.microedition.sensor.Condition)",
            "void removeCondition(javax.microedition.sensor.ConditionListener, javax.microedition.sensor.Condition)",
            "javax.microedition.sensor.Condition[] getConditions(javax.microedition.sensor.ConditionListener)",
            "void removeAllConditions()",
            "void removeConditionListener(javax.microedition.sensor.ConditionListener)",
            # Not in the 1.2 javadoc: this runtime keeps the sample rate on the
            # channel object rather than behind a SampleRateControl.
            "void setSampleRate(float)", "float getSampleRate()",
            "float[] getSampleRates()",
        ],
    },
    "javax/microedition/sensor/Condition": {
        "interface": True,
        "constants": {"OP_EQUALS": '"eq"', "OP_GREATER_THAN": '"gt"',
                      "OP_GREATER_THAN_OR_EQUALS": '"ge"',
                      "OP_LESS_THAN": '"lt"',
                      "OP_LESS_THAN_OR_EQUALS": '"le"'},
        "methods": ["boolean isMet(double)", "boolean isMet(java.lang.Object)"],
    },
    "javax/microedition/sensor/ConditionListener": {
        "interface": True,
        "methods": ["void conditionMet(javax.microedition.sensor.SensorConnection, javax.microedition.sensor.Data, javax.microedition.sensor.Condition)"],
    },

    # ---- javax.bluetooth (JSR 82) -------------------------------------
    "javax/microedition/io/StreamConnectionNotifier": {
        "interface": True,
        "extends": "javax.microedition.io.Connection",
        "methods": [
            "javax.microedition.io.StreamConnection acceptAndOpen()",
        ],
    },
    "javax/bluetooth/BluetoothStateException": {
        "extends": "java.io.IOException",
        "methods": ["public BluetoothStateException()",
                    "public BluetoothStateException(String)"],
    },
    "javax/bluetooth/UUID": {
        "methods": [
            "public UUID(String)",
            "public UUID(long)",
            "public boolean equals(Object)",
            "public int hashCode()",
            "public String toString()",
        ],
    },
    "javax/bluetooth/DeviceClass": {
        "methods": [
            "public int getMajorDeviceClass()",
            "public int getMinorDeviceClass()",
            "public int getServiceClasses()",
        ],
    },
    "javax/bluetooth/DataElement": {
        "constants": {
            "NULL": "0", "U_INT_1": "8", "U_INT_2": "9", "U_INT_4": "10",
            "U_INT_8": "11", "U_INT_16": "12", "INT_1": "16", "INT_2": "17",
            "INT_4": "18", "INT_8": "19", "INT_16": "20", "UUID": "24",
            "STRING": "32", "BOOL": "40", "DATSEQ": "48", "DATALT": "56",
            "URL": "64",
        },
        "methods": [
            "public DataElement(int)",
            "public DataElement(boolean)",
            "public DataElement(int, long)",
            "public DataElement(int, Object)",
            "public int getDataType()",
            "public long getLong()",
            "public boolean getBoolean()",
            "public Object getValue()",
            "public int getSize()",
            "public void addElement(DataElement)",
            "public void insertElementAt(DataElement, int)",
            "public boolean removeElement(DataElement)",
        ],
    },
    "javax/bluetooth/ServiceRecord": {
        "interface": True,
        "constants": {
            "NOAUTHENTICATE_NOENCRYPT": "0",
            "AUTHENTICATE_NOENCRYPT": "1",
            "AUTHENTICATE_ENCRYPT": "2",
        },
        "methods": [
            "DataElement getAttributeValue(int)",
            "String getConnectionURL(int, boolean)",
            "RemoteDevice getHostDevice()",
            "int[] getAttributeIDs()",
            "boolean populateRecord(int[]) throws java.io.IOException",
            "void setAttributeValue(int, DataElement)",
            "void removeAttributeValue(int, boolean)",
        ],
    },
    "javax/bluetooth/RemoteDevice": {
        "methods": [
            "public static RemoteDevice getRemoteDevice(String)",
            "public String getBluetoothAddress()",
            "public String getFriendlyName(boolean)",
            "public DeviceClass getDeviceClass()",
            "public boolean equals(Object)",
            "public int hashCode()",
            "public boolean authenticate()",
            "public boolean authorize(String)",
            "public boolean encrypt(boolean)",
            "public boolean isAuthenticated()",
            "public boolean isEncrypted()",
            "public boolean isTrustedDevice()",
        ],
    },
    "javax/bluetooth/LocalDevice": {
        "methods": [
            "public static LocalDevice getLocalDevice()",
            "public String getFriendlyName()",
            "public String getBluetoothAddress()",
            "public DeviceClass getDeviceClass()",
            "public DiscoveryAgent getDiscoveryAgent()",
            "public static String getProperty(String)",
            "public ServiceRecord getRecord(ServiceRecord)",
            "public void updateRecord(ServiceRecord)",
            "public boolean setDiscoverable(int)",
        ],
    },
    "javax/bluetooth/DiscoveryAgent": {
        "constants": {
            "NOT_DISCOVERABLE": "0", "GIAC": "10390323", "LIAC": "10390272",
            "CACHED": "0", "PREKNOWN": "1",
        },
        "methods": [
            "public boolean startInquiry(int, DiscoveryListener)",
            "public boolean cancelInquiry(DiscoveryListener)",
            "public int searchServices(int[], UUID[], RemoteDevice, DiscoveryListener)",
            "public boolean cancelServiceSearch(int)",
            "public RemoteDevice[] retrieveDevices(int)",
            "public String selectService(UUID, int, boolean)",
        ],
    },
    "javax/bluetooth/DiscoveryListener": {
        "interface": True,
        "constants": {
            "INQUIRY_COMPLETED": "0", "INQUIRY_TERMINATED": "1",
            "INQUIRY_ERROR": "2", "SERVICE_SEARCH_COMPLETED": "1",
            "SERVICE_SEARCH_TERMINATED": "2", "SERVICE_SEARCH_ERROR": "3",
            "SERVICE_SEARCH_NO_RECORDS": "4",
            "SERVICE_SEARCH_DEVICE_NOT_REACHABLE": "6",
        },
        "methods": [
            "void deviceDiscovered(RemoteDevice, DeviceClass)",
            "void servicesDiscovered(int, ServiceRecord[])",
            "void serviceSearchCompleted(int, int)",
            "void inquiryCompleted(int)",
        ],
    },
    "javax/bluetooth/L2CAPConnection": {
        "interface": True,
        "extends": "javax.microedition.io.Connection",
        "constants": {"DEFAULT_MTU": "672", "MINIMUM_MTU": "48"},
        "methods": [
            "void send(byte[])",
            "int receive(byte[])",
            "boolean ready()",
            "int getReceiveMTU()",
            "int getTransmitMTU()",
            "void close()",
        ],
    },
    "javax/bluetooth/L2CAPConnectionNotifier": {
        "interface": True,
        "extends": "javax.microedition.io.Connection",
        "methods": ["L2CAPConnection acceptAndOpen()"],
    },
    # ---- Nokia UI extras (round 154) ----------------------------------
    "com/nokia/mid/ui/CanvasItem": {
        "abstract": True,
        "methods": [
            "public void setParent(Object)",
            "public Object getParent()",
            "public void setSize(int, int)",
            "public int getWidth()",
            "public int getHeight()",
            "public void setPosition(int, int)",
            "public int getPositionX()",
            "public int getPositionY()",
            "public void setVisible(boolean)",
            "public boolean isVisible()",
            "public void setZPosition(int)",
            "public int getZPosition()",
        ],
    },
    "com/nokia/mid/ui/CanvasGraphicsItem": {
        "abstract": True,
        "extends": "com.nokia.mid.ui.CanvasItem",
        "methods": [
            "public CanvasGraphicsItem(int, int)",
            "public void repaint()",
            "public void repaint(int, int, int, int)",
            "protected abstract void paint(javax.microedition.lcdui.Graphics)",
        ],
    },
    "com/nokia/mid/ui/DirectGraphicsImplemented": {
        "interface": True,
        "methods": [],
    },
    "com/nokia/mid/ui/TextEditorListener": {
        "interface": True,
        "methods": [
            "void inputAction(com.nokia.mid.ui.TextEditor, int)",
        ],
        "constants": {
            "ACTION_CONTENT_CHANGE": "0x1",
            "ACTION_OPTIONS_CHANGE": "0x2",
            "ACTION_CARET_MOVE": "0x4",
            "ACTION_TRAVERSE_PREVIOUS": "0x8",
            "ACTION_TRAVERSE_NEXT": "0x10",
            "ACTION_PAINT_REQUEST": "0x20",
            "ACTION_DIRECTION_CHANGE": "0x40",
            "ACTION_INPUT_MODE_CHANGE": "0x80",
            "ACTION_LANGUAGE_CHANGE": "0x100",
            "ACTION_TRAVERSE_OUT_SCROLL_UP": "0x200",
            "ACTION_TRAVERSE_OUT_SCROLL_DOWN": "0x400",
            "ACTION_SCROLLBAR_CHANGED": "0x800",
        },
    },
    "com/nokia/mid/ui/TextEditor": {
        "extends": "com.nokia.mid.ui.CanvasItem",
        "methods": [
            "public static TextEditor createTextEditor(String, int, int, int, int)",
            "public static TextEditor createTextEditor(int, int, int, int)",
            "public void setFocus(boolean)",
            "public boolean hasFocus()",
            "public void setSize(int, int)",
            "public void setSize(int, int, int, int)",
            "public void setCaret(int)",
            "public int getCaretPosition()",
            "public int getVisibleContentPosition()",
            "public int getLineMarginHeight()",
            "public int getContentHeight()",
            "public javax.microedition.lcdui.Font getFont()",
            "public void setFont(javax.microedition.lcdui.Font)",
            "public int getBackgroundColor()",
            "public int getForegroundColor()",
            "public void setBackgroundColor(int)",
            "public void setForegroundColor(int)",
            "public void setHighlightBackgroundColor(int)",
            "public void setHighlightForegroundColor(int)",
            "public void setContent(String)",
            "public String getContent()",
            "public void insert(String, int)",
            "public void delete(int, int)",
            "public int getMaxSize()",
            "public void setMaxSize(int)",
            "public int size()",
            "public void setConstraints(int)",
            "public int getConstraints()",
            "public void setInitialInputMode(String)",
            "public String getInitialInputMode()",
            "public void setSelection(int, int)",
            "public String getSelection()",
            "public void setTextEditorListener(com.nokia.mid.ui.TextEditorListener)",
            "public boolean isMultiline()",
            "public void setMultiline(boolean)",
            "public void setIndicatorVisibility(boolean)",
            "public void _contentChanged(String)",
            "public void _inputAction(int)",
        ],
    },

    "com/nokia/mid/ui/Clipboard": {
        "abstract": True,
        "methods": [
            "public static void copyToClipboard(String)",
            "public static String copyFromClipboard()",
        ],
    },
    "com/nokia/mid/ui/GlobalIndicatorsException": {
        "extends": "Exception",
        "methods": [
            "protected GlobalIndicatorsException()",
            "public GlobalIndicatorsException(String)",
            "public GlobalIndicatorsException(String, int)",
            "public int getErrorCode()",
        ],
    },
    "com/nokia/mid/ui/GlobalIndicators": {
        "final": True,
        "constants": {"MAIL_INDICATOR": "274", "CHAT_INDICATOR": "260",
                      "INDICATOR_UNINITIALIZED": "0", "INDICATOR_HIDE": "1",
                      "INDICATOR_SHOW": "2"},
        "methods": [
            "public static int setGlobalIndicator(int, int) throws com.nokia.mid.ui.GlobalIndicatorsException",
            "public static int getGlobalIndicator(int) throws com.nokia.mid.ui.GlobalIndicatorsException",
        ],
    },
    "com/nokia/mid/ui/TactileFeedback": {
        "constants": {"FEEDBACK_STYLE_BASIC": "1",
                      "FEEDBACK_STYLE_SENSITIVE": "2"},
        "methods": [
            "public TactileFeedback()",
            "public void directFeedback(int) throws IllegalArgumentException",
            "public boolean isTouchFeedbackSupported()",
            "public void registerFeedbackArea(Object, int, int, int, int, int, int)",
            "public void unregisterFeedbackArea(Object, int) throws IllegalArgumentException",
            "public void removeFeedbackForComponent(Object)",
            "public void moveFeedbackAreaToFirstPriority(Object, int)",
        ],
    },
    "com/nokia/mid/ui/SoftNotificationException": {
        "extends": "Exception",
        "methods": [
            "protected SoftNotificationException()",
            "public SoftNotificationException(String)",
            "public SoftNotificationException(String, int)",
            "public int getErrorCode()",
        ],
    },
    "com/nokia/mid/ui/SoftNotificationListener": {
        "interface": True,
        "methods": [
            "void notificationSelected(SoftNotification)",
            "void notificationDismissed(SoftNotification)",
        ],
    },
    "com/nokia/mid/ui/SoftNotification": {
        "abstract": True,
        "methods": [
            "public static SoftNotification newInstance(int)",
            "public static SoftNotification newInstance()",
            "public abstract int getId()",
            "public abstract void post() throws com.nokia.mid.ui.SoftNotificationException",
            "public abstract void remove() throws com.nokia.mid.ui.SoftNotificationException",
            "public abstract void setListener(SoftNotificationListener)",
            "public abstract void setText(String, String) throws com.nokia.mid.ui.SoftNotificationException",
            "public abstract void setSoftkeyLabels(String, String) throws com.nokia.mid.ui.SoftNotificationException",
            "public abstract void setImage(byte[]) throws com.nokia.mid.ui.SoftNotificationException",
        ],
    },
    "com/nokia/mid/ui/JoystickEventListener": {
        "interface": True,
        "methods": ["void joystickEvent(int, int)"],
    },
    "com/nokia/mid/ui/gestures/GestureListener": {
        "interface": True,
        "methods": [],
    },
    "com/nokia/mid/ui/gestures/GestureEvent": {
        "interface": True,
        "methods": [
            "int getType()",
            "int getStartX()",
            "int getStartY()",
            "float getFlickDirection()",
        ],
    },
    "com/nokia/mid/ui/gestures/GestureInteractiveZone": {
        "constants": {"GESTURE_TAP": "1", "GESTURE_LONG_PRESS": "2",
                      "GESTURE_LONG_PRESS_REP": "4", "GESTURE_DRAG": "8",
                      "GESTURE_FLICK": "16", "GESTURE_PINCH": "32",
                      "GESTURE_DOUBLE_TAP": "64"},
        "methods": [
            "public GestureInteractiveZone(int)",
            "public int getType()",
        ],
    },
    "com/nokia/mid/ui/gestures/GestureRegistrationManager": {
        "final": True,
        "methods": [
            "public static boolean register(Object, com.nokia.mid.ui.gestures.GestureInteractiveZone)",
            "public static void setListener(Object, com.nokia.mid.ui.gestures.GestureListener)",
        ],
    },
    # ---- Siemens mobile extended APIs --------------------------------------
    "com/siemens/mp/misc/NativeMem": {
        "methods": ["public NativeMem()"],
    },
    "com/siemens/mp/misc/Debug": {
        "methods": [
            "public Debug()",
            "public static void breakpoint()",
        ],
    },
    "com/siemens/mp/misc/StringConverter": {
        "methods": ["public static byte[] Unicode2GSM(String)"],
    },
    "com/siemens/mp/color_game/Layer": {
        "methods": [
            "public Layer(int, int)",
            "public Layer(javax.microedition.lcdui.Image)",
            "protected Layer()",
            "public void setPosition(int, int)",
            "public void move(int, int)",
            "public int getX()",
            "public int getY()",
            "public int getWidth()",
            "public int getHeight()",
            "public void setVisible(boolean)",
            "public boolean isVisible()",
            "public void setWidth(int)",
            "public void setHeight(int)",
            "public void paint(javax.microedition.lcdui.Graphics)",
        ],
    },
    "com/siemens/mp/color_game/LayerManager": {
        "methods": [
            "public LayerManager()",
            "public void append(com.siemens.mp.color_game.Layer)",
            "public void insert(com.siemens.mp.color_game.Layer, int)",
            "public void remove(com.siemens.mp.color_game.Layer)",
            "public com.siemens.mp.color_game.Layer getLayerAt(int)",
            "public int getSize()",
            "public void paint(javax.microedition.lcdui.Graphics, int, int)",
            "public void setViewWindow(int, int, int, int)",
        ],
    },
    "com/siemens/mp/color_game/Sprite": {
        "extends": "com.siemens.mp.color_game.Layer",
        "methods": [
            "public Sprite(javax.microedition.lcdui.Image)",
            "public Sprite(javax.microedition.lcdui.Image, int, int)",
            "public Sprite(com.siemens.mp.color_game.Sprite)",
            "public void setCollisionRectangle(int, int, int, int)",
            "public boolean collidesWith(com.siemens.mp.color_game.Sprite, boolean)",
            "public void setImage(javax.microedition.lcdui.Image, int, int)",
            "public void setFrame(int)",
            "public int getFrame()",
            "public int getRawFrameCount()",
            "public int getFrameSequenceLength()",
            "public void nextFrame()",
            "public void prevFrame()",
            "public void paint(javax.microedition.lcdui.Graphics)",
        ],
    },
    "com/siemens/mp/game/Vibrator": {
        "methods": [
            "public Vibrator()",
            "public static void triggerVibrator(int)",
            "public static void startVibrator()",
            "public static void stopVibrator()",
        ],
    },
    "com/siemens/mp/game/Sound": {
        "methods": [
            "public Sound()",
            "public static void playTone(int, int)",
        ],
    },
    "com/siemens/mp/game/Melody": {
        "extends": "com.siemens.mp.misc.NativeMem",
        "methods": [
            "public Melody()",
            "public Melody(byte[])",
            "public void play()",
            "public static void stop()",
        ],
    },
    "com/siemens/mp/game/MelodyComposer": {
        "constants": {
            "MAX_NOTES": "32767",
            "TONE_C0": "0", "TONE_CIS0": "1", "TONE_D0": "2",
            "TONE_DIS0": "3", "TONE_E0": "4", "TONE_F0": "5",
            "TONE_FIS0": "6", "TONE_G0": "7", "TONE_GIS0": "8",
            "TONE_A0": "9", "TONE_AIS0": "10", "TONE_H0": "11",
            "TONE_C1": "12", "TONE_CIS1": "13", "TONE_D1": "14",
            "TONE_DIS1": "15", "TONE_E1": "16", "TONE_F1": "17",
            "TONE_FIS1": "18", "TONE_G1": "19", "TONE_GIS1": "20",
            "TONE_A1": "21", "TONE_AIS1": "22", "TONE_H1": "23",
            "TONE_C2": "24", "TONE_CIS2": "25", "TONE_D2": "26",
            "TONE_DIS2": "27", "TONE_E2": "28", "TONE_F2": "29",
            "TONE_FIS2": "30", "TONE_G2": "31", "TONE_GIS2": "32",
            "TONE_A2": "33", "TONE_AIS2": "34", "TONE_H2": "35",
            "TONE_C3": "36", "TONE_CIS3": "37", "TONE_D3": "38",
            "TONE_DIS3": "39", "TONE_E3": "40", "TONE_F3": "41",
            "TONE_FIS3": "42", "TONE_G3": "43", "TONE_GIS3": "44",
            "TONE_A3": "45", "TONE_AIS3": "46", "TONE_H3": "47",
            "TONE_C4": "48", "TONE_CIS4": "49", "TONE_D4": "50",
            "TONE_DIS4": "51", "TONE_E4": "52", "TONE_F4": "53",
            "TONE_FIS4": "54", "TONE_G4": "55", "TONE_GIS4": "56",
            "TONE_A4": "57", "TONE_PAUSE": "58", "NO_TONE": "59",
            "TONE_STOP": "60", "TONE_REPEAT": "61", "TONE_REPEV": "62",
            "TONE_REPON": "63", "TONE_MARK": "64",
            "TONE_REPEAT_MARK": "65", "TONE_REPEV_MARK": "66",
            "TONE_REPON_MARK": "67",
            "TONELENGTH_1_1": "0", "TONELENGTH_1_2": "1",
            "TONELENGTH_1_4": "2", "TONELENGTH_1_8": "3",
            "TONELENGTH_1_16": "4", "TONELENGTH_1_32": "5",
            "TONELENGTH_1_64": "6", "TONELENGTH_DOTTED_1_1": "7",
            "TONELENGTH_DOTTED_1_2": "8",
            "TONELENGTH_DOTTED_1_4": "9",
            "TONELENGTH_DOTTED_1_8": "10",
            "TONELENGTH_DOTTED_1_16": "11",
            "TONELENGTH_DOTTED_1_32": "12",
            "TONELENGTH_DOTTED_1_64": "13",
            "BPM": "60",
        },
        "fields": [
            ("song", "Lcom/siemens/mp/game/Melody;"),
            ("bpm", "I"),
            ("len", "I"),
        ],
        "methods": [
            "public MelodyComposer()",
            "public Melody getMelody()",
            "public void appendNote(int, int)",
            "public void setBPM(int)",
            "public void resetMelody()",
            "public int length()",
            "public static int maxLength()",
        ],
    },
    "com/siemens/mp/game/GraphicObject": {
        "extends": "com.siemens.mp.misc.NativeMem",
        "methods": [
            "public GraphicObject()",
            "public void setVisible(boolean)",
            "public boolean getVisible()",
            "public void paint(javax.microedition.lcdui.Graphics, int, int)",
        ],
    },
    "com/siemens/mp/game/GraphicObjectManager": {
        "extends": "com.siemens.mp.misc.NativeMem",
        "methods": [
            "public GraphicObjectManager()",
            "public void addObject(com.siemens.mp.game.GraphicObject)",
            "public void insertObject(com.siemens.mp.game.GraphicObject, int)",
            "public void deleteObject(com.siemens.mp.game.GraphicObject)",
            "public void deleteObject(int)",
            "public com.siemens.mp.game.GraphicObject getObjectAt(int)",
            "public int getObjectPosition(com.siemens.mp.game.GraphicObject)",
            "public static byte[] createTextureBits(int, int, byte[])",
            "public void paint(com.siemens.mp.game.ExtendedImage, int, int)",
            "public void paint(javax.microedition.lcdui.Image, int, int)",
        ],
    },
    "com/siemens/mp/game/Sprite": {
        "extends": "com.siemens.mp.game.GraphicObject",
        "methods": [
            "public Sprite(byte[], int, int, int, byte[], int, int)",
            "public Sprite(javax.microedition.lcdui.Image, javax.microedition.lcdui.Image, int)",
            "public Sprite(com.siemens.mp.game.ExtendedImage, com.siemens.mp.game.ExtendedImage, int)",
            "public void setPosition(int, int)",
            "public int getXPosition()",
            "public int getYPosition()",
            "public void setCollisionRectangle(int, int, int, int)",
            "public void setFrame(int)",
            "public int getFrame()",
            "public boolean isCollidingWith(com.siemens.mp.game.Sprite)",
            "public boolean isCollidingWithPos(int, int)",
            "public void paint(javax.microedition.lcdui.Graphics, int, int)",
        ],
    },
    "com/siemens/mp/game/TiledBackground": {
        "extends": "com.siemens.mp.game.GraphicObject",
        "methods": [
            "public TiledBackground(byte[], byte[], byte[], int, int)",
            "public TiledBackground(javax.microedition.lcdui.Image, javax.microedition.lcdui.Image, byte[], int, int)",
            "public TiledBackground(com.siemens.mp.game.ExtendedImage, com.siemens.mp.game.ExtendedImage, byte[], int, int)",
            "public void setPositionInMap(int, int)",
            "public void paint(javax.microedition.lcdui.Graphics, int, int)",
        ],
    },
    "com/siemens/mp/game/ExtendedImage": {
        "extends": "com.siemens.mp.misc.NativeMem",
        "methods": [
            "public ExtendedImage(javax.microedition.lcdui.Image)",
            "public void blitToScreen(int, int)",
            "public void clear(byte)",
            "public javax.microedition.lcdui.Image getImage()",
            "public int getPixel(int, int)",
            "public void setPixel(int, int, byte)",
            "public void getPixelBytes(byte[], int, int, int, int)",
            "public void setPixels(byte[], int, int, int, int)",
        ],
    },
    "com/siemens/mp/game/Light": {
        "methods": [
            "public static void setLightOn()",
            "public static void setLightOff()",
        ],
    },
    "com/siemens/mp/ui/Image": {
        "extends": "javax.microedition.lcdui.Image",
        "constants": {"COLOR_BMP_8BIT": "5"},
        "methods": [
            "protected Image()",
            "public static javax.microedition.lcdui.Image createRGBImage(byte[], int, int, int) throws java.io.IOException",
            "public static javax.microedition.lcdui.Image createImageFromBitmap(byte[], int, int)",
            "public static javax.microedition.lcdui.Image createTransparentImageFromBitmap(byte[], int, int)",
            "public static javax.microedition.lcdui.Image createImageWithoutScaling(String) throws java.io.IOException",
            "public static void mirrorImageHorizontally(javax.microedition.lcdui.Image)",
            "public static void mirrorImageVertically(javax.microedition.lcdui.Image)",
            "public static javax.microedition.lcdui.Image getNativeImage(com.siemens.mp.ui.Image)",
        ],
    },
    "com/siemens/mp/io/File": {
        "constants": {
            "INSIDE_STORAGE_PATH": "1",
            "OUTSIDE_STORAGE_PATH": "0",
            "STORAGE_DRIVE": '"a:"',
        },
        "methods": [
            "public File()",
            "public int open(String) throws java.io.IOException",
            "public int close(int) throws java.io.IOException",
            "public int read(int, byte[], int, int) throws java.io.IOException",
            "public int write(int, byte[], int, int) throws java.io.IOException",
            "public int length(int) throws java.io.IOException",
            "public int seek(int, int) throws java.io.IOException",
            "public static int exists(String) throws java.io.IOException",
            "public static int delete(String) throws java.io.IOException",
            "public static int rename(String, String) throws java.io.IOException",
            "public static int spaceAvailable() throws java.io.IOException",
            "public static boolean isDirectory(String) throws java.io.IOException",
            "public static String[] list(String) throws java.io.IOException",
            "public static String buildPath(String)",
            "public static int checkFileName(String)",
            "public static int copy(String, String) throws java.io.IOException",
            "public static int debugWrite(String, String) throws java.io.IOException",
            "public static void truncate(int, int) throws java.io.IOException",
        ],
    },
    "com/siemens/mp/io/Connection": {
        "methods": [
            "public Connection(String)",
            "public void send(byte[])",
            "public static void setListener(com.siemens.mp.io.ConnectionListener)",
            "public com.siemens.mp.io.ConnectionListener getListener()",
        ],
    },
    "com/siemens/mp/io/ConnectionListener": {
        "interface": True,
        "methods": ["void receiveData(byte[])"],
    },
    "com/siemens/mp/NotAllowedException": {
        "extends": "java.lang.Exception",
        "methods": [
            "public NotAllowedException()",
            "public NotAllowedException(String)",
        ],
    },
    "com/siemens/mp/gsm/SMS": {
        "methods": [
            "public SMS()",
            "public static int send(String, String)",
            "public static int send(String, byte[])",
        ],
    },
    "com/siemens/mp/color_game/GameCanvas": {
        "extends": "javax.microedition.lcdui.game.GameCanvas",
        "abstract": True,
        "methods": [
            "protected GameCanvas(boolean)",
            "public void flushGraphics()",
            "public void keyPressed(int)",
        ],
    },
    "com/siemens/mp/color_game/TiledLayer": {
        "extends": "com.siemens.mp.color_game.Layer",
        "methods": [
            "public TiledLayer(int, int, javax.microedition.lcdui.Image, int, int)",
            "public int createAnimatedTile(int)",
            "public void setAnimatedTile(int, int)",
            "public int getAnimatedTile(int)",
            "public void setCell(int, int, int)",
            "public int getCell(int, int)",
            "public void fillCells(int, int, int, int, int)",
            "public final int getCellWidth()",
            "public final int getCellHeight()",
            "public final int getColumns()",
            "public final int getRows()",
            "public void setStaticTileSet(javax.microedition.lcdui.Image, int, int)",
            "public final void paint(javax.microedition.lcdui.Graphics)",
        ],
    },
    "com/siemens/mp/media/Control": {
        "interface": True,
        "extends": "javax.microedition.media.Control",
    },
    "com/siemens/mp/media/Controllable": {
        "interface": True,
        "methods": [
            "com.siemens.mp.media.Control getControl(String)",
            "com.siemens.mp.media.Control[] getControls()",
        ],
    },
    "com/siemens/mp/media/Player": {
        "interface": True,
        "extends": "com.siemens.mp.media.Controllable, javax.microedition.media.Player",
        "methods": [
            "void addPlayerListener(com.siemens.mp.media.PlayerListener)",
            "void removePlayerListener(com.siemens.mp.media.PlayerListener)",
        ],
    },
    "com/siemens/mp/media/PlayerListener": {
        "interface": True,
        "constants": {
            "BUFFERING_STARTED": '"BUFFERING_STARTED"',
            "BUFFERING_STOPPED": '"BUFFERING_STOPPED"',
            "CLOSED": '"CLOSED"',
            "DEVICE_AVAILABLE": '"DEVICE_AVAILABLE"',
            "DEVICE_UNAVAILABLE": '"DEVICE_UNAVAILABLE"',
            "DURATION_UPDATED": '"DURATION_UPDATED"',
            "END_OF_MEDIA": '"END_OF_MEDIA"',
            "ERROR": '"ERROR"',
            "RECORD_ERROR": '"RECORD_ERROR"',
            "RECORD_STARTED": '"RECORD_STARTED"',
            "RECORD_STOPPED": '"RECORD_STOPPED"',
            "SIZE_CHANGED": '"SIZE_CHANGED"',
            "STARTED": '"STARTED"',
            "STOPPED": '"STOPPED"',
            "STOPPED_AT_TIME": '"STOPPED_AT_TIME"',
            "VOLUME_CHANGED": '"VOLUME_CHANGED"',
        },
        "methods": [
            "void playerUpdate(com.siemens.mp.media.Player, String, Object)",
        ],
    },
    "com/siemens/mp/media/MediaException": {
        "extends": "javax.microedition.media.MediaException",
        "methods": [
            "public MediaException()",
            "public MediaException(String)",
            "public MediaException(Exception)",
        ],
    },
    "com/siemens/mp/media/control/VolumeControl": {
        "interface": True,
        "extends": "com.siemens.mp.media.Control, javax.microedition.media.control.VolumeControl",
    },
    "com/siemens/mp/media/Manager": {
        "extends": "javax.microedition.media.Manager",
        "methods": [
            "public static com.siemens.mp.media.Player createPlayer(String)",
            "public static com.siemens.mp.media.Player createPlayer(java.io.InputStream, String)",
            "public static String[] getSupportedContentTypes(String)",
            "public static String[] getSupportedProtocols(String)",
            "public static void playTone(int, int, int)",
        ],
    },
    "com/vodafone/v10/sound/Sound": {
        "methods": [
            "public Sound(byte[])",
            "public Sound(String) throws java.io.IOException",
        ],
    },
    "com/vodafone/v10/sound/SoundPlayer": {
        "methods": [
            "public static com.vodafone.v10.sound.SoundPlayer getPlayer()",
            "public com.vodafone.v10.sound.SoundTrack getTrack()",
            "public com.vodafone.v10.sound.SoundTrack getTrack(int)",
            "public void disposeTrack(com.vodafone.v10.sound.SoundTrack)",
        ],
    },
    "com/vodafone/v10/sound/SoundTrack": {
        "methods": [
            "public SoundTrack()",
            "public SoundTrack(int)",
            "public com.vodafone.v10.sound.Sound getSound()",
            "public int getState()",
            "public void play()",
            "public void play(int)",
            "public void stop()",
            "public void removeSound()",
            "public void setSound(com.vodafone.v10.sound.Sound)",
            "public void setVolume(int)",
        ],
    },
    "com/vodafone/v10/system/device/DeviceControl": {
        "constants": {
            "BATTERY": "1", "FIELD_INTENSITY": "2", "KEY_STATE": "3",
            "VIBRATION": "4", "BACK_LIGHT": "5", "EIGHT_DIRECTIONS": "6",
        },
        "methods": [
            "public DeviceControl()",
            "public static synchronized com.vodafone.v10.system.device.DeviceControl getDefaultDeviceControl()",
            "public static void setMailListener(com.vodafone.v10.system.device.MailListener)",
            "public static void setRingStateListener(com.vodafone.v10.system.device.RingStateListener)",
            "public static void setScheduledAlarmListener(com.vodafone.v10.system.device.ScheduledAlarmListener)",
            "public static void setTelephonyListener(com.vodafone.v10.system.device.TelephonyListener)",
            "public void blink(int, int, int)",
            "public int getDeviceState(int)",
            "public boolean getKeyRepeatState(int)",
            "public boolean isDeviceActive(int)",
            "public boolean setDeviceActive(int, boolean)",
            "public boolean setKeyRepeatState(int, boolean)",
        ],
    },
    "com/vodafone/v10/system/device/MailListener": {
        "interface": True,
        "constants": {"SMS": "1", "MMS": "2", "CBS": "3", "WEB": "4"},
        "methods": ["void received(int)"],
    },
    "com/vodafone/v10/system/device/RingStateListener": {
        "interface": True,
        "methods": ["void ringStarted()", "void ringStopped()"],
    },
    "com/vodafone/v10/system/device/ScheduledAlarmListener": {
        "interface": True,
        "methods": ["void notice(String)"],
    },
    "com/vodafone/v10/system/device/TelephonyListener": {
        "interface": True,
        "methods": ["void ring()", "void hungup()"],
    },
    "com/mot/iden/multimedia/Vibrator": {
        "methods": ["public static void vibrateFor(int)",
                    "public static void vibratorOff()"],
    },
    "com/samsung/util/AudioClip": {
        "constants": {"TYPE_MMF": "1", "TYPE_MP3": "2", "TYPE_MIDI": "3"},
        "fields": [("formatMIMEType", "[Ljava/lang/String;")],
        "methods": [
            "public AudioClip(int, String)",
            "public AudioClip(int, byte[], int, int)",
            "public static boolean isSupported()",
            "public void play(int, int)",
            "public void pause()",
            "public void resume()",
            "public void stop()",
            "public boolean isRunning()",
            "public void close()",
        ],
    },
    "javax/microedition/io/PushRegistry": {
        "methods": [
            "public static String[] listConnections(boolean)",
        ],
    },
    # ---- Sprint PCS carrier extensions (Pac-Man mobile archive) --------
    "com/sprintpcs/util/Muglet": {
        "methods": [
            "public static com.sprintpcs.util.Muglet getMuglet()",
            "public String getMediaType()",
            "public String getURI()",
            "public String getReferringURI()",
        ],
    },
    "com/sprintpcs/util/System": {
        "methods": [
            "public static void setExitURI(String)",
            "public static String getSystemState(String)",
            "public static void addSystemListener(Object)",
            "public static String[] getPropertiesList()",
            "public static void setSystemSetting(String, String)",
            "public static String getProtectedProperty(String)",
            "public static void promptMasterVolume()",
        ],
    },
    "com/sprintpcs/media/PlayerListener": {
        "interface": True,
        "constants": {"AUDIO_DEVICE_UNAVAILABLE": "0", "END_OF_DATA": "1",
                      "ERROR": "2", "STARTED": "3", "STOPPED": "4",
                      "PAUSED": "5", "RESUME": "6", "PREEMPTED": "7"},
        "methods": ["void playerUpdate(int, Object)"],
    },
    "com/sprintpcs/media/Clip": {
        "methods": [
            "public Clip(String, String, int, int)",
            "public Clip(byte[], String, int, int)",
            "public String getContentType()",
        ],
    },
    "com/sprintpcs/media/Player": {
        "methods": [
            "public Player()",
            "public static void addPlayerListener(com.sprintpcs.media.PlayerListener)",
            "public static void play(com.sprintpcs.media.Clip, int)",
            "public static void stop()",
        ],
    },
    "com/sprintpcs/media/Vibrator": {
        "methods": ["public static void vibrate(int)"],
    },
    # ---- JSR 179: javax.microedition.location -------------------------
    "javax/microedition/location/LocationException": {
        "extends": "Exception",
        "methods": ["public LocationException()",
                    "public LocationException(String)"],
    },
    "javax/microedition/location/LocationListener": {
        "interface": True,
        "methods": [
            "void locationUpdated(LocationProvider, Location)",
            "void providerStateChanged(LocationProvider, int)",
        ],
    },
    "javax/microedition/location/ProximityListener": {
        "interface": True,
        "methods": [
            "void proximityEvent(Coordinates, Location)",
            "void monitoringStateChanged(boolean)",
        ],
    },
    "javax/microedition/location/Coordinates": {
        "constants": {"DD_MM_SS": "1", "DD_MM": "2"},
        "methods": [
            "protected Coordinates()",
            "public Coordinates(double, double, float)",
            "public double getLatitude()",
            "public double getLongitude()",
            "public float getAltitude()",
            "public void setAltitude(float)",
            "public void setLatitude(double)",
            "public void setLongitude(double)",
            "public static double convert(String)",
            "public boolean equals(Object)",
            "public int hashCode()",
            "public static String convert(double, int)",
            "public float azimuthTo(Coordinates)",
            "public float distance(Coordinates)",
        ],
    },
    "javax/microedition/location/QualifiedCoordinates": {
        "extends": "Coordinates",
        "methods": [
            "public QualifiedCoordinates(double, double, float, float, float)",
            "public float getHorizontalAccuracy()",
            "public float getVerticalAccuracy()",
            "public void setHorizontalAccuracy(float)",
            "public void setVerticalAccuracy(float)",
        ],
    },
    "javax/microedition/location/AddressInfo": {
        "constants": {
            "EXTENSION": "1", "STREET": "2", "POSTAL_CODE": "3", "CITY": "4",
            "COUNTY": "5", "STATE": "6", "COUNTRY": "7", "COUNTRY_CODE": "8",
            "DISTRICT": "9", "BUILDING_NAME": "10", "BUILDING_FLOOR": "11",
            "BUILDING_ROOM": "12", "BUILDING_ZONE": "13", "CROSSING1": "14",
            "CROSSING2": "15", "URL": "16", "PHONE_NUMBER": "17",
        },
        "methods": [
            "public AddressInfo()",
            "public AddressInfo(String, String, String, String)",
            "public String getField(int)",
            "public void setField(int, String)",
            "public String getLine1()",
            "public String getLine2()",
            "public String getPhoneNumber()",
            "public String getEmailAddress()",
        ],
    },
    "javax/microedition/location/Orientation": {
        "methods": [
            "public Orientation(float, boolean, float, float)",
            "public float getCompassAzimuth()",
            "public boolean isOrientationMagnetic()",
            "public float getPitch()",
            "public float getRoll()",
            "public static Orientation getOrientation() throws javax.microedition.location.LocationException",
        ],
    },
    "javax/microedition/location/Criteria": {
        "constants": {"NO_REQUIREMENT": "0", "POWER_USAGE_LOW": "1",
                      "POWER_USAGE_MEDIUM": "2", "POWER_USAGE_HIGH": "3"},
        "methods": [
            "public Criteria()",
            "public int getPreferredPowerConsumption()",
            "public boolean isAllowedToCost()",
            "public int getVerticalAccuracy()",
            "public int getHorizontalAccuracy()",
            "public int getPreferredResponseTime()",
            "public boolean isSpeedAndCourseRequired()",
            "public boolean isAltitudeRequired()",
            "public boolean isAddressInfoRequired()",
            "public void setHorizontalAccuracy(int)",
            "public void setVerticalAccuracy(int)",
            "public void setPreferredResponseTime(int)",
            "public void setPreferredPowerConsumption(int)",
            "public void setCostAllowed(boolean)",
            "public void setSpeedAndCourseRequired(boolean)",
            "public void setAltitudeRequired(boolean)",
            "public void setAddressInfoRequired(boolean)",
        ],
    },
    "javax/microedition/location/Location": {
        "constants": {
            "MTE_SATELLITE": "1", "MTE_TIMEDIFFERENCE": "2",
            "MTE_TIMEOFARRIVAL": "4", "MTE_CELLID": "8",
            "MTE_SHORTRANGE": "16", "MTE_ANGLEOFARRIVAL": "32",
            "MTY_TERMINALBASED": "65536", "MTY_NETWORKBASED": "131072",
            "MTA_ASSISTED": "262144", "MTA_UNASSISTED": "524288",
        },
        "methods": [
            "public boolean isValid()",
            "public long getTimestamp()",
            "public QualifiedCoordinates getQualifiedCoordinates()",
            "public float getSpeed()",
            "public float getCourse()",
            "public int getLocationMethod()",
            "public AddressInfo getAddressInfo()",
            "public String getExtraInfo(String)",
        ],
    },
    "javax/microedition/location/LocationProvider": {
        "abstract": True,
        "constants": {"AVAILABLE": "1", "TEMPORARILY_UNAVAILABLE": "2",
                      "OUT_OF_SERVICE": "3"},
        "methods": [
            "public abstract Location getLocation(int) throws javax.microedition.location.LocationException, InterruptedException",
            "public abstract void setLocationListener(LocationListener, int, int, int)",
            "public static LocationProvider getInstance(Criteria) throws javax.microedition.location.LocationException",
            "public static Location getLastKnownLocation() throws javax.microedition.location.LocationException",
            "public abstract int getState()",
            "public abstract void reset()",
            "public static void addProximityListener(ProximityListener, Coordinates, float) throws javax.microedition.location.LocationException",
            "public static void removeProximityListener(ProximityListener)",
        ],
    },
    "javax/microedition/location/LandmarkException": {
        "extends": "Exception",
        "methods": ["public LandmarkException()",
                    "public LandmarkException(String)"],
    },
    "javax/microedition/location/Landmark": {
        "methods": [
            "public Landmark(String, String, QualifiedCoordinates, AddressInfo, byte[])",
            "public String getName()",
            "public String getDescription()",
            "public QualifiedCoordinates getQualifiedCoordinates()",
            "public AddressInfo getAddressInfo()",
            "public byte[] getExtraInfo()",
            "public void setName(String)",
            "public void setDescription(String)",
            "public void setQualifiedCoordinates(QualifiedCoordinates)",
            "public void setAddressInfo(AddressInfo)",
            "public void setExtraInfo(byte[])",
            "public boolean equals(Object)",
            "public int hashCode()",
        ],
    },
    "javax/microedition/location/LandmarkStore": {
        "methods": [
            "public static LandmarkStore getInstance(String)",
            "public static void createLandmarkStore(String) throws java.io.IOException, LandmarkException",
            "public static void deleteLandmarkStore(String) throws java.io.IOException, LandmarkException",
            "public static java.util.Enumeration listLandmarkStores() throws java.io.IOException",
            "public void addLandmark(Landmark, String) throws java.io.IOException, LandmarkException",
            "public java.util.Enumeration getLandmarks() throws java.io.IOException",
            "public java.util.Enumeration getLandmarks(String) throws java.io.IOException",
            "public java.util.Enumeration getLandmarks(String, String) throws java.io.IOException",
            "public java.util.Enumeration getLandmarks(String, double, double, double, double) throws java.io.IOException",
            "public void removeLandmarkFromCategory(Landmark, String) throws java.io.IOException, LandmarkException",
            "public void updateLandmark(Landmark) throws java.io.IOException, LandmarkException",
            "public void deleteLandmark(Landmark) throws java.io.IOException, LandmarkException",
            "public java.util.Enumeration getCategories()",
            "public void addCategory(String) throws java.io.IOException, LandmarkException",
            "public void deleteCategory(String) throws java.io.IOException, LandmarkException",
        ],
    },
    # ---- BlackBerry/RIM compatibility (net.rim.device.api.system) ----
    "net/rim/device/api/system/KeypadListener": {
        "interface": True,
        "constants": {
            "STATUS_ALT": "1",
            "STATUS_SHIFT": "2",
            "STATUS_CAPS_LOCK": "4",
            "STATUS_KEY_HELD_WHILE_ROLLING": "8",
            "STATUS_ALT_LOCK": "16",
            "STATUS_SHIFT_LEFT": "32",
            "STATUS_SHIFT_RIGHT": "64",
            "STATUS_NOT_FROM_KEYPAD": "32768",
            "STATUS_TRACKWHEEL": "1073741824",
            "STATUS_FOUR_WAY": "536870912",
        },
    },
    "net/rim/device/api/system/KeyListener": {
        "interface": True,
        "extends": "net.rim.device.api.system.KeypadListener",
        "methods": [
            "boolean keyChar(char, int, int)",
            "boolean keyDown(int, int)",
            "boolean keyRepeat(int, int)",
            "boolean keyStatus(int, int)",
            "boolean keyUp(int, int)",
        ],
    },
    "net/rim/device/api/system/TrackwheelListener": {
        "interface": True,
        "extends": "net.rim.device.api.system.KeypadListener",
        "methods": [
            "boolean trackwheelClick(int, int)",
            "boolean trackwheelRoll(int, int, int)",
            "boolean trackwheelUnclick(int, int)",
        ],
    },
    "net/rim/device/api/system/GlobalEventListener": {
        "interface": True,
        "methods": [
            "void eventOccurred(long, int, int, Object, Object)",
        ],
    },
    "net/rim/device/api/system/Application": {
        "methods": [
            "public static Application getApplication()",
            "public void addKeyListener(KeyListener)",
            "public void addKeyListener(KeyListener, boolean)",
            "public void removeKeyListener(KeyListener)",
            "public void addTrackwheelListener(TrackwheelListener)",
            "public void removeTrackwheelListener(TrackwheelListener)",
            "public void addGlobalEventListener(GlobalEventListener)",
            "public void removeGlobalEventListener(GlobalEventListener)",
            "public void invokeLater(Runnable)",
            "public int invokeLater(Runnable, long, boolean)",
            "public void invokeAndWait(Runnable)",
        ],
    },
}

RETURNING = {
    "getWidth": "int", "getHeight": "int", "getX": "int", "getY": "int",
    "size": "int", "getCell": "int", "isSelected": "boolean",
}

HEADER = """/* GENERATED by tools/midp_stubs.py - do not edit.
 *
 * MIDP/CLDC signature stub.  Used ONLY to compile MIDlets; never packaged.
 * Every body throws, so a stub that accidentally reaches a runtime classpath
 * fails loudly instead of silently doing nothing.
 */
"""


def _named_params(params):
    """Turn "String, int, java.util.TimeZone" into "String p0, int p1, ...".

    Java needs parameter NAMES in a method that has a body, and writing them by
    hand for 200 signatures would be 200 chances to typo one.
    """
    if not params.strip():
        return ""
    out = []
    for i, t in enumerate(params.split(",")):
        out.append("%s p%d" % (t.strip(), i))
    return ", ".join(out)


def _split_sig(sig):
    """Split "public void foo(int) throws X" into (head, params, tail).

    The TAIL is what follows the closing parenthesis, which in Java is the
    throws clause.  It used to be discarded, and that is not cosmetic: a stub
    without `throws RecordStoreFullException` makes a real game uncompilable,
    because javac rejects a catch for an exception the try body cannot throw -
    and catching that one is what every game that saves a high score does.

    The stub file is the contract a game is compiled against, so a stub that is
    not faithful to the real API rejects working games, which is the opposite of
    what a compatibility generator is for.
    """
    if "(" not in sig:
        return sig, None, ""
    i = sig.index("(")
    j = sig.rindex(")")
    return sig[:i] + "(", sig[i + 1:j], sig[j + 1:]


def _java_type(desc):
    """A JVM type descriptor as it is written in Java source."""
    if desc.startswith("L") and desc.endswith(";"):
        return desc[1:-1].replace("/", ".").split(".")[-1]
    if desc.startswith("["):
        return _java_type(desc[1:]) + "[]"
    return {"I": "int", "J": "long", "Z": "boolean", "B": "byte",
            "C": "char", "S": "short", "F": "float", "D": "double",
            "V": "void"}.get(desc, "int")


def emit(path, name, spec, out_root):
    pkg = os.path.dirname(path).replace("/", ".")
    cls = os.path.basename(path)
    lines = [HEADER]
    if pkg:
        lines.append("package %s;\n" % pkg)
    # Wildcard imports of the MIDP packages: harmless when unused, and they
    # save having to track which stub refers to which other stub by hand.
    lines.append("import javax.microedition.lcdui.*;\n")
    lines.append("import javax.microedition.lcdui.game.*;\n")
    lines.append("import javax.microedition.midlet.*;\n")
    lines.append("@SuppressWarnings(\"all\")\n")
    kind = "interface" if spec.get("interface") else (
        "abstract class" if spec.get("abstract") else "class")
    ext = ""
    # Interfaces extend interfaces with the SAME keyword in Java, and this used
    # to skip them: `if not spec.get("interface")` meant an interface's parent
    # was silently dropped.  JSR 75's FileConnection extends Connection, so
    # close() - and every other inherited method - was missing from the stub,
    # and a MIDlet that called it did not compile.  Same class of bug as the
    # dropped throws clause: the stub has to be faithful or it rejects working
    # code.
    if spec.get("extends"):
        ext = " extends " + spec["extends"]
    lines.append("public %s %s%s {\n" % (kind, cls, ext))

    # Public FIELDS.  A stub that only declares methods cannot express a class
    # whose data is read directly - Nokia's FileSelectDetail is one, and the
    # caller writes `selected[0].url`.  The declaration is written with a JVM
    # descriptor because that is what the rest of this table uses, so it is
    # translated here rather than making the caller write Java.
    for fname, fdesc in (spec.get("fields") or []):
        lines.append("    public %s %s;\n" % (_java_type(fdesc), fname))

    for cname, cval in (spec.get("constants") or {}).items():
        if cval.startswith("null:"):
            # A TYPED null constant.  `public static final Object X = null` is
            # not the same field as `public static final Command X = null`, and
            # the runtime is entitled to the latter - a MIDlet then fails with
            # NoSuchFieldError naming a descriptor it never wrote.
            lines.append("    public static final %s %s = null;\n"
                         % (_java_type(cval[5:]), cname))
        elif cval == "null":
            lines.append("    public static final Object %s = null;\n" % cname)
        elif cval.startswith('"'):
            # A String constant (HttpConnection.GET/POST/HEAD).  javac inlines
            # it at every use site, so the runtime's field is never read - but
            # the fixture must still compile against the same API a MIDlet sees.
            lines.append("    public static final String %s = %s;\n" % (cname, cval))
        elif cval.startswith("byte:"):
            # A TYPED constant.  JSR 118 declares SocketConnection's option ids
            # as `byte`, and it matters at the use site rather than in the
            # runtime: javac inlines the value AND its type, so a fixture built
            # against an `int` KEEPALIVE hands setSocketOption(byte,int) an int
            # and does not compile - while the same code against the real API
            # compiles.  The stub has to hold the same type the spec does.
            lines.append("    public static final byte %s = %s;\n"
                         % (cname, cval[5:]))
        elif cval.startswith("long:"):
            # Long constants (StopTimeControl.RESET) must carry the same type
            # as the real API, because javac folds them into the caller.
            lines.append("    public static final long %s = %s;\n"
                         % (cname, cval[5:]))
        else:
            lines.append("    public static final int %s = %s;\n" % (cname, cval))

    for m in spec.get("methods", []):
        if spec.get("interface"):
            # Java requires parameter names even in an interface declaration.
            head, params, tail = _split_sig(m.replace("public ", ""))
            lines.append("    %s%s)%s;\n"
                         % (head, _named_params(params), tail))
            continue
        if "(" not in m:
            # A bare constant declaration such as "public static final int X".
            lines.append("    %s = 0;\n" % m)
            continue
        head, params, tail = _split_sig(m)
        if "abstract" in head or spec.get("interface"):
            # An abstract method declares; it does not have a body.
            lines.append("    %s%s)%s;\n"
                         % (head, _named_params(params), tail))
        else:
            lines.append("    %s%s)%s { throw new RuntimeException(\"midp stub\"); }\n"
                         % (head, _named_params(params), tail))
    lines.append("}\n")

    rel = os.path.join(out_root, path + ".java")
    os.makedirs(os.path.dirname(rel), exist_ok=True)
    with open(rel, "w") as f:
        f.write("".join(lines))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=None,
                    help="build directory (default: <repo>/build/midp-stubs)")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = args.out or os.path.join(root, "build", "midp-stubs")
    src = os.path.join(out, "src")
    classes = os.path.join(out, "classes")

    shutil.rmtree(src, ignore_errors=True)
    os.makedirs(classes, exist_ok=True)

    for path, spec in CLASSES.items():
        emit(path, os.path.basename(path), spec, src)

    sources = []
    for dirpath, _dirs, files in os.walk(src):
        for f in files:
            if f.endswith(".java"):
                sources.append(os.path.join(dirpath, f))

    if not args.quiet:
        sys.stderr.write("compiling %d MIDP stub sources...\n" % len(sources))

    if shutil.which("javac") is None:
        sys.exit("javac not found; cannot build the MIDP stubs")

    # -proc:none: the stubs need no annotation processing and it speeds the
    # build up considerably.
    cmd = ["javac", "-proc:none", "-nowarn", "-d", classes] + sorted(sources)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        sys.exit("stub compilation failed")

    # Classpath only: these must never be packaged into a game JAR.
    print(classes)


if __name__ == "__main__":
    main()
