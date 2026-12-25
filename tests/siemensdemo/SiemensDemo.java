// Round 163 fixture: the Siemens mobile extended APIs (com.siemens.mp.*) and
// Connector.openInputStream("resource:...").
//
// The canvas paints a dark background, then draws a red sprite through a
// LayerManager, a white 8x8 block through ExtendedImage.blitToScreen, runs the
// Light calls, and reads "resource:resdemo.txt" from its own JAR.  The gate
// script asserts both the logged markers and the resulting pixels.

import java.io.InputStream;

import javax.microedition.io.Connector;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;
import javax.microedition.midlet.MIDlet;

import net.rim.device.api.system.Application;
import net.rim.device.api.system.GlobalEventListener;
import net.rim.device.api.system.KeyListener;
import net.rim.device.api.system.KeypadListener;
import net.rim.device.api.system.TrackwheelListener;

import com.siemens.mp.color_game.Layer;
import com.siemens.mp.color_game.LayerManager;
import com.siemens.mp.color_game.Sprite;
import com.siemens.mp.color_game.TiledLayer;
import com.siemens.mp.game.ExtendedImage;
import com.siemens.mp.game.GraphicObject;
import com.siemens.mp.game.GraphicObjectManager;
import com.siemens.mp.game.Light;
import com.siemens.mp.game.Melody;
import com.siemens.mp.game.MelodyComposer;
import com.siemens.mp.game.Sound;
import com.siemens.mp.game.TiledBackground;
import com.siemens.mp.game.Vibrator;
import com.siemens.mp.io.Connection;
import com.siemens.mp.io.ConnectionListener;
import com.siemens.mp.io.File;
import com.siemens.mp.misc.Debug;
import com.siemens.mp.misc.NativeMem;
import com.siemens.mp.misc.StringConverter;
import com.siemens.mp.media.PlayerListener;
import com.siemens.mp.gsm.SMS;
import com.samsung.util.AudioClip;
import com.vodafone.v10.sound.SoundPlayer;
import com.vodafone.v10.sound.SoundTrack;

public class SiemensDemo extends Canvas implements Runnable {
    private static final int BG = 0x102030;
    private boolean firstPaint = true;

    SiemensDemo() {
        setFullScreenMode(true);
    }

    protected void paint(Graphics g) {
        g.setColor(BG);
        g.fillRect(0, 0, getWidth(), getHeight());
        try {
            Image img = Image.createImage(8, 8);
            Graphics ig = img.getGraphics();
            ig.setColor(0xFF0000);
            ig.fillRect(0, 0, 8, 8);

            Sprite sprite = new Sprite(img);
            sprite.setPosition(100, 40);
            LayerManager lm = new LayerManager();
            lm.append(sprite);
            System.out.println("SIEMENS manager_size=" + lm.getSize()
                    + " sprite_x=" + sprite.getX() + " sprite_y=" + sprite.getY()
                    + " visible=" + sprite.isVisible());
            lm.paint(g, 0, 0);
            System.out.println("SIEMENS sprite=ok");

            ExtendedImage xi = new ExtendedImage(img);
            xi.clear((byte) 0);
            xi.blitToScreen(10, 300);
            System.out.println("SIEMENS extended_image=ok");

            Light.setLightOn();
            Light.setLightOff();
            System.out.println("SIEMENS light=ok");

            LayerManager empty = new LayerManager();
            empty.setViewWindow(0, 0, 200, 200);
            empty.append(new BlockLayer(4, 4));
            empty.paint(g, 0, 0);
            System.out.println("SIEMENS layer_manager=ok");
        } catch (Throwable t) {
            if (firstPaint) {
                System.out.println("SIEMENS failed=" + t);
            }
        }
        if (firstPaint) {
            try {
                exerciseNewApis();
                System.out.println("SIEMENS new_api=ok");
            } catch (Throwable t) {
                System.out.println("SIEMENS new_api_failed=" + t);
                t.printStackTrace();
            }
        }
        if (firstPaint) {
            firstPaint = false;
            try {
                InputStream in = Connector.openInputStream("resource:resdemo.txt");
                byte[] b = new byte[32];
                int n = in.read(b, 0, b.length);
                in.close();
                String s = new String(b, 0, n).trim();
                System.out.println("SIEMENS resource=" + s + " len=" + n);
                InputStream nested =
                        Connector.openInputStream("resource:sub\\demo.txt");
                int nn = nested.read(b, 0, b.length);
                nested.close();
                expect("siemens-demo-nested".equals(
                        new String(b, 0, nn).trim()), "resource backslash");
            } catch (Throwable t) {
                System.out.println("SIEMENS resource_failed=" + t);
            }
        }
    }

