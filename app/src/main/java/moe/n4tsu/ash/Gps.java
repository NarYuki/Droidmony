package moe.n4tsu.ash;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.location.GnssStatus;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.util.Log;
import java.io.File;
import java.util.Locale;

/** Bridges Android's LocationManager + GnssStatus to HarmonyOS' vendorGnssAdapter.so via /dev/msh/gps{.req,.sv}. */
class Gps {
  private static final String TAG = "msh.gps";
  private static final long GPS_PRIORITY_WINDOW_MS = 10_000L;
  private static final long STALE_LAST_KNOWN_MS = 5 * 60_000L;

  private final Context ctx;
  private final File out;
  private final LocationManager lm;
  private HandlerThread thread;
  private Handler handler;

  private boolean listening;
  private boolean gnssRegistered;
  private boolean warnedPerm;
  private long activeIntervalMs = 1000L;
  private long lastReqStamp = -1L;
  private long seq;
  private long svSeq;
  private long lastGpsElapsedMs;

  private final LocationListener listener = new LocationListener() {
    @Override public void onLocationChanged(Location location) {
      if (location != null) onLocation(location);
    }
    @Override public void onProviderEnabled(String provider) {}
    @Override public void onProviderDisabled(String provider) {}
  };

  private final GnssStatus.Callback gnssCb = new GnssStatus.Callback() {
    @Override public void onSatelliteStatusChanged(GnssStatus status) {
      onSatellites(status);
    }
  };

  Gps(Context c, File out) {
    this.ctx = c.getApplicationContext();
    this.out = out;
    this.lm = this.ctx.getSystemService(LocationManager.class);
    out.mkdirs();
  }

  private synchronized Handler ensureHandler() {
    if (thread == null) {
      thread = new HandlerThread("msh-gps");
      thread.start();
      handler = new Handler(thread.getLooper());
    }
    return handler;
  }

  synchronized void reset() {
    stopListening();
    lastReqStamp = -1L;
    lastGpsElapsedMs = 0L;
    new File(out, "gps").delete();
    new File(out, "gps.sv").delete();
    Net.write(out, "gps.req", "0\n");
  }

  void poll() {
    File req = new File(out, "gps.req");
    long stamp = req.exists() ? req.lastModified() : -1L;
    if (stamp == lastReqStamp) return;
    lastReqStamp = stamp;
    String raw = Store.read(req).trim();
    if (raw.startsWith("1")) {
      long iv = 1000L;
      String[] parts = raw.split("\\s+");
      if (parts.length >= 2) {
        try { iv = Long.parseLong(parts[1]); } catch (NumberFormatException ignored) {}
      }
      iv = Math.max(500L, Math.min(30_000L, iv));
      startListening(iv);
    } else {
      stopListening();
    }
  }

  private boolean hasFine() {
    return ctx.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED;
  }

  private boolean hasCoarse() {
    return ctx.checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED;
  }

  synchronized void startListening(long intervalMs) {
    if (lm == null) return;
    boolean fine = hasFine();
    boolean coarse = hasCoarse();
    if (!fine && !coarse) {
      if (!warnedPerm) {
        warnedPerm = true;
        Log.w(TAG, "location permission not granted; GPS bridge idle");
      }
      return;
    }
    warnedPerm = false;
    if (listening && Math.abs(activeIntervalMs - intervalMs) < 250L) return;
    if (listening) stopListening();

    Handler h = ensureHandler();
    activeIntervalMs = intervalMs;
    boolean any = false;

    String[] providers = Build.VERSION.SDK_INT >= 31
        ? new String[]{LocationManager.GPS_PROVIDER, LocationManager.FUSED_PROVIDER, LocationManager.NETWORK_PROVIDER}
        : new String[]{LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER};

    for (String p : providers) {
      if (!fine && LocationManager.GPS_PROVIDER.equals(p)) continue;
      try {
        if (!lm.isProviderEnabled(p)) continue;
        lm.requestLocationUpdates(p, intervalMs, 0f, listener, h.getLooper());
        any = true;
      } catch (SecurityException | IllegalArgumentException e) {
        Log.w(TAG, "requestLocationUpdates(" + p + "): " + e);
      }
    }

    if (fine) {
      try {
        gnssRegistered = lm.registerGnssStatusCallback(gnssCb, h);
      } catch (RuntimeException e) {
        Log.w(TAG, "registerGnssStatusCallback: " + e);
      }
    }

    listening = any || gnssRegistered;
    if (listening) {
      Log.i(TAG, "started listening interval=" + intervalMs + "ms fine=" + fine);
      seedInitialFix(providers, fine, h);
    }
  }

  private void seedInitialFix(String[] providers, boolean fine, Handler h) {
    Location best = null;
    long nowMs = System.currentTimeMillis();
    for (String p : providers) {
      if (!fine && LocationManager.GPS_PROVIDER.equals(p)) continue;
      try {
        Location l = lm.getLastKnownLocation(p);
        if (l == null) continue;
        if (nowMs - l.getTime() > STALE_LAST_KNOWN_MS) continue;
        if (best == null) {
          best = l;
        } else {
          boolean lGps = LocationManager.GPS_PROVIDER.equals(l.getProvider());
          boolean bGps = LocationManager.GPS_PROVIDER.equals(best.getProvider());
          if (lGps && !bGps && nowMs - l.getTime() <= 30_000L) best = l;
          else if (l.getTime() > best.getTime() && !(bGps && !lGps && nowMs - best.getTime() <= 30_000L)) best = l;
        }
      } catch (SecurityException | IllegalArgumentException ignored) {}
    }
    if (best != null) {
      onLocation(best);
      return;
    }
    if (Build.VERSION.SDK_INT >= 30) {
      String warm = Build.VERSION.SDK_INT >= 31 ? LocationManager.FUSED_PROVIDER : LocationManager.NETWORK_PROVIDER;
      try {
        if (lm.isProviderEnabled(warm)) {
          lm.getCurrentLocation(warm, null, r -> h.post(r), loc -> {
            if (loc != null) onLocation(loc);
          });
        }
      } catch (SecurityException | IllegalArgumentException ignored) {}
    }
  }

