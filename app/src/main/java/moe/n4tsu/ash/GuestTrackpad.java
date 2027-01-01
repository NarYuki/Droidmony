// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;

import android.os.Handler;
import android.view.MotionEvent;
import android.view.ViewConfiguration;

/** Relative motion for this guest only. Never injects input into Android. */
final class GuestTrackpad {
    interface Sink {
        void move(int dx, int dy);
        void button(int index, boolean down);
        void wheel(int ticks);
    }
    private final Handler handler;
    private final Sink sink;
    private final int slop;
    private final float scrollStep;
    private int n;
    private float x, y, startX, startY, remX, remY, scroll, pairSpan;
    private long since;
    private boolean moved, drag, pair, suppressed;
    private final Runnable hold = () -> holdLeft();

    GuestTrackpad(Handler handler, Sink sink, int slop, float density) {
        this.handler = handler; this.sink = sink; this.slop = slop; scrollStep = Math.max(1, 32 * density);
    }
    private void holdLeft() {
        if (n == 1 && !moved && !pair && !suppressed) { sink.button(0, true); drag = true; }
    }
    void cancel() {
        handler.removeCallbacks(hold);
        if (drag) sink.button(0, false);
        n = 0; drag = pair = moved = suppressed = false; remX = remY = scroll = 0;
    }
    private void click(int index) { sink.button(index, true); sink.button(index, false); }
    private static float span(MotionEvent e) { return (float)Math.hypot(e.getX(1)-e.getX(0), e.getY(1)-e.getY(0)); }
    boolean onTouch(MotionEvent e) {
        int a = e.getActionMasked();
        if (a == MotionEvent.ACTION_DOWN) {
            cancel(); n = 1; since = e.getEventTime(); startX = x = e.getX(); startY = y = e.getY();
            handler.postDelayed(hold, ViewConfiguration.getLongPressTimeout()); return true;
        }
        if (a == MotionEvent.ACTION_CANCEL) { cancel(); return true; }
        if (n == 0) return true; // A route change cancelled the old stream.
        if (a == MotionEvent.ACTION_POINTER_DOWN) {
            handler.removeCallbacks(hold); n = e.getPointerCount();
            if (n != 2 || drag || moved || suppressed) { if (drag) sink.button(0,false); drag=false; suppressed=true; return true; }
            pair = true; since = e.getEventTime(); startX = x = (e.getX(0)+e.getX(1))/2; startY = y = (e.getY(0)+e.getY(1))/2; pairSpan = span(e); return true;
        }
        if (a == MotionEvent.ACTION_MOVE && !suppressed && n == e.getPointerCount()) {
            float px=n==2?(e.getX(0)+e.getX(1))/2:e.getX(), py=n==2?(e.getY(0)+e.getY(1))/2:e.getY();
            if (!moved && Math.hypot(px-startX,py-startY) <= slop && !drag) {
                if (n==2 && Math.abs(span(e)-pairSpan)>2*slop) suppressed=true;
                return true;
            }
            moved=true; handler.removeCallbacks(hold);
            if (n==1 && !pair) {
                remX+=px-x; remY+=py-y; int dx=(int)remX, dy=(int)remY; remX-=dx; remY-=dy;
                if (dx!=0 || dy!=0) sink.move(dx,dy);
            } else if (n==2) {
                scroll+=(y-py)/scrollStep; int steps=(int)scroll; scroll-=steps; if (steps!=0) sink.wheel(steps);
            }
            x=px; y=py; return true;
        }
        if (a == MotionEvent.ACTION_POINTER_UP) {
            if (n==2 && !suppressed && !moved && e.getEventTime()-since < ViewConfiguration.getLongPressTimeout() && Math.abs(span(e)-pairSpan)<=2*slop) click(1);
            n=e.getPointerCount()-1; suppressed=true; return true;
        }
        if (a == MotionEvent.ACTION_UP) {
            if (n==1 && !suppressed && !moved && !drag && !pair && e.getEventTime()-since < ViewConfiguration.getLongPressTimeout() && Math.hypot(e.getX()-startX,e.getY()-startY)<=slop) click(0);
            cancel();
        }
        return true;
    }
}