    private static void expect(boolean ok, String what) {
        if (!ok) {
            throw new AssertionError(what);
        }
    }

    private static void exerciseNewApis() throws Exception {
        int vi = 0;

        // Constants and late-initialised static fields.
        expect(MelodyComposer.BPM == 60, "BPM");
        expect(MelodyComposer.NO_TONE == 59, "NO_TONE");
        expect(MelodyComposer.TONE_A4 == 57, "TONE_A4");
        expect(MelodyComposer.TONELENGTH_DOTTED_1_64 == 13, "TONELENGTH");
        expect(MelodyComposer.maxLength() == 32767, "maxLength");
        expect(File.INSIDE_STORAGE_PATH == 1, "File.INSIDE_STORAGE_PATH");
        expect(File.OUTSIDE_STORAGE_PATH == 0, "File.OUTSIDE_STORAGE_PATH");
        expect("a:".equals(File.STORAGE_DRIVE), "File.STORAGE_DRIVE");
        expect("STARTED".equals(PlayerListener.STARTED), "PlayerListener");
        expect(AudioClip.TYPE_MIDI == 3, "AudioClip.TYPE_MIDI");
        expect(com.siemens.mp.ui.Image.COLOR_BMP_8BIT == 5, "COLOR_BMP_8BIT");

        // BlackBerry/RIM listener types and Application registration.
        expect(KeypadListener.STATUS_ALT == 1, "RIM STATUS_ALT");
        expect(KeypadListener.STATUS_TRACKWHEEL == 1073741824,
                "RIM STATUS_TRACKWHEEL");
        Application app = Application.getApplication();
        expect(app != null, "RIM getApplication");
        RimListener rim = new RimListener();
        app.addKeyListener(rim);
        app.addKeyListener(rim, true);
        app.addTrackwheelListener(rim);
        app.addGlobalEventListener(rim);
        app.removeKeyListener(rim);
        app.removeTrackwheelListener(rim);
        app.removeGlobalEventListener(rim);
        app.invokeLater(rim);
        expect(rim.ran, "RIM invokeLater");

        // Misc helpers.
        new NativeMem();
        new Debug();
        Debug.breakpoint();
        byte[] gsm = StringConverter.Unicode2GSM("Hi");
        expect(gsm != null && gsm.length == 2 && gsm[0] == 'H'
                && gsm[1] == 'i', "Unicode2GSM");
        expect("x".equals(File.buildPath("x")), "buildPath");
        expect(File.checkFileName("ok.txt") == 1, "checkFileName ok");
        expect(File.checkFileName("a:/ok.txt") == 0, "checkFileName colon");
        com.siemens.mp.NotAllowedException nae =
                new com.siemens.mp.NotAllowedException("denied");
        expect("denied".equals(nae.getMessage()),
                "NotAllowedException message");
        expect(new com.siemens.mp.NotAllowedException().getMessage() == null,
                "NotAllowedException empty");

        // Vibrator and Sound helpers are no-ops/forwarding calls.
        new Vibrator();
        Vibrator.triggerVibrator(5);
        Vibrator.startVibrator();
        Vibrator.stopVibrator();
        new Sound();
        Sound.playTone(440, 5);
        com.mot.iden.multimedia.Vibrator.vibrateFor(5);
        com.mot.iden.multimedia.Vibrator.vibratorOff();

        // Melody and MelodyComposer.
        MelodyComposer mc = new MelodyComposer();
        expect(mc.length() == 0, "composer length 0");
        mc.appendNote(MelodyComposer.TONE_C4,
                MelodyComposer.TONELENGTH_1_4);
        mc.appendNote(MelodyComposer.NO_TONE,
                MelodyComposer.TONELENGTH_1_4);
        mc.appendNote(MelodyComposer.TONE_PAUSE,
                MelodyComposer.TONELENGTH_1_8);
        expect(mc.length() == 1, "composer length 1");
        mc.setBPM(120);
        Melody melody = mc.getMelody();
        expect(melody != null, "getMelody");
        melody.play();
        Melody.stop();
        mc.resetMelody();
        expect(mc.length() == 0, "composer reset");
        new Melody(new byte[] { 'M', 'T', 'h', 'd' }).play();
        Melody.stop();

        // GraphicObject / GraphicObjectManager.
        GraphicObject go = new GraphicObject();
        go.setVisible(false);
        expect(!go.getVisible(), "GraphicObject visible false");
        go.setVisible(true);
        expect(go.getVisible(), "GraphicObject visible true");
        GraphicObjectManager gom = new GraphicObjectManager();
        gom.addObject(go);
        expect(gom.getObjectPosition(go) == 0, "gom position");
        expect(gom.getObjectAt(0) == go, "gom getObjectAt");
        byte[] bits = new byte[16];
        expect(GraphicObjectManager.createTextureBits(8, 2, bits).length == 2,
                "createTextureBits len");
        for (int i = 0; i < bits.length; i++) {
            bits[i] = 1;
        }
        byte[] packed = GraphicObjectManager.createTextureBits(8, 1, bits);
        expect(packed.length == 1 && (packed[0] & 0xff) == 0xff,
                "createTextureBits pack");
        gom.paint(new ExtendedImage(Image.createImage(8, 8)), 0, 0);
        gom.deleteObject(go);
        expect(gom.getObjectPosition(go) == -1, "gom deleted");

        // ui.Image and 1bpp bitmap helpers.
        byte[] rgbPixels = new byte[16];
        javax.microedition.lcdui.Image rgbImg =
                com.siemens.mp.ui.Image.createRGBImage(rgbPixels, 4, 4, 1);
        expect(rgbImg.getWidth() == 4 && rgbImg.getHeight() == 4, "rgb image");
        javax.microedition.lcdui.Image bitmap =
                com.siemens.mp.ui.Image.createImageFromBitmap(
                        new byte[] { (byte) 0xff }, 4, 2);
        expect(bitmap.getWidth() == 4 && bitmap.getHeight() == 2, "bitmap");
        javax.microedition.lcdui.Image tbitmap =
                com.siemens.mp.ui.Image.createTransparentImageFromBitmap(
                        new byte[] { (byte) 0xff, (byte) 0xff,
                                     (byte) 0xff, (byte) 0xff }, 8, 2);
        expect(tbitmap.getWidth() == 8, "transparent bitmap");
        ExtendedImage ti = new ExtendedImage(tbitmap);
        expect(ti.getPixel(0, 0) == 2, "2bpp initial black");
        ti.clear((byte) 1);
        expect(ti.getPixel(0, 0) == 1, "2bpp clear white");
        ti.setPixel(0, 0, (byte) 0);
        ti.setPixel(1, 0, (byte) 1);
        ti.setPixel(2, 0, (byte) 2);
        ti.setPixel(3, 0, (byte) 3);
        expect(ti.getPixel(0, 0) == 0
                && ti.getPixel(1, 0) == 1
                && ti.getPixel(2, 0) == 2
                && ti.getPixel(3, 0) == 2, "2bpp pixel colors");

        javax.microedition.lcdui.Image tb2 =
                com.siemens.mp.ui.Image.createTransparentImageFromBitmap(
                        new byte[] { (byte) 0x1b, (byte) 0xe4,
                                     (byte) 0x00, (byte) 0xff }, 8, 2);
        ExtendedImage e2 = new ExtendedImage(tb2);
        expect(e2.getPixel(0, 0) == 0 && e2.getPixel(1, 0) == 1
                && e2.getPixel(2, 0) == 2 && e2.getPixel(6, 0) == 1,
                "2bpp packed pixels");
        byte[] packed2 = new byte[4];
        e2.getPixelBytes(packed2, 0, 0, 8, 2);
        expect((packed2[0] & 0xff) == 0x1a
                && (packed2[1] & 0xff) == 0xa4
                && packed2[2] == 0 && (packed2[3] & 0xff) == 0xaa,
                "2bpp getPixelBytes");
        e2.clear((byte) 0);
        e2.setPixels(new byte[] { (byte) 0x1b, (byte) 0xe4 }, 0, 0, 8, 1);
        expect(e2.getPixel(1, 0) == 1 && e2.getPixel(2, 0) == 2
                && e2.getPixel(5, 0) == 2 && e2.getPixel(6, 0) == 1,
                "2bpp setPixels");
        byte[] packed1 = new byte[4];
        e2.getPixelBytes(packed1, 0, 0, 8, 1);
        expect((packed1[0] & 0xff) == 0x1a
                && (packed1[1] & 0xff) == 0xa4, "2bpp getPixelBytes partial");

        ExtendedImage e1 =
                new ExtendedImage(Image.createImage(16, 16));
        e1.setPixels(new byte[] { (byte) 0x00, (byte) 0xff },
                -8, 0, 16, 1);
        expect(e1.getPixel(0, 0) == 1, "setPixels negative x");
        e1.clear((byte) 0);
        e1.setPixels(new byte[] { (byte) 0xff }, 0, 0, 16, 1);
        expect(e1.getPixel(0, 0) == 1 && e1.getPixel(8, 0) == 0,
                "setPixels short buffer");
        byte[] one = new byte[1];
        e1.getPixelBytes(one, 0, 0, 16, 1);
        expect((one[0] & 0xff) == 0xff, "getPixelBytes short buffer");
        com.siemens.mp.ui.Image.mirrorImageHorizontally(bitmap);
        com.siemens.mp.ui.Image.mirrorImageVertically(bitmap);

        // TiledLayer and TiledBackground.
        javax.microedition.lcdui.Image tileImg = Image.createImage(16, 16);
        TiledLayer tl = new TiledLayer(2, 2, tileImg, 8, 8);
        expect(tl.getColumns() == 2 && tl.getRows() == 2
                && tl.getCellWidth() == 8 && tl.getCellHeight() == 8,
                "TiledLayer dimensions");
        int anim = tl.createAnimatedTile(1);
        expect(anim == -1, "createAnimatedTile");
        expect(tl.getAnimatedTile(anim) == 1, "getAnimatedTile");
        tl.setAnimatedTile(anim, 2);
        expect(tl.getAnimatedTile(anim) == 2, "setAnimatedTile");
        tl.setCell(1, 1, -1);
        expect(tl.getCell(1, 1) == -1, "TiledLayer setCell");
        tl.fillCells(0, 0, 2, 1, 3);
        expect(tl.getCell(0, 0) == 3 && tl.getCell(1, 0) == 3,
                "TiledLayer fillCells");
        javax.microedition.lcdui.Image scratch = Image.createImage(16, 16);
        tl.paint(scratch.getGraphics());
        tl.setStaticTileSet(tileImg, 4, 4);

        byte[] map = new byte[] { 0, 1, 2, 3 };
        javax.microedition.lcdui.Image mask = Image.createImage(8, 16);
        javax.microedition.lcdui.Graphics mg = mask.getGraphics();
        mg.setColor(0xffffff);
        mg.fillRect(0, 0, 8, 16);
        javax.microedition.lcdui.Image tiles = Image.createImage(8, 16);
        TiledBackground bg =
                new TiledBackground(tiles, mask, map, 2, 2);
        bg.setPositionInMap(0, 0);
        bg.paint(scratch.getGraphics(), 0, 0);
        TiledBackground bg2 = new TiledBackground(
                new ExtendedImage(tiles), new ExtendedImage(mask), map, 2, 2);
        bg2.paint(scratch.getGraphics(), 0, 0);

        // Connection listener callback.
        final int[] received = new int[1];
        Connection conn = new Connection("siemens-test");
        ConnectionListener listener = new ConnectionListener() {
            public void receiveData(byte[] data) {
                received[0] += data.length;
            }
        };
        Connection.setListener(listener);
        expect(conn.getListener() == listener, "Connection.getListener");
        conn.send(new byte[] { 1, 2, 3 });
        expect(received[0] == 3, "Connection.send listener");

        // SMS and PushRegistry stubs.
        SMS sms = new SMS();
        expect(SMS.send("123", "hello") == 0, "SMS.send String");
        expect(SMS.send("123", new byte[] { 1 }) == 0, "SMS.send bytes");
        expect(javax.microedition.io.PushRegistry.listConnections(false)
                != null, "PushRegistry.listConnections");

        // Vodafone sound track.
        com.vodafone.v10.sound.Sound vs =
                new com.vodafone.v10.sound.Sound(new byte[] { 1, 2, 3 });
        SoundPlayer sp = SoundPlayer.getPlayer();
        expect(sp != null, "SoundPlayer.getPlayer");
        SoundTrack st = sp.getTrack(1);
        expect(st != null, "SoundPlayer.getTrack");
        expect(sp.getTrack() != null, "SoundPlayer.getTrack()");
        st.setSound(vs);
        expect(st.getSound() == vs, "SoundTrack.setSound");
        st.setVolume(50);
        st.play(1);
        expect(st.getState() == 1, "SoundTrack play state");
        st.stop();
        expect(st.getState() == 0, "SoundTrack stop state");
        st.removeSound();
        expect(st.getSound() == null, "SoundTrack.removeSound");
        sp.disposeTrack(st);

        // Samsung AudioClip helpers.
        AudioClip clip = new AudioClip(AudioClip.TYPE_MIDI,
                new byte[] { 1, 2, 3, 4 }, 0, 4);
        expect(AudioClip.isSupported(), "AudioClip.isSupported");
        expect(!clip.isRunning(), "AudioClip.isRunning");
        clip.play(1, 100);
        clip.pause();
        clip.resume();
        clip.stop();
        clip.close();

        // Siemens media Manager and control helpers.
        com.siemens.mp.media.Manager.getSupportedProtocols(null);
        com.siemens.mp.media.Manager.getSupportedContentTypes(null);
        com.siemens.mp.media.Manager.playTone(60, 10, 100);
        javax.microedition.media.Player mp =
                javax.microedition.media.Manager.createPlayer(
                        new java.io.ByteArrayInputStream(
                                new byte[] { 'M', 'T', 'h', 'd' }),
                        "audio/x-mid");
        expect(mp != null, "Manager.createPlayer");
        expect(((Object) mp) == mp, "Player is Object");
        expect(mp.equals(mp), "Player.equals");
        expect(mp.toString() != null, "Player.toString");
        expect(((javax.microedition.media.Controllable) mp) == mp,
                "Player is Controllable");
        expect(((com.siemens.mp.media.Player) mp) == mp,
                "Player is Siemens Player");
        javax.microedition.media.Control mctl =
                mp.getControl("VolumeControl");
        expect(mctl != null, "Player.getControl");
        expect(mctl.toString() != null, "Control.toString");
        expect(((com.siemens.mp.media.Control) mctl) == mctl,
                "Control is Siemens Control");
        expect(((javax.microedition.media.control.VolumeControl) mctl) == mctl,
                "Control is VolumeControl");
        expect(((com.siemens.mp.media.control.VolumeControl) mctl) == mctl,
                "Control is Siemens VolumeControl");
        javax.microedition.media.control.StopTimeControl stc =
                (javax.microedition.media.control.StopTimeControl)
                        mp.getControl("StopTimeControl");
        expect(stc != null, "StopTimeControl getControl");
        expect(stc.getStopTime() ==
                javax.microedition.media.control.StopTimeControl.RESET,
                "StopTimeControl.RESET default");
        stc.setStopTime(12345L);
        expect(stc.getStopTime() == 12345L, "StopTimeControl setStopTime");
        stc.setStopTime(
                javax.microedition.media.control.StopTimeControl.RESET);
        mp.close();

        // Vodafone device control and listener interfaces.
        com.vodafone.v10.system.device.DeviceControl dc =
                com.vodafone.v10.system.device.DeviceControl
                        .getDefaultDeviceControl();
        expect(dc != null, "DeviceControl singleton");
        expect(dc == com.vodafone.v10.system.device.DeviceControl
                .getDefaultDeviceControl(), "DeviceControl same singleton");
        expect(com.vodafone.v10.system.device.DeviceControl.BATTERY == 1,
                "DeviceControl.BATTERY");
        expect(com.vodafone.v10.system.device.DeviceControl
                .EIGHT_DIRECTIONS == 6, "DeviceControl.EIGHT_DIRECTIONS");
        expect(com.vodafone.v10.system.device.MailListener.SMS == 1,
                "MailListener.SMS");
        expect(com.vodafone.v10.system.device.MailListener.WEB == 4,
                "MailListener.WEB");
        expect(dc.getDeviceState(
                com.vodafone.v10.system.device.DeviceControl.BATTERY) == 100,
                "DeviceControl battery state");
        expect(dc.getDeviceState(
                com.vodafone.v10.system.device.DeviceControl
                        .FIELD_INTENSITY) == 100,
                "DeviceControl intensity state");
        expect(dc.getDeviceState(
                com.vodafone.v10.system.device.DeviceControl.KEY_STATE) == 0,
                "DeviceControl key state");
        expect(!dc.getKeyRepeatState(1), "DeviceControl key repeat");
        expect(!dc.isDeviceActive(1), "DeviceControl isDeviceActive");
        expect(dc.setDeviceActive(
                com.vodafone.v10.system.device.DeviceControl.VIBRATION, true),
                "DeviceControl vibration");
        expect(dc.setDeviceActive(
                com.vodafone.v10.system.device.DeviceControl.BACK_LIGHT, true),
                "DeviceControl backlight");
        expect(dc.setDeviceActive(
                com.vodafone.v10.system.device.DeviceControl
                        .EIGHT_DIRECTIONS, false),
                "DeviceControl directions");
        dc.blink(0xff0000, 1, 2);
        expect(!dc.setKeyRepeatState(1, true),
                "DeviceControl setKeyRepeatState");
        com.vodafone.v10.system.device.DeviceControl.setMailListener(null);
        com.vodafone.v10.system.device.DeviceControl
                .setRingStateListener(null);
        com.vodafone.v10.system.device.DeviceControl
                .setScheduledAlarmListener(null);
        com.vodafone.v10.system.device.DeviceControl
                .setTelephonyListener(null);
        boolean badState = false;
        try {
            dc.getDeviceState(99);
        } catch (IllegalStateException expected) {
            badState = true;
        }
        expect(badState, "DeviceControl bad state");
        boolean badActive = false;
        try {
            dc.setDeviceActive(99, true);
        } catch (IllegalStateException expected) {
            badActive = true;
        }
        expect(badActive, "DeviceControl bad active");
    }

