package moe.n4tsu.ash;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;
import java.util.Random;

/** Inspect the actual input_event stream with an independent ten-slot receiver. */
public final class PixelTouchTest {
    private static final PixelTouch touch = new PixelTouch();
    private static final int[] x = new int[10], y = new int[10], tracking = new int[10];
    private static final int[] owner = new int[32];
    private static final ByteBuffer pipe = ByteBuffer.wrap(touch.bytes()).order(ByteOrder.LITTLE_ENDIAN);
    private static boolean down;
    private static int reports, writes;
    private static long time = 3_321_654_987L;

    private static void check(boolean b) { if (!b) throw new AssertionError("after " + writes + " writes"); }

    private static void accept(int length) {
        check(length > 0 && length <= 24 * 66 && length % 24 == 0);
        pipe.clear().limit(length);
        int slot = -1, sync = 0;
        while (pipe.hasRemaining()) {
            check(pipe.getLong() == time / 1_000_000_000L);
            check(pipe.getLong() == time % 1_000_000_000L / 1_000L);
            int type = pipe.getShort(), code = pipe.getShort(), value = pipe.getInt();
            if (type == 3) {
                if (code == 47) { slot = value; check(slot >= 0 && slot < 10); }
                else if (code == 57) {
                    check((tracking[slot] < 0) != (value < 0));
                    check(value >= -1 && value <= 65535);
                    tracking[slot] = value;
                } else if (code == 53) x[slot] = value;
                else if (code == 54) y[slot] = value;
                else check(code == 0 || code == 1);
            } else if (type == 1) {
                check(code == 330 && (value == 1) != down);
                down = value == 1;
            } else {
                check(type == 0 && code == 0 && value == 0);
                boolean held = false;
                for (int i = 0; i < 10; i++) if (tracking[i] >= 0) {
                    held = true;
                    for (int j = 0; j < i; j++) check(tracking[j] != tracking[i]);
                }
                check(down == held);
                sync++;
                reports++;
            }
        }
        check(sync > 0);
        touch.sent();
        writes++;
    }

    private static void frame(boolean fresh, int... ids) {
        time += 8_331_234L;
        int[] next = new int[32];
        Arrays.fill(next, -1);
        touch.begin();
        for (int id : ids) touch.contact(id, id + 100, id * 3);
        int length = touch.encode(time, fresh, false);
        if (length == 0) { check(!down && ids.length == 0); return; }
        accept(length);
        check(touch.active() == down);
        for (int i = 0; i < 10; i++) if (tracking[i] >= 0) {
            int id = x[i] - 100;
            check(y[i] == id * 3 && next[id] == -1);
            next[id] = tracking[i];
            if (!fresh && owner[id] >= 0) check(owner[id] == tracking[i]);
        }
        for (int id : ids) check(next[id] != -1);
        int actual = 0;
        for (int token : next) if (token != -1) actual++;
        check(actual == ids.length);
        System.arraycopy(next, 0, owner, 0, next.length);
    }

    public static void main(String[] args) {
        Arrays.fill(tracking, -1);
        Arrays.fill(owner, -1);
        frame(true, 29);
        touch.begin();
        touch.contact(29, 129, 87);
        check(touch.encode(time + 1_000_000, false, true) == 0);
        frame(false, 3, 29);
        frame(false, 29, 3);
        frame(false, 3);
        // A failed nonblocking release must be emitted again.
        touch.begin();
        check(touch.encode(time, false, false) > 0);
        check(touch.active());
        frame(false);
        frame(true, 0,1,2,3,4,5,6,7,8,9);
        int prior = reports;
        frame(true, 31,30,29,28,27,26,25,24,23,22);
        check(reports == prior + 2);
        frame(false);

        // Keep one contact held while the tracking counter wraps.
        frame(true, 31);
        for (int i = 0; i < 70_000; i++) frame(false, 31, i % 30);
        frame(false);
        Random rng = new Random(7);
        for (int i = 0; i < 30_000; i++) {
            int[] ids = new int[rng.nextInt(11)];
            int bits = 0;
            for (int j = 0; j < ids.length; j++) {
                int id;
                do { id = rng.nextInt(32); } while ((bits & (1 << id)) != 0);
                ids[j] = id;
                bits |= 1 << id;
            }
            frame(!down || (i % 37 == 0), ids);
        }
        frame(false);
        check(!down);
        System.out.println("Pixel touch: 100000 updates, " + reports +
                " reports, pointer reordering, interrupted gestures, retry and wrap OK");
    }
}
