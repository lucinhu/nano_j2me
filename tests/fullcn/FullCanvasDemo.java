import com.hellomoto.fullscreen.FullCn;
import com.nokia.mid.ui.FullCanvas;
import javax.microedition.lcdui.Graphics;

public class FullCanvasDemo extends FullCanvas {
    public FullCanvasDemo() {
        super();
    }

    protected void paint(Graphics g) {
    }

    public static void main(String[] args) {
        FullCanvasDemo c = new FullCanvasDemo();
        if (!(c instanceof FullCn)) {
            System.out.println("OVERRIDE-FAIL not-FullCn");
            throw new RuntimeException("FullCanvas not overridden");
        }
        if (c.getWidth() != 176 || c.getHeight() != 220) {
            System.out.println("OVERRIDE-FAIL dimensions");
            throw new RuntimeException("wrong FullCn dimensions");
        }
        Class fc = FullCanvas.class;
        if (!fc.getSuperclass().getName()
                .equals("com.hellomoto.fullscreen.FullCn")) {
            System.out.println("OVERRIDE-FAIL superclass");
            throw new RuntimeException("wrong FullCanvas superclass");
        }
        System.out.println("OVERRIDE-OK");
    }
}
