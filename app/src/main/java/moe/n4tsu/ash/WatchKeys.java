package moe.n4tsu.ash;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.FrameLayout;
import java.util.function.IntConsumer;

/**
 * The crown and the two side buttons of a watch, drawn at the edge of the window because Android has nothing of the kind.
 * The upper button is the watch's power/home button (HarmonyOS key 116), the lower one goes back (158), and the crown is turned by dragging along it.
 * The mouse wheel turns it too (Main.wheelCrown).
 */
class WatchKeys extends View {
  interface Crown { void turn(float dy, int phase); } // phase 0: touched, 1: turned by dy, 2: let go

  private final IntConsumer keys; private final Crown crown; private final float d;
  private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final RectF top, mid, low;
  private int hit = -1; private float lastY;

  WatchKeys(Context c, IntConsumer keys, Crown crown) {
    super(c); this.keys = keys; this.crown = crown; d = c.getResources().getDisplayMetrics().density;
    setLayoutParams(new FrameLayout.LayoutParams((int) (44 * d), (int) (230 * d), Gravity.END | Gravity.CENTER_VERTICAL));
    top = new RectF(14 * d, 8 * d, 40 * d, 66 * d); mid = new RectF(8 * d, 80 * d, 40 * d, 150 * d); low = new RectF(14 * d, 164 * d, 40 * d, 222 * d);
    fill.setColor(0xcc2b2b2e); line.setStyle(Paint.Style.STROKE); line.setStrokeWidth(2 * d); line.setColor(0xff8e8e93);
    setAlpha(.55f); setElevation(4 * d); setContentDescription("Watch crown and buttons");
  }

  @Override protected void onDraw(Canvas g) {
    for (RectF r : new RectF[]{top, mid, low}) { g.drawRoundRect(r, 8 * d, 8 * d, fill); g.drawRoundRect(r, 8 * d, 8 * d, line); }
    for (int i = 0; i < 6; i++) { float y = mid.top + 10 * d + i * 10 * d; g.drawLine(mid.left + 6 * d, y, mid.right - 6 * d, y, line); }
  }

  @Override public boolean onTouchEvent(MotionEvent e) {
    float x = e.getX(), y = e.getY();
    switch (e.getActionMasked()) {
      case MotionEvent.ACTION_DOWN:
        hit = top.contains(x, y) ? 0 : mid.contains(x, y) ? 1 : low.contains(x, y) ? 2 : -1;
        if (hit < 0) return false;
        lastY = y; setAlpha(1f); if (hit == 1) crown.turn(0, 0); return true;
      case MotionEvent.ACTION_MOVE:
        if (hit == 1) { crown.turn(y - lastY, 1); lastY = y; }
        return true;
      case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL:
        setAlpha(.55f); boolean up = e.getActionMasked() == MotionEvent.ACTION_UP;
        if (hit == 1) crown.turn(0, 2); else if (up && hit == 0 && top.contains(x, y)) keys.accept(116); else if (up && hit == 2 && low.contains(x, y)) keys.accept(158);
        hit = -1; return true;
      default: return true;
    }
  }
}
