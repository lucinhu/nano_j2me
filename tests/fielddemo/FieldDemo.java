/*
 * FieldDemo - a static field that hides an instance field of the same name.
 *
 * This is the shape 疯狂农场2_2375 uses, and it took the title's screen away:
 * its class h declares `static Vector b` while its superclass j declares an
 * instance `Vector b`, so resolving the Fieldref `h.b:Ljava/util/Vector;` by
 * asking for an instance field first walked straight past h's own field,
 * found j's, and linked a getstatic/putstatic to an instance offset.  A
 * getstatic then read the field off a NULL receiver and a putstatic dropped
 * the value on the floor - both silently - so a Vector the constructor had
 * just stored read back as null and the next addElement() threw
 * NullPointerException somewhere else entirely.
 *
 * javac will not let one class declare two fields with the same name, so the
 * same-class half of that case (h also has `boolean b` and `int b` next to the
 * Vector) cannot be written here; the fixture covers the part that can be
 * expressed and that the runtime got wrong.
 *
 * The MIDlet reports what it sees instead of asserting, so the same jar can be
 * run anywhere and the check script owns the expectations.
 */
import javax.microedition.midlet.MIDlet;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Form;
import java.util.Vector;

class FieldParent {
    /* Instance field: same name, same descriptor as the child's static one. */
    Vector b = new Vector();
}

class FieldChild extends FieldParent {
    /* Static field hiding the parent's instance field. */
    static Vector b;

    static void seed()
    {
        b = new Vector();
        b.addElement("first");
    }

    static String peek()
    {
        if (b == null) {
            return "null";
        }
        return b.size() + ":" + (String) b.elementAt(0);
    }
}

/* These two methods use the same CP indices under javac, but different
 * numeric constants and instance layouts. Alternate calls in one interpreter
 * activation and check the guard slot outside the methods as well. */
class FieldCounterA {
    int value;
    int step() { return value += 100003; }
}

class FieldCounterB {
    int guard, value;
    int step() { return value += 200003; }
}

/* Exercise local aliasing, guarded array operations and side exits. */
class LoopChecks {
    static int narrow(int n) {
        short[] samples = new short[32];
        char[] pixels = new char[32];
        int sum = 0, i = 0;
        do {
            int j = i & 31;
            samples[j] = (short)(i * 37393);
            pixels[j] = (char)-samples[j];
            sum += samples[j] * 3 + pixels[j] % 157;
            ++i;
        } while (i < n);
        return sum;
    }

    static int switchRow(int[] a, int[] b) {
        int[] current = a;
        int sum = 0;
        try {
            for (int i = 0; i < 64; ++i) {
                if (i == 19) current = b;
                sum += i;
                current[i] = sum;
            }
        } catch (ArrayIndexOutOfBoundsException ex) {
            return sum + a[18] + b[20];
        }
        return -1;
    }

    static int divide(int numerator, int denominator) {
        int total = 0, i = 35;
        try {
            do {
                total ^= numerator / denominator;
                total += numerator % denominator;
                ++denominator;
                --i;
            } while (i != 0);
        } catch (ArithmeticException ex) {
            return total ^ i;
        }
        return 0;
    }

    static String check() {
        return narrow(9000) + "/" + switchRow(new int[64], new int[21])
               + "/" + divide(0x80000000, -17);
    }
}

public class FieldDemo extends MIDlet {
    /* A failed store must preserve earlier statements. Replaying the
     * preceding addition, or dropping the partial sum, changes the result. */
    static int fill(int[] values) {
        int sum = 0;
        try {
            for (int i = 0; i < 128; ++i) {
                if ((i & 1) == 0) sum += i;
                else sum -= i;
                values[i] = sum;
            }
        } catch (ArrayIndexOutOfBoundsException ex) {
            return -sum;
        }
        return sum;
    }

    public void startApp()
    {
        String before = FieldChild.peek();
        FieldChild.seed();
        String after = FieldChild.peek();

        /* A second round trip, to catch a read that only works because the
         * value happened to sit in the slot the first write went to. */
        FieldChild.b.addElement("second");
        String grown = FieldChild.peek();

        System.out.println("FIELD before=" + before + " after=" + after
                           + " grown=" + grown);

        FieldCounterA a = new FieldCounterA();
        FieldCounterB b = new FieldCounterB();
        b.guard = 97;
        for (int i = 0; i < 5; ++i) {
            a.step();
            b.step();
        }
        System.out.println("COUNTERS a=" + a.value + " b=" + b.value + " guard=" + b.guard);

        int[] shortArray = new int[17];
        int[] fullArray = new int[128];
        System.out.println("LOOP short=" + fill(shortArray) + "/" + shortArray[16]
                           + " full=" + fill(fullArray) + "/" + fullArray[127]);

        System.out.println("LOOP_CHECKS " + LoopChecks.check());

        Form f = new Form("FieldDemo");
        f.append("static field");
        Display.getDisplay(this).setCurrent(f);
    }

    public void pauseApp() { }

    public void destroyApp(boolean unconditional) { }
}
