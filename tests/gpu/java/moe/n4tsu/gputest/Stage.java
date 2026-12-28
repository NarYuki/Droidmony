package moe.n4tsu.gputest;

import android.app.Service;
import android.content.Intent;
import android.os.Binder;
import android.os.IBinder;
import android.os.Process;

/** Runs one stage in a process of its own and ends that process: a crash, or what a stage leaves open, does not reach the next one. */
public final class Stage extends Service {
    static final int LIMIT = 20_000;

    /** Appends its lines to the file, the last one is "done". */
    static native void run(int stage, String file);

    @Override public IBinder onBind(Intent i) {
        int stage = i.getIntExtra("stage", 0); String file = i.getStringExtra("file");
        new Thread(() -> { try { System.loadLibrary("gputest"); run(stage, file); } catch (Throwable t) { Main.append(file, "FAIL " + t + "\n"); } end(); }).start();
        new Thread(() -> { try { Thread.sleep(LIMIT); } catch (InterruptedException e) { return; } Main.append(file, "FAIL no answer after " + LIMIT / 1000 + " s\n"); end(); }).start();
        return new Binder();
    }

    private static void end() { Process.killProcess(Process.myPid()); }
}
