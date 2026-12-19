import javax.bluetooth.LocalDevice;
import javax.microedition.io.Connector;
import javax.microedition.io.HttpConnection;
import javax.microedition.io.SocketConnection;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Graphics;
import javax.microedition.midlet.MIDlet;
import javax.microedition.sensor.SensorConnection;
import javax.microedition.sensor.SensorInfo;
import javax.microedition.sensor.SensorManager;

/** Run by check_libretro_devices.py with local-only endpoints in the JAD. */
public class PortDemo extends MIDlet {
    static final class Screen extends Canvas {
        protected void paint(Graphics g) {
            g.setColor(0x3377dd);
            g.fillRect(0, 0, getWidth(), getHeight());
        }
    }

    private void sample(String quantity) {
        try {
            SensorInfo[] list = SensorManager.findSensors(quantity);
            if (list.length == 0) {
                System.out.println("PORT " + quantity + "=absent");
                return;
            }
            SensorConnection c = SensorManager.getSensorConnection(list[0]);
            double[] v = c.getData(1)[0].getDoubleValues();
            System.out.println("PORT " + quantity + "=" + (int)(v[0] * 1000));
            c.close();
        } catch (Throwable t) {
            System.out.println("PORT sensor error " + t);
        }
    }

    public void startApp() {
        Display display = Display.getDisplay(this);
        display.setCurrent(new Screen());
        System.out.println("PORT property=" + getAppProperty("Probe-Value") + "/" +
                           getAppProperty("Probe-Manifest"));
        sample("acceleration");
        sample("angular_velocity");
        sample("luminance");
        try {
            LocalDevice device = LocalDevice.getLocalDevice();
            System.out.println("PORT radio=" + (device.getBluetoothAddress().length() == 12));
        } catch (Throwable t) {
            System.out.println("PORT radio=absent");
        }
        String port = getAppProperty("Probe-Port");
        if (port != null) {
            try {
                HttpConnection h = (HttpConnection)Connector.open("http://127.0.0.1:" + port + "/");
                System.out.println("PORT http=" + h.getResponseCode() + "/" + h.openInputStream().read());
                h.close();
                if ("yes".equals(getAppProperty("Probe-Reuse"))) {
                    h = (HttpConnection)Connector.open("http://127.0.0.1:" + port + "/second");
                    System.out.println("PORT reuse=" + h.getResponseCode() + "/" + h.openInputStream().read());
                    h.close();
                }
            } catch (Throwable t) {
                System.out.println("PORT http=failed " + t);
            }
            try {
                SocketConnection c = (SocketConnection)Connector.open("socket://127.0.0.1:" + port);
                c.openOutputStream().write(90);
                System.out.println("PORT tcp=" + c.openInputStream().read());
                c.close();
            } catch (Throwable t) {
                System.out.println("PORT tcp=failed " + t);
            }
        }
        display.vibrate(1000);
    }

    public void pauseApp() {}
    public void destroyApp(boolean unconditional) {}
}
