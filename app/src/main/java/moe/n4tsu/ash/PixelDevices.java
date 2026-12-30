package moe.n4tsu.ash;

import android.app.KeyguardManager;
import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.net.Credentials;
import android.net.LocalServerSocket;
import android.net.LocalSocket;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.os.Process;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructTimeval;
import android.view.HapticFeedbackConstants;
import android.view.View;

import java.io.BufferedReader;
import java.io.Closeable;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.StandardOpenOption;
import java.util.Locale;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Optional foreground motion, satellite fixes and UI feedback for the Pura phone guest.
 * No samples are logged, buffered for playback or sent over a network. */
final class PixelDevices implements Closeable {
    private static final int MAGIC = 0x32584450;
    private static final int[] IDS = {1, 2, 257, 258, 262, 5, 6, 8, 12, 259};
    private static final int[] TYPES = {
        Sensor.TYPE_ACCELEROMETER, Sensor.TYPE_GYROSCOPE,
        Sensor.TYPE_GRAVITY, Sensor.TYPE_LINEAR_ACCELERATION, Sensor.TYPE_GAME_ROTATION_VECTOR,
        Sensor.TYPE_LIGHT, Sensor.TYPE_MAGNETIC_FIELD, Sensor.TYPE_PRESSURE, Sensor.TYPE_PROXIMITY,
        Sensor.TYPE_ROTATION_VECTOR
    };
    private final String prefix;
    private final PowerManager power;
    private final KeyguardManager keyguard;
    private Motion motion;
    private Receiver receiver;
    private Touch touch;
    private volatile View foreground;
    private volatile boolean awake, closed;

    // The paths and host IDs must belong to the firmware in this container.
    // Never import command arguments, permissions or capabilities from it.
    private static JSONObject service(File root, JSONArray hosts, String host, String id, String driver)
            throws JSONException {
        if (!PixelGraphics.knownService(new File(root, "vendor/lib64/" + driver))) return null;
        for (int i = 0; i < hosts.length(); i++) {
            JSONObject entry = hosts.optJSONObject(i);
            if (entry == null || !host.equals(entry.optString("name"))) continue;
            JSONArray p = entry.optJSONArray("path");
            String[] args = {"/vendor/bin/hdf_devhost", "-i", id, "-n", host};
            if (p == null || p.length() != args.length) continue;
            for (int j = 0; j < args.length; j++) if (!args[j].equals(p.optString(j))) return null;
            return new JSONObject().put("name", host).put("path", new JSONArray(args))
                    .put("uid", host).put("gid", new JSONArray().put(host))
                    .put("secon", "u:r:" + host + ":s0");
        }
        return null;
    }

    private PixelDevices(Context context, long instance) {
        prefix = String.format(Locale.ROOT, "m%08x/dev/unix/socket/msh", (int)(instance >>> 32));
        power = context.getSystemService(PowerManager.class);
        keyguard = context.getSystemService(KeyguardManager.class);
    }

    static PixelDevices start(Context context, File root, long instance, boolean sensors, boolean environment,
            boolean haptics, PixelLocation.Source gps) throws IOException {
        File target = new File(root, "vendor/etc/init/msh.devices.cfg");
        String empty = "{\"jobs\":[],\"services\":[]}";
        // Clear the last boot's choices before trying to open any endpoints.
        write(target, empty);
        if (!sensors && !environment && !haptics && gps == null) return null;
        PixelDevices devices = new PixelDevices(context, instance);
        try {
            File cfg = new File(root, "chip_prod/etc/init.hw/hdf_devhost.cfg");
            if (!cfg.isFile() || cfg.length() > 262144) return null;
            JSONArray hosts = new JSONObject(new String(Files.readAllBytes(cfg.toPath()),
                    java.nio.charset.StandardCharsets.UTF_8)).getJSONArray("services");
            JSONArray active = new JSONArray();
            JSONObject sensor = (sensors || environment) ? service(root, hosts, "sensor_host", "12",
                    "libsensor_interface_service_3.1.z.so") : null;
            JSONObject vibrator = haptics ? service(root, hosts, "vibrator_host", "13",
                    "libvibrator_interface_service_2.0.z.so") : null;
            JSONObject location = gps != null && gps.allowed() ? service(root, hosts, "location_host", "17",
                    "libgnss_interface_service_2.0.z.so") : null;
            if (sensor != null) {
                devices.motion = devices.new Motion(context.getSystemService(SensorManager.class), sensors, environment);
                devices.motion.startServer();
                active.put(sensor);
            }
            if (vibrator != null) {
                devices.touch = devices.new Touch();
                devices.touch.startServer();
                active.put(vibrator);
            }
            if (location != null) {
                devices.receiver = devices.new Receiver(gps);
                devices.receiver.startServer();
                active.put(location);
            }
            if (active.length() != 0) {
                write(target, new JSONObject().put("jobs", new JSONArray())
                        .put("services", active).toString());
                return devices;
            }
        } catch (IOException | JSONException | RuntimeException ignored) {
            devices.close();
            write(target, empty);
        }
        android.util.Log.w("msh", "Pixel device service unavailable");
        return null;
    }

