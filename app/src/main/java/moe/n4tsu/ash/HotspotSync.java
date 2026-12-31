package moe.n4tsu.ash;

import android.net.TetheringInterface;
import android.net.TetheringManager;
import android.os.SystemClock;
import android.util.Log;
import droidmony.Hotspot;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.LinkOption;
import java.nio.file.StandardOpenOption;
import java.util.Set;

/** Wi-Fi tethering only. Bluetooth, USB and local-only APs are not the personal hotspot. */
final class HotspotSync implements AutoCloseable, TetheringManager.TetheringEventCallback {
    private final Net net;
    private final TetheringManager manager;
    private final Hotspot state = new Hotspot();
    private boolean closed;

    // The guest sharing service writes these two flags before notifying Settings.
    // runtime/sys.cc redirects writes into this container's .fake tree.
    private static void forwarding(File root, String path) throws IOException {
        Path file = root.toPath();
        for (String part : (".fake/proc/sys/net/" + path).split("/")) {
            file = file.resolve(part);
            if (Files.isSymbolicLink(file)) throw new IOException("Unexpected guest forwarding path");
        }
        Files.createDirectories(file.getParent());
        Files.write(file, new byte[]{'0', '\n'}, LinkOption.NOFOLLOW_LINKS,
                StandardOpenOption.CREATE, StandardOpenOption.TRUNCATE_EXISTING);
    }

    HotspotSync(Net net) throws IOException {
        this.net = net;
        File root = net.out.getParentFile().getParentFile();
        forwarding(root, "ipv4/ip_forward");
        forwarding(root, "ipv6/conf/all/forwarding");
        manager = net.c.getSystemService(TetheringManager.class);
        manager.registerTetheringEventCallback(Runnable::run, this);
    }

    @Override public synchronized void onTetheredInterfacesChanged(Set<TetheringInterface> interfaces) {
        if (closed) return;
        boolean active = false;
        for (TetheringInterface i : interfaces) if (i.getType() == TetheringManager.TETHERING_WIFI) active = true;
        publish(state.observed(active));
    }

    private void publish(String value) {
        if (value == null || closed) return;
        Net.write(net.out, "hotspot", value);
        Log.i("msh.ap", value.trim());
    }

    int change(boolean enable) {
        synchronized (this) {
            if (closed || !net.syncEnabled()) return -2;
            switch (state.request(enable, SystemClock.elapsedRealtime())) {
                case RECONCILE:
                    publish(state.retry());
                    return -1;
                case WAIT: return -1;
                case ALREADY: return 0;
                case REQUEST: break;
            }
        }
        Integer changed = ShizukuBridge.INSTANCE.withService(service -> {
            try { return net.syncEnabled() ? service.setWifiHotspot(enable) : -2; }
            catch (android.os.RemoteException e) { return -1; }
        });
        int result = changed == null ? -2 : changed;
        synchronized (this) { publish(state.completed(enable, result == 0)); }
        return result;
    }

    @Override public void close() {
        synchronized (this) {
            if (closed) return;
            closed = true;
            new File(net.out, "hotspot").delete();
        }
        try { manager.unregisterTetheringEventCallback(this); }
        catch (RuntimeException ignored) { }
    }
}
