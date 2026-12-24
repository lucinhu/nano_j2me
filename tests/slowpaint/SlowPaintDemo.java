import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.midlet.MIDlet;

/**
 * A paint() that takes several scheduler quanta to finish.
 *
 * The libretro port advances the VM clock once per retro_run(), and the
 * scheduler pump used to call port_idle() after every quantum while a native
 * call was parked.  A title that loads inside paint() therefore advanced one
 * quantum per displayed frame.  This fixture paints green only after a long
 * loop, so a frontend that runs a few dozen frames sees either green (the
 * pump kept working) or black (it handed the host back after each quantum).
 */
public class SlowPaintDemo extends MIDlet {

    public void startApp() {
        Display.getDisplay(this).setCurrent(new SlowCanvas());
    }

    public void pauseApp() {
    }

    public void destroyApp(boolean unconditional) {
    }

    static class SlowCanvas extends Canvas {
        static volatile int result;

        protected void paint(Graphics g) {
            int sum = 0;
            for (int i = 0; i < 2000000; i++) {
                sum += i;
            }
            result = sum;
            g.setColor(0x00FF00);
            g.fillRect(0, 0, getWidth(), getHeight());
        }
    }
}
