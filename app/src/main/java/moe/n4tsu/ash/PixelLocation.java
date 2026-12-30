package moe.n4tsu.ash;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Looper;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** The satellite receiver only. No last-known fix, geocoder, network provider or history. */
final class PixelLocation {
    interface Source {
        boolean allowed();
        void subscribe(long periodMs, LocationListener listener, Looper looper);
        void remove(LocationListener listener);
    }

    static Source satellite(Context context) {
        LocationManager manager = context.getSystemService(LocationManager.class);
        return new Source() {
            @Override public boolean allowed() {
                return manager != null && context.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
                        == PackageManager.PERMISSION_GRANTED;
            }
            @Override public void subscribe(long periodMs, LocationListener listener, Looper looper) {
                if (!allowed()) throw new SecurityException();
                manager.requestLocationUpdates(LocationManager.GPS_PROVIDER, periodMs, 0, listener, looper);
            }
            @Override public void remove(LocationListener listener) { manager.removeUpdates(listener); }
        };
    }

    private static boolean positiveOrZero(float x) { return Float.isFinite(x) && x >= 0; }

    // drivers/devices/gnss.h. Populate optional fields only if actually measured.
    static byte[] encode(Location fix, int id, long since, long now) {
        if (fix == null || !LocationManager.GPS_PROVIDER.equals(fix.getProvider())) return null;
        long t = fix.getElapsedRealtimeNanos();
        double lat = fix.getLatitude(), lon = fix.getLongitude();
        if (id <= 0 || t <= 0 || t < since || t > now || now - t > 5000000000L ||
                fix.getTime() <= 0 || !fix.hasAccuracy() || !positiveOrZero(fix.getAccuracy()) ||
                !(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return null;
        ByteBuffer b = ByteBuffer.allocate(96).order(ByteOrder.LITTLE_ENDIAN);
        b.putInt(0x31465850).putInt(id).putLong(88);
        int fields = 3 | 32 | 512 | 1024;
        b.putDouble(24, lat).putDouble(32, lon).putFloat(56, fix.getAccuracy());
        b.putLong(72, fix.getTime()).putLong(80, t);
        if (fix.hasAltitude() && Double.isFinite(fix.getAltitude())) {
            b.putDouble(40, fix.getAltitude());
            fields |= 4;
        }
        if (fix.hasSpeed() && positiveOrZero(fix.getSpeed())) {
            b.putFloat(48, fix.getSpeed());
            fields |= 8;
        }
        if (fix.hasBearing() && fix.getBearing() >= 0 && fix.getBearing() < 360) {
            b.putFloat(52, fix.getBearing());
            fields |= 16;
        }
        if (fix.hasVerticalAccuracy() && positiveOrZero(fix.getVerticalAccuracyMeters())) {
            b.putFloat(60, fix.getVerticalAccuracyMeters());
            fields |= 64;
        }
        if (fix.hasSpeedAccuracy() && positiveOrZero(fix.getSpeedAccuracyMetersPerSecond())) {
            b.putFloat(64, fix.getSpeedAccuracyMetersPerSecond());
            fields |= 128;
        }
        if (fix.hasBearingAccuracy() && positiveOrZero(fix.getBearingAccuracyDegrees())) {
            b.putFloat(68, fix.getBearingAccuracyDegrees());
            fields |= 256;
        }
        if (fix.hasElapsedRealtimeUncertaintyNanos()) {
            double uncertainty = fix.getElapsedRealtimeUncertaintyNanos();
            if (uncertainty >= 0 && uncertainty < Long.MAX_VALUE) {
                b.putLong(88, (long)Math.ceil(uncertainty));
                fields |= 2048;
            }
        }
        b.putInt(16, fields);
        return b.array();
    }
}
