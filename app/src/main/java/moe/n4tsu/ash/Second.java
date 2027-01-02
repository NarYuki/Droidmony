package moe.n4tsu.ash;
import android.app.Presentation; import android.graphics.Point; import android.graphics.drawable.ColorDrawable; import android.hardware.display.DisplayManager; import android.os.*; import android.view.*; import java.io.*;

/** HarmonyOS' second screen (the computer's HarmonyOS only): a monitor on the phone shows it, with the monitor's own size, while the phone goes on showing the first one.
    A Presentation: some phones (Xiaomi) keep monitors for mirroring and let no activity start there. */
final class Second extends Presentation implements SurfaceHolder.Callback, View.OnTouchListener {
  static Second now; static int wide, high, dots; // the size HarmonyOS knows; 0: no screen
  static FileDescriptor touch; int down; SurfaceView view; droidmony.Panel panel; final Main main; final int display;

  /** Opens it where there is a monitor, closes it where there is none any more. On the main thread. */
  static void follow(Main m) { if (!m.conf.getPc()) return; Display d = !m.isFinishing() && !m.refused && Main.frames() > 0 && m.conf.on("pc.external") && (m.rec == null || !m.rec.official) ? found(m) : null; Second s = now;
    if (s != null && (d == null || d.getDisplayId() != s.display)) { s.dismiss(); s = null; }
    if (s == null && d != null) { s = new Second(m, d); try { s.show(); now = s; android.util.Log.i("msh", "monitor " + d.getDisplayId()); } catch (RuntimeException e) { android.util.Log.w("msh", "monitor " + d.getDisplayId(), e); } } }
  /** A display that is meant for showing something else than the phone's own screen. Other apps' private ones are none. */
  static Display found(Main m) { for (Display d : m.getSystemService(DisplayManager.class).getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) if (d.getDisplayId() != Display.DEFAULT_DISPLAY && d.isValid() && (d.getFlags() & Display.FLAG_PRIVATE) == 0 && d.getMode().getPhysicalWidth() >= 640) return d; return null; }
  /** Dots per inch, from which HarmonyOS chooses its scale: the monitor's own, or those of one with 24 inches if it does not tell. */
  static int dots() { return dots; }
  private static int dots(Display d, int w, int h) { android.util.DisplayMetrics m = new android.util.DisplayMetrics(); d.getRealMetrics(m); double inches = m.xdpi > 0 && m.ydpi > 0 ? Math.hypot(w / m.xdpi, h / m.ydpi) : 0; return inches >= 7 && inches <= 120 ? Math.max(20, Math.round(m.xdpi)) : Math.round(Math.min(w, h) * 92f / 1080); }

