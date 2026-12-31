package moe.n4tsu.ash;

import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.view.InputDevice;
import android.view.MotionEvent;

import java.io.FileDescriptor;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;

/** Synthetic MotionEvents and a private pipe. No Android input injection. */
final class TouchInputCheck {
    private final PixelPanel panel = PixelPanel.full(1008, 2244, 1344, 2992);
    private final byte[] data = new byte[4096];
    private final FileDescriptor[] pipe;
    private final PixelTouchInput input;
    private final int[] tracks = {-1, -1}, px = new int[2], py = new int[2];
    private final long now = SystemClock.uptimeMillis();
    private boolean held;
    private droidmony.Panel mapped;

    private TouchInputCheck(FileDescriptor[] pipe, Handler handler) {
        this.pipe = pipe;
        input = new PixelTouchInput(handler, () -> pipe[1]);
    }

    private void event(int action, int... contacts) {
        int count = contacts.length / 3;
        MotionEvent.PointerProperties[] props = new MotionEvent.PointerProperties[count];
        MotionEvent.PointerCoords[] coords = new MotionEvent.PointerCoords[count];
        for (int i = 0; i < count; i++) {
            props[i] = new MotionEvent.PointerProperties();
            props[i].id = contacts[3 * i];
            props[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            coords[i] = new MotionEvent.PointerCoords();
            coords[i].x = contacts[3 * i + 1];
            coords[i].y = contacts[3 * i + 2];
        }
        MotionEvent e = MotionEvent.obtain(now, SystemClock.uptimeMillis(), action,
                count, props, coords, 0, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0);
        try {
            input.send(mapped, panel, 1008, 2244, e, System.nanoTime());
        } finally {
            e.recycle();
        }
    }

    private static void require(boolean ok) throws IOException {
        if (!ok) throw new IOException("touch report mismatch");
    }

    private void receive() throws Exception {
        int bytes = Os.read(pipe[0], data, 0, data.length);
        require(bytes > 0 && bytes % 24 == 0);
        ByteBuffer packet = ByteBuffer.wrap(data, 0, bytes).order(ByteOrder.LITTLE_ENDIAN);
        int slot = -1, sync = 0;
        while (packet.hasRemaining()) {
            packet.getLong(); packet.getLong();
            int type = packet.getShort(), code = packet.getShort(), value = packet.getInt();
            if (type == 3 && code == 47) slot = value;
            if (type == 3 && code == 57) tracks[slot] = value;
            if (type == 3 && code == 53) px[slot] = value;
            if (type == 3 && code == 54) py[slot] = value;
            if (type == 1 && code == 330) held = value != 0;
            if (type == 0 && code == 0) sync++;
        }
        require(sync == 1);
    }

    private void start() throws Exception {
        event(MotionEvent.ACTION_DOWN, 27, 1007, 2243);
        receive();
        int first = tracks[0];
        require(first >= 0 && held && px[0] == 1343 && py[0] == 2991);
        event(MotionEvent.ACTION_POINTER_DOWN | (1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT),
                27, 1007, 2243, 1, 3, 3);
        receive();
        int second = tracks[1];
        require(second >= 0 && second != first);
        // Reverse array order and pinch towards the centre.
        event(MotionEvent.ACTION_MOVE, 1, 252, 561, 27, 756, 1683);
        receive();
        require(px[0] == 1008 && py[0] == 2244 && px[1] == 336 && py[1] == 748);
        require(tracks[0] == first && tracks[1] == second);
        event(MotionEvent.ACTION_POINTER_UP, 1, 252, 561, 27, 756, 1683);
        receive();
        require(tracks[1] == -1 && tracks[0] == first && held);
        input.cancel();
        receive();
        require(tracks[0] == -1 && !held);
        // A quarter turn of the window leaves the guest's axes in portrait.
        mapped = new droidmony.Panel(1344, 2992, 2244, 1008, 1);
        event(MotionEvent.ACTION_DOWN, 15, 561, 252);
        receive();
        require(px[0] == 1007 && py[0] == 748 && held);
        event(MotionEvent.ACTION_UP, 15, 561, 252);
        receive();
        require(tracks[0] == -1 && !held);
        mapped = null;
        event(MotionEvent.ACTION_DOWN, 15, 504, 1122);
        receive();
        require(px[0] == 672 && py[0] == 1496 && held);
        // Saturate the FIFO for the final UP, then drain it before
        // yielding to the Handler so the retry has space to complete.
        int filled = 0;
        try {
            while (filled < 8 * 1024 * 1024) filled += Os.write(pipe[1], data, 0, data.length);
            throw new IOException("pipe did not fill");
        } catch (ErrnoException expected) {
            require(expected.errno == OsConstants.EAGAIN && filled > 0);
        }
        event(MotionEvent.ACTION_UP, 15, 504, 1122);
        while (filled > 0) filled -= Os.read(pipe[0], data, 0, Math.min(data.length, filled));
    }

    static void run() throws Exception {
        HandlerThread thread = new HandlerThread("TouchCheck");
        FileDescriptor[] pipe = Os.pipe();
        try {
            for (FileDescriptor fd : pipe) Os.fcntlInt(fd, OsConstants.F_SETFL, OsConstants.O_NONBLOCK);
            thread.start();
            Handler handler = new Handler(thread.getLooper());
            TouchInputCheck check = new TouchInputCheck(pipe, handler);
            FutureTask<Void> first = new FutureTask<>(() -> { check.start(); return null; });
            handler.post(first);
            first.get(3, TimeUnit.SECONDS);
            FutureTask<Void> last = new FutureTask<>(() -> {
                check.receive();
                require(!check.held && check.tracks[0] == -1);
                return null;
            });
            handler.postDelayed(last, 90);
            last.get(3, TimeUnit.SECONDS);
        } finally {
            thread.quit();
            thread.join(1000);
            Os.close(pipe[0]);
            Os.close(pipe[1]);
        }
    }
}
