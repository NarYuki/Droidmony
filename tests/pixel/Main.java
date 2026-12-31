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
    static native int listen(long magic);
    static native void testScan(int enable);
    static native void surface(int which, Object panel, int w, int h, int hz, int dpi, int panelW, int panelH, int rotation);
    static native long frames();
    private boolean ran;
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
        if (getIntent().getBooleanExtra("touch", false)) {
            // Synthetic MotionEvents and a private pipe only. No guest or native libraries needed.
            new Thread(() -> {
                try {
                    TouchInputCheck.run();
                    Log.i(TAG, "TOUCH COMPLETE");
                } catch (Exception e) { Log.e(TAG, "touch test stopped", e); }
                finally { runOnUiThread(this::finish); }
            }, "PixelTouchCheck").start();
            return;
        }
        System.loadLibrary("screen");
        getWindow().setFlags(128,128);
        SurfaceView view = new SurfaceView(this);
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
    public void surfaceDestroyed(SurfaceHolder h) { surface(0,null,0,0,0,0,0,0,0); }
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) {
        surface(0,h.getSurface(),w,height,120,getResources().getDisplayMetrics().densityDpi,w,height,0);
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
