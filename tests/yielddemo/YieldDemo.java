import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.midlet.MIDlet;

/**
 * Thread.yield() used as a clock wait, which is the shape several titles ship.
 *
 * A handset lets a thread poll `while (deadline > now) Thread.yield();` and the
 * scheduler still gives the paint thread its share, so the loop looks harmless
 * to the title's author.  傲世三国志－群雄争霸_5633 runs exactly this with a 70 ms
 * deadline from its game thread.  A cooperative VM that returns immediately
 * from yield() keeps that thread runnable for the whole wait, which means the
 * scheduler splits every frame's bytecode quanta between a thread that only
 * reads the clock and the thread that draws: at 8x the frame cost 24.3 ms of
 * which the drawing was 6.1 ms, and no amount of graphics work moved the frame
 * rate.
 *
 * The runtime therefore paces a yield spin (NJ_YIELD_SPIN_LIMIT yields inside
 * one display frame, then a 1 ms park) instead of turning it into a million
 * native calls per frame.  This fixture is the regression: the game thread
 * polls the clock for the whole run, and the checker requires
 *
 *   - the loop to keep running and the screen to keep being drawn (pacing must
 *     not strand a thread: a parked spinner is woken by the next frame), and
 *   - the spin count per presented frame to stay bounded (unpaced, this loop
 *     runs millions of iterations between two frames).
 *
 * paint() prints one line per frame with the counts, so the checker can read
 * the spin rate without depending on wall-clock timing.
 */
public class YieldDemo extends MIDlet {

    static volatile boolean stop;
    static volatile long spins;
    static volatile int paints;
    static DemoCanvas canvas;

    public void startApp() {
        canvas = new DemoCanvas();
        Display.getDisplay(this).setCurrent(canvas);

        Thread game = new Thread(new Runnable() {
            public void run() {
                while (!stop) {
                    long deadline = System.currentTimeMillis() + 70;
                    canvas.repaint();
                    while (System.currentTimeMillis() < deadline) {
                        spins++;
                        Thread.yield();
                    }
                }
            }
        });
        game.start();
    }

    public void pauseApp() {
    }

    public void destroyApp(boolean unconditional) {
        stop = true;
    }

    /**
     * Paints a red screen and reports the counters.  The red block is what the
     * checker looks for in the last presented frame: a title whose spin starved
     * the paint thread, or a parked thread that was never woken, ends with a
     * frame the game never drew.
     */
    static class DemoCanvas extends Canvas {

        protected void paint(Graphics g) {
            paints++;
            int w = getWidth();
            int h = getHeight();
            g.setColor(0xFF0000);
            g.fillRect(0, 0, w, h);
            System.out.println("YIELD frame=" + paints + " spins=" + spins);
        }
    }
}