    private static void write(File target, String data) throws IOException {
        Files.write(target.toPath(), data.getBytes(java.nio.charset.StandardCharsets.UTF_8),
                StandardOpenOption.WRITE, StandardOpenOption.TRUNCATE_EXISTING, LinkOption.NOFOLLOW_LINKS);
    }

    // Android's lifecycle and the guest's display are independent.
    void visible(View view) {
        if (view == foreground) return;
        foreground = view;
        if (motion != null) motion.refresh();
        if (receiver != null) receiver.refresh();
    }

    void awake(boolean on) {
        if (on == awake) return;
        awake = on;
        if (motion != null) motion.refresh();
        if (receiver != null) receiver.refresh();
    }

    private boolean active() {
        return !closed && awake && foreground != null && power != null && power.isInteractive()
                && keyguard != null && !keyguard.isKeyguardLocked();
    }

    @Override public void close() {
        closed = true;
        foreground = null;
        if (motion != null) motion.close();
        if (receiver != null) receiver.close();
        if (touch != null) touch.close();
    }

    private static ByteBuffer buffer(int size) {
        return ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN);
    }

    private abstract class Endpoint implements Closeable {
        private final String host;
        private final LocalServerSocket listener;
        volatile LocalSocket peer;
        final ByteBuffer offer = buffer(8 + IDS.length * 20).putInt(MAGIC);

        Endpoint(String suffix, String name) throws IOException {
            host = name;
            listener = new LocalServerSocket(prefix + suffix);
        }

        void startServer() {
            new Thread(this::serve, "Pixel-" + host).start();
        }

        private boolean matches(LocalSocket socket) throws IOException {
            Credentials who = socket.getPeerCredentials();
            if (who == null || who.getUid() != Process.myUid() || who.getPid() <= 0) return false;
            try (BufferedReader r = new BufferedReader(new FileReader("/proc/" + who.getPid() + "/comm"))) {
                return host.equals(r.readLine());
            }
        }

        private void serve() {
            ByteBuffer request = buffer(16);
            while (!closed) {
                LocalSocket socket;
                try {
                    socket = listener.accept();
                } catch (IOException ex) {
                    break;
                }
                try (LocalSocket client = socket) {
                    if (closed || !matches(client)) continue;
                    peer = client;
                    if (closed) break;
                    Os.setsockoptTimeval(client.getFileDescriptor(), OsConstants.SOL_SOCKET,
                            OsConstants.SO_SNDTIMEO, StructTimeval.fromMillis(8));
                    client.getOutputStream().write(offer.array());
                    DataInputStream stream = new DataInputStream(client.getInputStream());
                    while (!closed) {
                        stream.readFully(request.array());
                        if (request.getInt(0) != MAGIC || request.getInt(12) != 0) break;
                        request(client, request.getInt(4), request.getInt(8));
                    }
                } catch (IOException | ErrnoException | RuntimeException ignored) {
                    // A restarted driver can reconnect. Never replay its old request.
                } finally {
                    peer = null;
                    disconnected(socket);
                }
            }
        }

        abstract void request(LocalSocket client, int id, int value);
        abstract void disconnected(LocalSocket client);

        @Override public void close() {
            try {
                Os.shutdown(listener.getFileDescriptor(), OsConstants.SHUT_RDWR);
            } catch (ErrnoException | RuntimeException ignored) { }
            try { listener.close(); } catch (IOException ignored) { }
            LocalSocket socket = peer;
            if (socket != null) {
                try { socket.shutdownInput(); } catch (IOException ignored) { }
            }
        }
    }

    // A virtual sensor is advertised only when its inputs are enabled.
    static boolean offered(int id, boolean motion, boolean environment) {
        return switch (id) {
            case 1, 2, 257, 258, 262 -> motion;
            case 5, 6, 8, 12 -> environment;
            case 259 -> motion && environment;
            default -> false;
        };
    }

    // Shape the Android values for the OHOS SensorEvent data union. The
    // packet is fixed size, the payload passed to HDI uses just count floats.
    static boolean sensorPacket(ByteBuffer packet, float[] quaternion, int id, long stamp,
            float[] values, int accuracy) {
        if (stamp <= 0 || values == null || values.length == 0) return false;
        float x = values[0], y = 0, z = 0, w = 0;
        int count;
        switch (id) {
            case 8, 12 -> {
                if (x < 0 || !Float.isFinite(x)) return false;
                if (id == 12 && x > 0) x = 1;
                count = 1;
            }
            case 5 -> {
                // Android supplies lux only. Optional color temperature
                // and infrared illuminance are unavailable.
                if (x < 0) return false;
                count = 3;
            }
            case 259, 262 -> {
                if (values.length < 3) return false;
                SensorManager.getQuaternionFromVector(quaternion, values);
                w = quaternion[0];
                x = quaternion[1];
                y = quaternion[2];
                z = quaternion[3];
                count = 4;
            }
            case 1, 2, 6, 257, 258 -> {
                if (values.length < 3) return false;
                y = values[1];
                z = values[2];
                count = 3;
            }
            default -> { return false; }
        }
        if (!Float.isFinite(x) || !Float.isFinite(y) || !Float.isFinite(z) || !Float.isFinite(w))
            return false;
        packet.clear();
        packet.putInt(MAGIC).putInt(id).putLong(stamp).putFloat(x).putFloat(y).putFloat(z)
                .putFloat(w).putInt(accuracy).putInt(count);
        return true;
    }

    // Registration and events live on one worker, not the UI or the socket
    // reader. At most one pending reconciliation exists even for a busy client.
    private final class Motion extends Endpoint implements SensorEventListener {
        private final HandlerThread worker = new HandlerThread("Pixel-motion");
        private final Handler handler;
        private final SensorManager manager;
        private final Sensor[] sensors = new Sensor[IDS.length];
        private final int[] wanted = new int[IDS.length];
        private final int[] current = new int[IDS.length];
        private final long[] last = new long[IDS.length];
        private final ByteBuffer sample = buffer(40);
        private final float[] quaternion = new float[4];
        private final Runnable update = this::reconcile;
        private LocalSocket owner;

        Motion(SensorManager sm, boolean motion, boolean environment) throws IOException {
            super("motion", "sensor_host");
            manager = sm;
            offer.putInt(0);
            int count = 0;
            for (int i = 0; i < IDS.length && sm != null; i++) {
                if (!offered(IDS[i], motion, environment)) continue;
                Sensor s = sm.getDefaultSensor(TYPES[i]);
                if (s == null || s.getMinDelay() > 1000000) continue;
                sensors[i] = s;
                offer.putInt(IDS[i]).putFloat(IDS[i] == 12 ? 1 : s.getMaximumRange())
                        .putFloat(IDS[i] == 12 ? 1 : s.getResolution())
                        .putFloat(s.getPower()).putInt(Math.max(10000, s.getMinDelay()));
                count++;
            }
            offer.putInt(4, count);
            worker.start();
            handler = new Handler(worker.getLooper());
        }

        void refresh() {
            handler.removeCallbacks(update);
            handler.post(update);
        }

        @Override synchronized void request(LocalSocket client, int id, int period) {
            if (client != peer || period < 0 || period > 1000000) return;
            for (int i = 0; i < IDS.length; i++) if (id == IDS[i] && sensors[i] != null) {
                owner = client;
                wanted[i] = period == 0 ? 0 : Math.max(period, Math.max(10000, sensors[i].getMinDelay()));
                refresh();
            }
        }

        @Override synchronized void disconnected(LocalSocket client) {
            if (owner == client) {
                owner = null;
                java.util.Arrays.fill(wanted, 0);
                refresh();
            }
        }

        private synchronized void reconcile() {
            boolean allowed = owner != null && owner == peer && active();
            for (int i = 0; i < IDS.length; i++) {
                int period = allowed ? wanted[i] : 0;
                if (current[i] == period || sensors[i] == null) continue;
                if (current[i] != 0) manager.unregisterListener(this, sensors[i]);
                current[i] = 0;
                last[i] = 0;
                if (period > 0) {
                    try {
                        if (manager.registerListener(this, sensors[i], period, 0, handler)) current[i] = period;
                    } catch (SecurityException ignored) { }
                }
            }
        }

        @Override public void onAccuracyChanged(Sensor sensor, int accuracy) { }

        @Override public synchronized void onSensorChanged(SensorEvent event) {
            LocalSocket socket = peer;
            if (owner != socket || socket == null || event.sensor == null) return;
            if (!active()) {
                reconcile();
                return;
            }
            for (int i = 0; i < IDS.length; i++) {
                if (event.sensor != sensors[i] || current[i] == 0 || wanted[i] == 0 ||
                        event.timestamp <= last[i]) continue;
                // Never throttle away the final state of an on-change sensor.
                if (event.sensor.getReportingMode() != Sensor.REPORTING_MODE_ON_CHANGE &&
                        event.timestamp - last[i] < current[i] * 1000L) continue;
                if (!sensorPacket(sample, quaternion, IDS[i], event.timestamp, event.values, event.accuracy))
                    return;
                last[i] = event.timestamp;
                try {
                    // Bounded by SO_SNDTIMEO. A stalled consumer must not
                    // back up Android's event queue or deliver half a sample.
                    if (Os.write(socket.getFileDescriptor(), sample.array(), 0, sample.capacity()) == sample.capacity()) return;
                } catch (ErrnoException | IOException | RuntimeException ignored) { }
                try { socket.shutdownInput(); } catch (IOException ignored) { }
                return;
            }
        }

        @Override public void close() {
            super.close();
            handler.post(() -> {
                if (manager != null) manager.unregisterListener(this);
                worker.quitSafely();
            });
        }
    }

    // A new listener is required after every subscription, pause or
    // disconnect. An old queued callback can never inherit the new owner.
    private final class Receiver extends Endpoint {
        private final PixelLocation.Source source;
        private final HandlerThread worker = new HandlerThread("Pixel-GNSS");
        private final Handler handler;
        private final Runnable update = this::reconcile;
        private LocalSocket owner;
        private int subscription, interval;
        private android.location.LocationListener listener;
        private final java.util.concurrent.atomic.AtomicLong generation =
                new java.util.concurrent.atomic.AtomicLong();

        Receiver(PixelLocation.Source source) throws IOException {
            super("gnss", "location_host");
            this.source = source;
            offer.putInt(1);
            worker.start();
            handler = new Handler(worker.getLooper());
        }

        void refresh() {
            generation.incrementAndGet();
            handler.removeCallbacks(update);
            handler.post(update);
        }

        @Override synchronized void request(LocalSocket client, int id, int period) {
            if (client != peer || id <= 0) return;
            if (period == 0) {
                if (owner == client && subscription == id) disconnected(client);
                return;
            }
            if (period < 1000 || period > 3600000) return;
            subscription = id;
            interval = period;
            owner = client;
            refresh();
        }

        @Override synchronized void disconnected(LocalSocket client) {
            if (owner != client) return;
            owner = null;
            subscription = interval = 0;
            refresh();
        }

        private boolean permitted() {
            return owner != null && owner == peer && subscription > 0 && active() && source.allowed();
        }

        private void unsubscribe() {
            if (listener == null) return;
            try { source.remove(listener); } catch (RuntimeException ignored) { }
            listener = null;
        }

        private synchronized void reconcile() {
            unsubscribe();
            long epoch = generation.get();
            if (!permitted()) return;
            long since = SystemClock.elapsedRealtimeNanos();
            listener = new android.location.LocationListener() {
                private long last;
                @Override public void onLocationChanged(android.location.Location fix) {
                    synchronized (Receiver.this) {
                        if (listener != this || generation.get() != epoch) return;
                        if (!permitted()) { unsubscribe(); return; }
                        long now = SystemClock.elapsedRealtimeNanos();
                        byte[] data = PixelLocation.encode(fix, subscription, Math.max(since, last + 1), now);
                        if (data == null) return;
                        try {
                            if (generation.get() != epoch || !permitted()) return;
                            if (Os.write(owner.getFileDescriptor(), data, 0, data.length) == data.length) {
                                last = fix.getElapsedRealtimeNanos();
                                return;
                            }
                        } catch (ErrnoException | IOException | RuntimeException ignored) {
                        } finally {
                            java.util.Arrays.fill(data, (byte)0);
                        }
                        unsubscribe();
                        try { owner.shutdownInput(); } catch (IOException ignored) { }
                    }
                }
            };
            try {
                source.subscribe(interval, listener, worker.getLooper());
            } catch (RuntimeException ignored) {
                unsubscribe();
            }
        }

        @Override public void close() {
            generation.incrementAndGet();
            super.close();
            handler.post(() -> {
                synchronized (Receiver.this) { unsubscribe(); }
                worker.quitSafely();
            });
        }
    }

    private final class Touch extends Endpoint {
        private volatile int ticket;
        private long previous;

        Touch() throws IOException {
            super("touch", "vibrator_host");
            offer.putInt(1);
        }

        @Override void disconnected(LocalSocket client) { ticket++; }

        @Override void request(LocalSocket client, int id, int ms) {
            if (id == 0) { ticket++; return; }
            if ((id != 1 && id != 2) || ms < 1 || ms > 120) return;
            final View view = foreground;
            long now = SystemClock.uptimeMillis();
            if (now - previous < 48 || view == null || !active()) return;
            previous = now;
            int order = ++ticket;
            view.post(() -> {
                if (ticket == order && peer == client && view == foreground &&
                        SystemClock.uptimeMillis() - now <= 80 && active() && view.isShown() &&
                        view.hasWindowFocus() && view.isHapticFeedbackEnabled()) {
                    view.performHapticFeedback(id == 1 ? HapticFeedbackConstants.VIRTUAL_KEY
                            : HapticFeedbackConstants.LONG_PRESS);
                }
            });
        }
    }
}
