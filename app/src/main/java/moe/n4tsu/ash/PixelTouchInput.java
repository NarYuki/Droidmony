package moe.n4tsu.ash;

import android.os.Handler;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.view.MotionEvent;

import java.io.FileDescriptor;
import java.io.InterruptedIOException;
import java.util.function.Supplier;

final class PixelTouchInput {
    private final Handler h;
    private final Supplier<FileDescriptor> input;

    PixelTouchInput(Handler handler, Supplier<FileDescriptor> device) {
        h = handler;
        input = device;
    }

    private final PixelTouch contacts = new PixelTouch();
    private FileDescriptor contactDevice;
    private int releaseRetries;
    private final Runnable retryRelease = this::releaseContacts;

    private void sendContacts(long time, boolean initial, boolean move, boolean finish) {
        int bytes = contacts.encode(time, initial, move);
        if (bytes == 0) return;
        try {
            if (Os.write(contactDevice, contacts.bytes(), 0, bytes) == bytes) contacts.sent();
        } catch (ErrnoException e) {
            // Nonblocking pipe. Motion can be superseded by the next sample.
            // Retry a final release for a bounded time without blocking input.
            if (finish && e.errno == OsConstants.EAGAIN && releaseRetries < 6) {
                releaseRetries++;
                h.postDelayed(retryRelease, 8);
            }
        } catch (InterruptedIOException ignored) { }
    }

    private void releaseContacts() {
        if (contactDevice != null && contactDevice == input.get() && contacts.active()) {
            contacts.begin();
            sendContacts(System.nanoTime(), false, false, true);
        }
    }

    private void cancelRetry() {
        if (releaseRetries != 0) {
            h.removeCallbacks(retryRelease);
            releaseRetries = 0;
        }
    }

    void cancel() {
        cancelRetry();
        releaseContacts();
    }

    boolean send(PixelPanel panel, int width, int height, MotionEvent event, long time) {
        return send(null, panel, width, height, event, time);
    }

    boolean send(droidmony.Panel mapped, PixelPanel panel, int width, int height, MotionEvent event, long time) {
        cancelRetry();
        int action = event.getActionMasked();
        FileDescriptor fd = input.get();
        if (contactDevice != fd) {
            contacts.reset();
            contactDevice = fd;
        }
        if (fd == null) return true;
        contacts.begin();
        boolean finish = action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL;
        if (!finish) {
            int lift = action == MotionEvent.ACTION_POINTER_UP ? event.getActionIndex() : -1;
            for (int i = 0; i < event.getPointerCount(); i++) {
                if (i == lift) continue;
                int x = mapped != null ? mapped.x(event.getX(i), event.getY(i))
                        : PixelPanel.point(event.getX(i), width, panel.width);
                int y = mapped != null ? mapped.y(event.getX(i), event.getY(i))
                        : PixelPanel.point(event.getY(i), height, panel.height);
                contacts.contact(event.getPointerId(i), x, y);
            }
        }
        sendContacts(time, action == MotionEvent.ACTION_DOWN, action == MotionEvent.ACTION_MOVE, finish);
        return true;
    }
}