  Second(Main m, Display d) { super(m.getApplicationContext(), d); main = m; display = d.getDisplayId();
    // Android closes it when the monitor goes, and when its size changes
    setOnDismissListener(x -> { if (now != this) return; now = null; unplug(); main.grip(); main.syncBackground(); main.h.postDelayed(() -> follow(main), 1500); }); }
  protected void onCreate(Bundle b) { super.onCreate(b); setCancelable(false); view = new SurfaceView(getContext()); view.getHolder().addCallback(this); view.setOnTouchListener(this); view.setPointerIcon(PointerIcon.getSystemIcon(getContext(), PointerIcon.TYPE_NULL)); /* HarmonyOS draws its own */
    view.setOnGenericMotionListener((v, e) -> panel != null && e.isFromSource(InputDevice.SOURCE_MOUSE) && main.mouse(e, 1, panel)); setContentView(view);
    // the keys and the mouse stay with the window on the phone, which hands them to HarmonyOS for both screens
    Window w = getWindow(); w.setBackgroundDrawable(new ColorDrawable(0xff000000)); w.setLayout(-1, -1); w.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | (main.conf.on("screen.awake") ? WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON : 0)); w.setDecorFitsSystemWindows(false);
    WindowManager.LayoutParams p = w.getAttributes(); p.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS; w.setAttributes(p); WindowInsetsController c = w.getInsetsController(); if (c != null) c.hide(WindowInsets.Type.systemBars()); }

  public void surfaceCreated(SurfaceHolder h) { }
  public void surfaceChanged(SurfaceHolder h, int format, int w, int ht) { if (w <= 0 || ht <= 0) return;
    boolean first = wide == 0; if (first) { Point s = new Point(); getDisplay().getRealSize(s); wide = s.x & ~1; high = s.y & ~1; dots = dots(getDisplay(), wide, high); } panel = new droidmony.Panel(wide, high, w, ht, 0); int hz = Math.max(30, Math.round(getDisplay().getMode().getRefreshRate()));
    Main.surface(2, h.getSurface(), w, ht, hz, dots(), wide, high, 0); if (first) plug(hz); }
  public void surfaceDestroyed(SurfaceHolder h) { Main.surface(2, null, 0, 0, 0, 0, 0, 0, 0); }

  /** Its touch panel first: HarmonyOS looks for it when the screen comes (input_device_name.cfg, Main.panels()). */
  void plug(int hz) { panel(main); int w = wide, h = high; main.h.postDelayed(() -> { if (now != this) return; double gain = droidmony.Mouse.INSTANCE.gain(w, h, dots(), Main.standard); Main.desk.external(w, h, gain); Main.stride = (float) (h / 1080.0 / gain); Main.plug(w, h, hz, dots()); main.grip(); main.syncBackground(); }, 800); }
  static void panel(Main m) { if (wide == 0 || touch != null) return; try { File f = new File(m.root, "sys/devices/virtual/input/input4"); f.mkdirs(); Main.put(new File(f, "size"), wide + " " + high); touch = m.device(4, "msh touch screen 2", Main.PANEL); } catch (Exception e) { android.util.Log.w("msh", "second touch panel", e); } }
  /** HarmonyOS starts again: the old panel went with it. The screen itself is told to its display driver when that connects (native/screen.cc). */
  static void again(Main m) { shut(); panel(m); }
  static void shut() { FileDescriptor t = touch; touch = null; if (t != null) try { android.system.Os.close(t); } catch (android.system.ErrnoException e) { } }
  void unplug() { if (wide == 0) return; wide = high = 0; Main.plug(0, 0, 0, 0); Main.desk.external(0, 0, 1); if (touch != null) main.away(4); shut(); }

  public boolean onTouch(View v, MotionEvent e) { if (panel == null) return true; if (e.getActionMasked() == MotionEvent.ACTION_DOWN && !panel.contains(e.getX(), e.getY())) return false;
    if (e.isFromSource(InputDevice.SOURCE_MOUSE)) return main.mouse(e, 1, panel); if (touch == null) return true;
    int a = e.getActionMasked(), n = e.getPointerCount(), ai = e.getActionIndex(), before = down; if (a == MotionEvent.ACTION_DOWN) v.requestUnbufferedDispatch(e);
    java.nio.ByteBuffer o = java.nio.ByteBuffer.allocate(24 * 64).order(java.nio.ByteOrder.LITTLE_ENDIAN); long t = SystemClock.uptimeMillis() * 1000000;
    for (int i = 0; i < n; i++) { int s = e.getPointerId(i); if (s > 9) continue; boolean up = a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL || a == MotionEvent.ACTION_POINTER_UP && i == ai, first = (down >> s & 1) == 0; if (up && first) continue;
      Main.ev(o, t, 3, 0x2f, s); if (up) { Main.ev(o, t, 3, 0x39, -1); down &= ~(1 << s); continue; } if (first) { Main.ev(o, t, 3, 0x39, ++Main.track & 0xffff); down |= 1 << s; } Main.place(o, t, panel.x(e.getX(i), e.getY(i)), panel.y(e.getX(i), e.getY(i)), i == 0); }
    if ((before == 0) != (down == 0)) Main.ev(o, t, 1, 0x14a, down == 0 ? 0 : 1); Main.ev(o, t, 0, 0, 0); try { android.system.Os.write(touch, o.array(), 0, o.position()); } catch (Exception x) { } return true; }
}
