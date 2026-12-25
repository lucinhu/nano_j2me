import com.nokia.mid.ui.FullCanvas;
import javax.microedition.lcdui.Graphics;

public class BuiltinProbe extends FullCanvas {
    public BuiltinProbe() {
        super();
    }

    protected void paint(Graphics g) {
    }

    public static void main(String[] args) {
        Class fc = FullCanvas.class;
        if (!fc.getSuperclass().getName()
                .equals("javax.microedition.lcdui.Canvas")) {
            System.out.println("BUILTIN-FAIL shadowed");
            throw new RuntimeException("built-in FullCanvas shadowed");
        }
        System.out.println("BUILTIN-OK");
    }
}
