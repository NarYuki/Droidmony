package moe.n4tsu.ash;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;

/**
 * Convert the current Android contacts to the guest's ten type-B slots.
 * Pointer identifiers survive a reordering of the array, and can exceed nine.
 * All calls are on the input thread. Only a successful FIFO write commits
 * the pending assignment, so a dropped release can be retried safely.
 */
final class PixelTouch {
    static final int LIMIT = 10;
    private static final int SLOT = 0x2f, TRACKING = 0x39, X = 0x35, Y = 0x36;
    private static final int NONE = -1;
    private final int[] ids = new int[LIMIT], xs = new int[LIMIT], ys = new int[LIMIT];
    private int[] slots = new int[LIMIT], next = new int[LIMIT];
    // At most 22 events to close an interrupted gesture followed by
    // 44 to start a new one. A whole report fits in one atomic pipe write.
    private final ByteBuffer packet = ByteBuffer.allocate(24 * 66).order(ByteOrder.LITTLE_ENDIAN);
    private long time, lastTime;
    private int count, active, serial, lastX, lastY;

    PixelTouch() { reset(); }

    void reset() {
        Arrays.fill(slots, NONE);
        active = 0;
        lastTime = 0;
        begin();
    }

    boolean active() { return active != 0; }

    void begin() { count = 0; }

    void contact(int id, int x, int y) {
        if (id < 0 || count == LIMIT || index(ids, count, id) != NONE) return;
        ids[count] = id;
        xs[count] = x;
        ys[count++] = y;
    }

    private static int index(int[] list, int length, int value) {
        for (int i = 0; i < length; i++) if (list[i] == value) return i;
        return NONE;
    }

    private void put(int type, int code, int value) {
        packet.putLong(time / 1_000_000_000L).putLong(time % 1_000_000_000L / 1_000L)
                .putShort((short) type).putShort((short) code).putInt(value);
    }

    private void release(int slot) {
        put(3, SLOT, slot);
        put(3, TRACKING, NONE);
    }

    int encode(long ns, boolean initial, boolean move) {
        if (!active() && count == 0) return 0;
        if (move && !initial && count == 1 && active == 1 && ns >= lastTime &&
                ns - lastTime < 8_000_000L && xs[0] == lastX && ys[0] == lastY &&
                index(slots, LIMIT, ids[0]) != NONE) return 0;

        time = ns;
        packet.clear();
        int before = active;
        Arrays.fill(next, NONE);
        for (int slot = 0; slot < LIMIT; slot++) {
            int id = slots[slot];
            if (id == NONE) continue;
            if (initial || index(ids, count, id) == NONE) release(slot);
            else next[slot] = id;
        }
        if (initial && before != 0) {
            put(1, 0x14a, 0);
            put(0, 0, 0);
            before = 0;
        }
        for (int i = 0; i < count; i++) {
            int slot = index(next, LIMIT, ids[i]);
            boolean fresh = slot == NONE;
            if (fresh) {
                slot = index(next, LIMIT, NONE);
                next[slot] = ids[i];
            }
            put(3, SLOT, slot);
            // Keep live contacts distinct even if the 16-bit counter wraps.
            if (fresh) put(3, TRACKING, ((++serial & 0xfff) << 4) | slot);
            put(3, X, xs[i]);
            put(3, Y, ys[i]);
            if (i == 0) {
                put(3, 0, xs[i]);
                put(3, 1, ys[i]);
            }
        }
        if ((before == 0) != (count == 0)) put(1, 0x14a, count == 0 ? 0 : 1);
        put(0, 0, 0);
        return packet.position();
    }

    byte[] bytes() { return packet.array(); }

    void sent() {
        int[] old = slots;
        slots = next;
        next = old;
        active = count;
        if (count == 1) {
            lastX = xs[0];
            lastY = ys[0];
            lastTime = time;
        } else lastTime = 0;
    }
}