  synchronized void stopListening() {
    if (lm != null) {
      if (listening) {
        try { lm.removeUpdates(listener); } catch (RuntimeException ignored) {}
      }
      if (gnssRegistered) {
        try { lm.unregisterGnssStatusCallback(gnssCb); } catch (RuntimeException ignored) {}
      }
    }
    if (listening || gnssRegistered) Log.i(TAG, "stopped listening");
    listening = false;
    gnssRegistered = false;
  }

  synchronized void close() {
    stopListening();
    if (thread != null) {
      thread.quitSafely();
      thread = null;
      handler = null;
    }
  }

  private synchronized void onLocation(Location loc) {
    long nowElapsedMs = SystemClock.elapsedRealtime();
    boolean isGps = LocationManager.GPS_PROVIDER.equals(loc.getProvider());
    if (isGps) {
      lastGpsElapsedMs = nowElapsedMs;
    } else if (lastGpsElapsedMs > 0 && nowElapsedMs - lastGpsElapsedMs < GPS_PRIORITY_WINDOW_MS) {
      return;
    }

    boolean hasAlt = loc.hasAltitude();
    boolean hasAcc = loc.hasAccuracy();
    boolean hasVacc = Build.VERSION.SDK_INT >= 26 && loc.hasVerticalAccuracy();
    boolean hasSpeed = loc.hasSpeed();
    boolean hasSacc = Build.VERSION.SDK_INT >= 26 && loc.hasSpeedAccuracy();
    boolean hasBearing = loc.hasBearing();
    boolean hasBacc = Build.VERSION.SDK_INT >= 26 && loc.hasBearingAccuracy();

    String text = String.format(Locale.ROOT,
        "seq=%d\nlat=%.8f\nlon=%.8f\nalt=%.3f\nhas_alt=%d\nacc=%.3f\nhas_acc=%d\n" +
        "vacc=%.3f\nhas_vacc=%d\nspeed=%.3f\nhas_speed=%d\nsacc=%.3f\nhas_sacc=%d\n" +
        "bearing=%.3f\nhas_bearing=%d\nbacc=%.3f\nhas_bacc=%d\ntime_ms=%d\nelapsed_ns=%d\nprovider=%s\n",
        ++seq,
        loc.getLatitude(), loc.getLongitude(),
        hasAlt ? loc.getAltitude() : 0.0, hasAlt ? 1 : 0,
        hasAcc ? loc.getAccuracy() : 0.0f, hasAcc ? 1 : 0,
        hasVacc ? loc.getVerticalAccuracyMeters() : 0.0f, hasVacc ? 1 : 0,
        hasSpeed ? loc.getSpeed() : 0.0f, hasSpeed ? 1 : 0,
        hasSacc ? loc.getSpeedAccuracyMetersPerSecond() : 0.0f, hasSacc ? 1 : 0,
        hasBearing ? loc.getBearing() : 0.0f, hasBearing ? 1 : 0,
        hasBacc ? loc.getBearingAccuracyDegrees() : 0.0f, hasBacc ? 1 : 0,
        loc.getTime(), loc.getElapsedRealtimeNanos(),
        loc.getProvider() != null ? loc.getProvider() : "unknown");
    Net.write(out, "gps", text);
  }

  private static int mapConstellation(int c) {
    return switch (c) {
      case GnssStatus.CONSTELLATION_GPS -> 1;
      case GnssStatus.CONSTELLATION_SBAS -> 2;
      case GnssStatus.CONSTELLATION_GLONASS -> 3;
      case GnssStatus.CONSTELLATION_QZSS -> 4;
      case GnssStatus.CONSTELLATION_BEIDOU -> 5;
      case GnssStatus.CONSTELLATION_GALILEO -> 6;
      case GnssStatus.CONSTELLATION_IRNSS -> 7;
      default -> 0;
    };
  }

  private synchronized void onSatellites(GnssStatus status) {
    int count = Math.min(status.getSatelliteCount(), 128);
    StringBuilder sb = new StringBuilder(64 + count * 48);
    sb.append("seq=").append(++svSeq).append('\n');
    for (int i = 0; i < count; i++) {
      int flags = 0;
      if (status.hasEphemerisData(i)) flags |= 1 << 0;
      if (status.hasAlmanacData(i)) flags |= 1 << 1;
      if (status.usedInFix(i)) flags |= 1 << 2;
      boolean hasFreq = Build.VERSION.SDK_INT >= 26 && status.hasCarrierFrequencyHz(i);
      if (hasFreq) flags |= 1 << 3;
      float freq = hasFreq ? status.getCarrierFrequencyHz(i) : 0f;
      sb.append(String.format(Locale.ROOT, "sv=%d,%d,%.1f,%.1f,%.1f,%.0f,%d\n",
          status.getSvid(i),
          mapConstellation(status.getConstellationType(i)),
          status.getCn0DbHz(i),
          status.getElevationDegrees(i),
          status.getAzimuthDegrees(i),
          freq,
          flags));
    }
    Net.write(out, "gps.sv", sb.toString());
  }
}
