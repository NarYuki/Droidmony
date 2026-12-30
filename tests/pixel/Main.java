package moe.n4tsu.ash;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import java.io.*;
import java.util.*;
import java.util.concurrent.TimeUnit;

// Standalone component test. Its minimal guest directory does not contain init.
public final class Main extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("screen"); }
    static native int listen(long magic);
    static native void testScan(int enable);
    static native void surface(Object panel, int w, int h, int hz, int dpi, int outputWidth, int outputHeight);
    static native long frames();
    private boolean ran;
    private volatile PixelDevices devices;
    private volatile boolean resumed;
    private volatile int mock;
    private SurfaceView surfaceView;

    // Avoid touching the real motor during isolated tests.
    private final class SilentView extends SurfaceView {
        SilentView() { super(Main.this); }
        @Override public boolean performHapticFeedback(int kind) {
            if (kind == android.view.HapticFeedbackConstants.VIRTUAL_KEY) mock |= 1;
            if (kind == android.view.HapticFeedbackConstants.LONG_PRESS) mock |= 2;
            return true;
        }
        @Override public boolean performHapticFeedback(int kind, int flags) {
            return performHapticFeedback(kind);
        }
    }
    public static final class Cover extends Activity {
        @Override protected void onCreate(Bundle state) {
            super.onCreate(state);
            getWindow().addFlags(128);
            android.view.View panel = new android.view.View(this);
            panel.setBackgroundColor(0xff101318);
            setContentView(panel);
            panel.postDelayed(this::finish, 1550);
        }
    }
    private void refresh() {
        PixelDevices d = devices;
        if (d != null) d.visible(resumed && hasWindowFocus() ? surfaceView : null);
    }
    @Override public void onWindowFocusChanged(boolean focus) { super.onWindowFocusChanged(focus); refresh(); }
    @Override protected void onResume() { super.onResume(); resumed = true; refresh(); }
    @Override protected void onPause() { resumed = false; refresh(); super.onPause(); }

    // This APK intentionally has no location permission. Exercise the live
    // driver and its HDI loader without touching an Android location provider.
    private static final class SyntheticGps implements PixelLocation.Source {
        volatile boolean enabled;
        volatile int starts, stops;
        volatile long lastPeriod;
        @Override public boolean allowed() { return enabled; }
        private static android.location.Location point() {
            android.location.Location fix = new android.location.Location("gps");
            fix.setElapsedRealtimeNanos(android.os.SystemClock.elapsedRealtimeNanos());
            fix.setTime(1710000000000L);
            fix.setLatitude(0.25);
            fix.setLongitude(-0.5);
            fix.setAltitude(17);
            fix.setSpeed(0.75f);
            fix.setBearing(270);
            fix.setAccuracy(5);
            fix.setVerticalAccuracyMeters(6);
            fix.setSpeedAccuracyMetersPerSecond(0.125f);
            fix.setBearingAccuracyDegrees(5);
            fix.setElapsedRealtimeUncertaintyNanos(10.1);
            return fix;
        }
        @Override public void subscribe(long period, android.location.LocationListener cb,
                android.os.Looper looper) {
            if (!enabled) throw new SecurityException();
            starts++;
            lastPeriod = period;
            new android.os.Handler(looper).postDelayed(() -> {
                android.location.Location wrong = point();
                wrong.setProvider("network");
                cb.onLocationChanged(wrong);
                wrong = point();
                wrong.setLatitude(Double.NaN);
                cb.onLocationChanged(wrong);
                wrong = point();
                wrong.setElapsedRealtimeNanos(wrong.getElapsedRealtimeNanos() - 10000000000L);
                cb.onLocationChanged(wrong);
                android.location.Location good = point();
                cb.onLocationChanged(good);
                cb.onLocationChanged(good);
            }, 85);
        }
        @Override public void remove(android.location.LocationListener cb) {
            stops++;
            // A provider may complete a pending callback after unregister.
            android.location.Location stale = point();
            stale.setLongitude(0.125);
            surfaceCallback(cb, stale);
        }
        private static void surfaceCallback(android.location.LocationListener cb, android.location.Location stale) {
            new android.os.Handler(android.os.Looper.myLooper()).postDelayed(
                    () -> cb.onLocationChanged(stale), 50);
        }
    }
    private void visibilityCycle(PixelDevices d) {
        surfaceView.postDelayed(() -> {
            if (devices == d) startActivity(new android.content.Intent(this,Cover.class));
        },1500);
        surfaceView.postDelayed(() -> d.awake(false),4900);
        surfaceView.postDelayed(() -> d.awake(true),6600);
    }

    private void packetTests() throws IOException {
        java.nio.ByteBuffer b = java.nio.ByteBuffer.allocate(40).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        float[] q = new float[4];
        if (PixelDevices.offered(6,true,false) || PixelDevices.offered(259,false,true) ||
                PixelDevices.offered(262,false,true) || PixelDevices.offered(5,false,false))
            throw new IOException("sensor gate");
        if (!PixelDevices.sensorPacket(b,q,5,1,new float[]{170},0) ||
                b.getFloat(16)!=170 || b.getFloat(20)!=0 || b.getFloat(24)!=0 || b.getInt(36)!=3)
            throw new IOException("ambient light");
        if (!PixelDevices.sensorPacket(b,q,8,2,new float[]{1009.5f},3) ||
                b.getFloat(16)!=1009.5f || b.getInt(36)!=1) throw new IOException("pressure");
        if (!PixelDevices.sensorPacket(b,q,6,3,new float[]{33,-4,5},2) ||
                b.getFloat(20)!=-4 || b.getInt(32)!=2 || b.getInt(36)!=3) throw new IOException("field");
        for (int n : new int[]{0,5}) {
            if (!PixelDevices.sensorPacket(b,q,12,4,new float[]{n},0) ||
                    b.getFloat(16)!=(n==0?0:1) || b.getInt(36)!=1) throw new IOException("proximity");
        }
        for (int id : new int[]{259,262}) {
            if (!PixelDevices.sensorPacket(b,q,id,5,new float[]{0,0,0},3) ||
                    b.getFloat(28)!=1 || b.getInt(36)!=4 || b.getLong(8)!=5 ||
                    !PixelDevices.sensorPacket(b,q,id,6,new float[]{0.6f,0,0,0.8f,3},2) ||
                    b.getFloat(16)!=0.6f || b.getFloat(28)!=0.8f) throw new IOException("rotation");
        }
        if (PixelDevices.sensorPacket(b,q,8,1,new float[]{Float.NaN},0) ||
                PixelDevices.sensorPacket(b,q,6,1,new float[]{1},0) ||
                PixelDevices.sensorPacket(b,q,5,1,new float[]{-1},0))
            throw new IOException("expected invalid packet");
        Log.i(TAG,"6 synthetic sensor formats and independent gates OK");
    }

    private void deviceCheck(File root) throws Exception {
        // Supply unmodified service libraries from the local firmware. The
        // standalone GNSS check also loads the GNSS service in its process.
        File hosts = new File(root, "chip_prod/etc/init.hw/hdf_devhost.cfg");
        File output = new File(root, "vendor/etc/init/msh.devices.cfg");
        hosts.getParentFile().mkdirs();
        output.getParentFile().mkdirs();
        output.createNewFile();
        org.json.JSONArray list = new org.json.JSONArray();
        int index = 12;
        for (String host : new String[]{"sensor_host","vibrator_host"}) {
            list.put(new org.json.JSONObject().put("name",host).put("path",new org.json.JSONArray(
                    new String[]{"/vendor/bin/hdf_devhost","-i",""+(index++),"-n",host})));
        }
        list.put(new org.json.JSONObject().put("name","location_host").put("path",new org.json.JSONArray(
                new String[]{"/vendor/bin/hdf_devhost","-i","17","-n","location_host"})));
        try (Writer w = new FileWriter(hosts)) {
            w.write(new org.json.JSONObject().put("services",list).toString());
        }
        if (PixelDevices.start(this,root,0,false,false,false,null)!=null) throw new IOException("disabled");
        if (checkSelfPermission(android.Manifest.permission.ACCESS_FINE_LOCATION) ==
                android.content.pm.PackageManager.PERMISSION_GRANTED) throw new IOException("permission");
        SyntheticGps gps = new SyntheticGps();
        if (PixelDevices.start(this,root,0,false,false,false,gps) != null) throw new IOException("denied");
        gps.enabled = true;
        try (PixelDevices d = PixelDevices.start(this,root,0,true,false,true,gps)) {
            if (d == null) throw new IOException("no endpoints");
            devices = d;
            d.awake(true);
            runOnUiThread(this::refresh);
            check("device-check","--wrong-peer");
            check("device-check","--motion");
            check("device-check","--touch");
            if (mock != 3) throw new IOException("mock haptic feedback " + mock);
            Log.i(TAG,"two silent UI feedback callbacks OK");
            visibilityCycle(d);
            check("device-check","--samples");
            if (gps.starts != 0) throw new IOException("unsolicited GPS");
            visibilityCycle(d);
            check("gnss-check");
            if (gps.starts != 4 || gps.stops != 4 || gps.lastPeriod != 2400)
                throw new IOException("GPS lifecycle " + gps.starts + " " + gps.stops + " " + gps.lastPeriod);
            Log.i(TAG,"GPS: 4 subscriptions, 4 removals, no location permission");
        } finally {
            devices = null;
        }
        try (PixelDevices d = PixelDevices.start(this,root,0,true,true,false,null)) {
            if (d == null) throw new IOException("missing sensors");
            check("device-check","--environment");
            packetTests();
            TouchInputCheck.run();
            Log.i(TAG,"2 pointers, pinch, reorder, cancel and release retry OK");
        }
        Log.i(TAG,"DEVICES COMPLETE");
    }
    private static final String TAG = "PixelDisplayCheck";
    private void check(String name, String... args) throws Exception {
        Log.i(TAG,"running " + name);
        List<String> cmd = new ArrayList<>();
        cmd.add(getApplicationInfo().nativeLibraryDir + "/libmsh.so");
        cmd.add(new File(getFilesDir(), "root").getPath());
        cmd.add("/system/bin/" + name);
        cmd.add(name);
        Collections.addAll(cmd, args);
        ProcessBuilder builder = new ProcessBuilder(cmd);
        builder.environment().clear();
        builder.environment().put("PATH", "/system/bin:/bin");
        builder.environment().put("LD_LIBRARY_PATH", "/system/lib64:/vendor/lib64/passthrough:/vendor/lib64/passthrough/indirect:/vendor/lib64");
        if (getIntent().getBooleanExtra("cpu", false)) {
            builder.environment().put("LP_NUM_THREADS", "4");
            builder.environment().put("LIBGL_ALWAYS_SOFTWARE", "true");
        } else builder.environment().put("MSH_PIXEL_GPU", "android");
        File out = new File(getFilesDir(), name + ".txt");
        Process p = builder.redirectErrorStream(true).redirectOutput(out).start();
        if (!p.waitFor(30,TimeUnit.SECONDS)) {
            p.destroyForcibly();
            throw new IOException("timeout " + name);
        }
        try (BufferedReader r = new BufferedReader(new FileReader(out))) {
            String line;
            while ((line = r.readLine()) != null) {
                if (!line.contains("HiLog") && !line.contains("hilog") && line.length() < 180)
                    Log.i(TAG,line);
            }
        }
        if(p.exitValue()!=0) throw new IOException(name+" exit "+p.exitValue());
    }
    public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setFlags(128,128);
        SurfaceView view = surfaceView = new SilentView();
        getWindow().setDecorFitsSystemWindows(false);
        if (getWindow().getInsetsController() != null)
            getWindow().getInsetsController().hide(android.view.WindowInsets.Type.systemBars());
        android.view.WindowManager.LayoutParams params = getWindow().getAttributes();
        params.preferredRefreshRate = 120;
        if (getIntent().getBooleanExtra("native", false)) {
            for(android.view.Display.Mode m : getDisplay().getSupportedModes()) {
                if (m.getPhysicalWidth() == 1344 && m.getPhysicalHeight() == 2992 && m.getRefreshRate() > 119) {
                    params.preferredDisplayModeId = m.getModeId();
                    view.getHolder().setFixedSize(m.getPhysicalWidth(), m.getPhysicalHeight());
                    break;
                }
            }
        }
        getWindow().setAttributes(params);
        view.getHolder().addCallback(this);
        view.setOnTouchListener((panel, event) -> {
            if (event.getActionMasked() == android.view.MotionEvent.ACTION_DOWN) {
                int x = Math.max(0, Math.round(event.getX()));
                int y = Math.max(0, Math.round(event.getY()));
                int w = panel.getWidth(), h = panel.getHeight();
                if (x == w / 2 && y == h / 2) Log.i(TAG, "center touch OK");
                if (x == w - 64 && y == h - 96) Log.i(TAG, "bottom touch OK");
            }
            return true;
        });
        setContentView(view);
    }
    public void surfaceCreated(SurfaceHolder h) {}
    public void surfaceDestroyed(SurfaceHolder h) { surface(null,0,0,0,0,0,0); }
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) {
        surface(h.getSurface(),w,height,120,getResources().getDisplayMetrics().densityDpi,w,height);
        Log.i(TAG,"surface=" + w + "x" + height + " display=" + getDisplay().getMode().getPhysicalWidth());
        if (ran) return;
        ran=true;
        new Thread(() -> {
            try {
                File root = new File(getFilesDir(),"root");
                if (new File(root,"system/bin/init").exists()) throw new IOException("Expected a standalone test root");
                if (!PixelGraphics.installed(root,getAssets().open("msh.bin.pixel"),true)) throw new IOException("driver mismatch");
                if (listen(0) != 0) throw new IOException("listen failed");
                if (getIntent().getBooleanExtra("pcm", false)) {
                    check("pcm-check");
                    Log.i(TAG, "PCM COMPLETE");
                    return;
                }
                if (getIntent().getBooleanExtra("video", false)) {
                    int codec = getIntent().getIntExtra("codec", 0);
                    int pixelFormat = getIntent().getIntExtra("format", 24);
                    int width = getIntent().getIntExtra("width", 640);
                    int pictureHeight = getIntent().getIntExtra("height", 360);
                    check("media-check", "" + codec, "" + pixelFormat, "" + width, "" + pictureHeight);
                    Log.i(TAG, "VIDEO COMPLETE");
                    return;
                }
                if (getIntent().getBooleanExtra("devices", false)) {
                    deviceCheck(root);
                    return;
                }
                check("meta-test");
                check("subpass-check","--icd","--screen");
                check("subpass-check","--icd","--screen","1008","2243");
                check("subpass-check","--icd","--screen","1344","2992");
                check("gles-test","/vendor/lib64/passthrough/libEGL_impl.so","/vendor/lib64/passthrough/libGLESv2_impl.so","--offscreen");
                if(getIntent().getBooleanExtra("scroll",false)){
                    testScan(2);
                    try {check("gralloc-guest","--screen","--present","--scroll");}
                    finally {testScan(0);}
                }else if(getIntent().getBooleanExtra("scan",false)){
                    testScan(1);
                    try {check("gralloc-guest","--screen","--present","--marks");}
                    finally {testScan(0);}
                }else check("gralloc-guest","--screen","--present");
                Log.i(TAG,"COMPLETE frames="+frames());
            } catch(Exception e) {
                Log.e(TAG,"test stopped",e);
            }
        }).start();
    }
}
