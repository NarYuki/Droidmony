package moe.n4tsu.gputest;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ComponentName;
import android.content.Intent;
import android.content.ServiceConnection;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** Runs the stages one after another and shows what they wrote. Nothing leaves the phone unless the report is copied or shared by hand. */
public final class Main extends Activity {
    static final int STAGES = 5 + 2 * 7; // test.cc, then vk.cc with our driver and with the phone's
    private TextView text; private Button again, copy, share; private File file; private ServiceConnection link; private boolean running; private int logged;

    static void append(String file, String s) { try (FileOutputStream o = new FileOutputStream(file, true)) { o.write(s.getBytes(StandardCharsets.UTF_8)); } catch (java.io.IOException e) { android.util.Log.e("gputest", s, e); } }
    private String report() { try { return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8); } catch (java.io.IOException e) { return e.toString(); } }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b); file = new File(getFilesDir(), "report.txt");
        LinearLayout all = new LinearLayout(this); all.setOrientation(LinearLayout.VERTICAL);
        all.setOnApplyWindowInsetsListener((v, i) -> { android.graphics.Insets s = i.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout()); v.setPadding(s.left, s.top, s.right, s.bottom); return WindowInsets.CONSUMED; });
        LinearLayout row = new LinearLayout(this); again = button(row, "Run again", this::start);
        copy = button(row, "Copy", () -> getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("GPU test", report())));
        share = button(row, "Share", () -> startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, report()), null)));
        text = new TextView(this); text.setTypeface(Typeface.MONOSPACE); text.setTextSize(11); text.setTextIsSelectable(true); text.setPadding(24, 24, 24, 24);
        ScrollView s = new ScrollView(this); s.addView(text); all.addView(row); all.addView(s, new LinearLayout.LayoutParams(-1, 0, 1)); setContentView(all); getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON); start();
    }
    private Button button(LinearLayout row, String name, Runnable r) { Button b = new Button(this); b.setText(name); b.setOnClickListener(v -> r.run()); row.addView(b, new LinearLayout.LayoutParams(0, -2, 1)); return b; }

    private void start() {
        if (running) return; busy(true); file.delete(); logged = 0;
        append(file.getPath(), "Droidmony GPU test 4\n" + Build.MANUFACTURER + " " + Build.MODEL + ", " + Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL + ", Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + "), patch " + Build.VERSION.SECURITY_PATCH + "\nkernel " + System.getProperty("os.version") + "\n");
        stage(0);
    }
    private void busy(boolean on) { running = on; again.setEnabled(!on); copy.setEnabled(!on); share.setEnabled(!on); }

    private void stage(int n) {
        if (n == STAGES) append(file.getPath(), "\nEND\n"); String now = report(); text.setText(now); for (String l : now.substring(Math.min(logged, now.length())).split("\n")) android.util.Log.i("gputest", l); logged = now.length(); if (n == STAGES) { busy(false); return; }
        link = new ServiceConnection() {
            private boolean over;
            @Override public void onServiceConnected(ComponentName c, IBinder b) {}
            @Override public void onServiceDisconnected(ComponentName c) { if (over) return; over = true; drop(); String r = report(); if (!r.endsWith("done\n") && !r.endsWith(" s\n")) append(file.getPath(), "FAIL the stage crashed after the line above\n"); text.postDelayed(() -> stage(n + 1), 200); }
        };
        if (!bindService(new Intent(this, Stage.class).putExtra("stage", n).putExtra("file", file.getPath()), link, BIND_AUTO_CREATE)) { append(file.getPath(), "FAIL stage " + n + " could not be started\n"); drop(); stage(n + 1); }
    }
    private void drop() { if (link != null) { try { unbindService(link); } catch (IllegalArgumentException e) { /* was not bound */ } link = null; } }
    @Override protected void onDestroy() { drop(); super.onDestroy(); }
}
