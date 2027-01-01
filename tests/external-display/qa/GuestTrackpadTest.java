// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;
import android.os.*;
import android.view.*;
import org.junit.*;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.*;
import org.robolectric.shadows.ShadowLooper;
import static org.junit.Assert.*;
import java.util.*;
import java.time.Duration;

@RunWith(RobolectricTestRunner.class) @Config(sdk=34,manifest=Config.NONE) @LooperMode(LooperMode.Mode.PAUSED)
public class GuestTrackpadTest implements GuestTrackpad.Sink {
    final ArrayList<String> events=new ArrayList<>(); GuestTrackpad pad; long t;
    public void move(int x,int y){events.add("m"+x+","+y);}
    public void button(int i,boolean down){events.add((down?"d":"u")+i);}
    public void wheel(int ticks){events.add("s"+ticks);}
    @Before public void setup(){pad=new GuestTrackpad(new Handler(Looper.getMainLooper()),this,4,1);t=SystemClock.uptimeMillis();}
    void emit(int act,float...xy){ int n=xy.length/2; MotionEvent.PointerProperties[] p=new MotionEvent.PointerProperties[n]; MotionEvent.PointerCoords[] c=new MotionEvent.PointerCoords[n];
      for(int i=0;i<n;i++){p[i]=new MotionEvent.PointerProperties();p[i].id=i;p[i].toolType=MotionEvent.TOOL_TYPE_FINGER;c[i]=new MotionEvent.PointerCoords();c[i].x=xy[2*i];c[i].y=xy[2*i+1];c[i].pressure=1;}
      MotionEvent e=MotionEvent.obtain(t,SystemClock.uptimeMillis(),act,n,p,c,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);pad.onTouch(e);e.recycle();}
    int second(){return MotionEvent.ACTION_POINTER_DOWN | 1<<8;} int upSecond(){return MotionEvent.ACTION_POINTER_UP | 1<<8;}
    @Test public void tapLeft(){emit(0,2,2);emit(1,2,2);assertEquals(Arrays.asList("d0","u0"),events);}
    @Test public void moveNoClick(){emit(0,20,20);emit(2,25,10);emit(2,30,11);emit(1,30,11);assertEquals(Arrays.asList("m5,-10","m5,1"),events);}
    @Test public void holdDragCancelReleases(){emit(0,20,20);ShadowLooper.shadowMainLooper().idleFor(Duration.ofMillis(800));emit(2,40,20);emit(3,40,20);assertEquals(Arrays.asList("d0","m20,0","u0"),events);}
    @Test public void rightClickNeverAddsLeftClick(){emit(0,10,10);emit(second(),10,10,20,10);emit(upSecond(),10,10,20,10);emit(1,10,10);assertEquals(Arrays.asList("d1","u1"),events);}
    @Test public void scrollNotRightClick(){emit(0,10,100);emit(second(),10,100,40,100);emit(2,10,30,40,30);emit(upSecond(),10,30,40,30);emit(1,10,30);assertEquals(Arrays.asList("s2"),events);}
    @Test public void cancelDoesNotFireLateHold(){emit(0,2,2);pad.cancel();ShadowLooper.shadowMainLooper().idleFor(Duration.ofMillis(800));emit(1,2,2);assertTrue(events.isEmpty());}
    @Test public void threeFingerSuppressesClicks(){emit(0,2,2);emit(second(),2,2,6,6);emit(5|2<<8,2,2,6,6,10,10);emit(6|2<<8,2,2,6,6,10,10);emit(upSecond(),2,2,6,6);emit(1,2,2);assertTrue(events.isEmpty());}
    @Test public void pinchIsNotRightClick(){emit(0,10,20);emit(second(),10,20,30,20);emit(2,0,20,40,20);emit(upSecond(),0,20,40,20);emit(1,0,20);assertTrue(events.isEmpty());}
}
