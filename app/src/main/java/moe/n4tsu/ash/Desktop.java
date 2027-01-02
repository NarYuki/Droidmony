package moe.n4tsu.ash;
import android.app.Activity; import android.content.res.Configuration; import android.os.Bundle; import android.view.*;

/** HarmonyOS' second screen on a monitor that has Android's own desktop (Samsung DeX), full screen and without Android's taskbar: see Second.
    When it has the focus, keys go to HarmonyOS as they do from the window on the phone. The mouse stays Android's: HarmonyOS gets it only over this window. */
public final class Desktop extends Activity {
  Second second;

  protected void onCreate(Bundle b) { super.onCreate(b); Second s = Second.now; if (s == null || s.shown != null || s.desktop != null || !here(s)) { finishAndRemoveTask(); return; }
    second = s; s.desktop = this; setContentView(s.fill(this, getWindow())); Second.hide(getWindow()); }
  boolean here(Second s) { return getDisplay() != null && getDisplay().getDisplayId() == s.display; }
  /** Without its monitor Android moves it to the phone. */
  void stay() { if (second != null && !here(second)) second.gone(); }
  protected void onResume() { super.onResume(); stay(); }
  public void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); stay(); }
  protected void onDestroy() { if (second != null && second.desktop == this) second.gone(); super.onDestroy(); }

  public boolean dispatchKeyEvent(KeyEvent e) { return second != null && second.main.dispatchKeyEvent(e); }
  public void onBackPressed() { }
  public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); if (second == null) return; if (f) { Second.hide(getWindow()); Main.desk.forget(); second.main.grip(); } else second.main.release(); }
}
