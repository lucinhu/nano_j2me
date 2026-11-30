/*
 * A midlet whose picture changes over time, so a screenshot taken twice can
 * tell a live display from a frozen one.
 *
 * Every 100 ms the worker bumps `phase` and calls repaint(); paint() fills the
 * whole canvas with a colour derived from the phase.  Two screenshots a few
 * hundred milliseconds apart therefore differ whenever frames reach the
 * screen, and are byte-identical when the presenter keeps showing one stale
 * frame (the shape of the FSR2/Vulkan resident gap).
 */
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.midlet.MIDlet;

public class FlashDemo extends MIDlet {

    static volatile int phase;
    static volatile int stopped;

    public void startApp() {
        final Canvas canvas = new FlashCanvas();
        Display.getDisplay(this).setCurrent(canvas);
        Thread worker = new Thread(new Runnable() {
            public void run() {
                for (int i = 0; i < 3000 && stopped == 0; i++) {
                    phase = i;
                    canvas.repaint();
                    try {
                        Thread.sleep(100);
                    } catch (InterruptedException e) {
                        break;
                    }
                }
            }
        });
        worker.start();
    }

    public void pauseApp() {
    }

    public void destroyApp(boolean unconditional) {
        stopped = 1;
    }

    static class FlashCanvas extends Canvas {
        static int paints;

        protected void paint(javax.microedition.lcdui.Graphics g) {
            paints++;
            int p = phase;
            int colour = 0x101010 * (1 + (p % 8));
            int w = getWidth();
            int h = getHeight();
            g.setColor(colour);
            g.fillRect(0, 0, w, h);
            /* A white bar whose position also moves, so a presenter that blits
             * only part of the frame is visible as well. */
            g.setColor(0xFFFFFF);
            g.fillRect((p * 7) % (w - 8), 0, 8, h);
        }
    }
}