    private static final class RimListener
            implements KeyListener, TrackwheelListener, GlobalEventListener,
            Runnable {
        boolean ran;

        public boolean keyChar(char key, int status, int time) { return false; }
        public boolean keyDown(int keycode, int time) { return false; }
        public boolean keyRepeat(int keycode, int time) { return false; }
        public boolean keyStatus(int keycode, int time) { return false; }
        public boolean keyUp(int keycode, int time) { return false; }
        public boolean trackwheelClick(int status, int time) { return false; }
        public boolean trackwheelRoll(int amount, int status, int time) {
            return false;
        }
        public boolean trackwheelUnclick(int status, int time) {
            return false;
        }
        public void eventOccurred(long guid, int data0, int data1,
                                  Object object0, Object object1) {
        }
        public void run() { ran = true; }
    }

    public void run() {
        try {
            Thread.sleep(800);
        } catch (InterruptedException ignored) {
        }
        Display.getDisplay(SiemensDemoMidlet.instance).setCurrent((Canvas) null);
        SiemensDemoMidlet.instance.notifyDestroyed();
    }

    static class BlockLayer extends Layer {
        BlockLayer(int w, int h) {
            super(w, h);
        }

        public void paint(Graphics g) {
            g.setColor(0x00FF00);
            g.fillRect(getX(), getY(), getWidth(), getHeight());
        }
    }
}
