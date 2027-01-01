// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;
import android.graphics.SurfaceTexture;
import android.view.*;
import org.junit.*;
import org.junit.runner.RunWith;
import org.robolectric.*;
import org.robolectric.annotation.*;
import static org.junit.Assert.*;
import java.lang.reflect.Proxy;

@RunWith(RobolectricTestRunner.class) @Config(sdk=34,manifest=Config.NONE) @LooperMode(LooperMode.Mode.PAUSED)
public class MainRouteTest {
    MainRouteHarness entry; OutputProbeActivity probe; SurfaceHolder local,out;
    java.util.List<SurfaceTexture> textures=new java.util.ArrayList<>();
    SurfaceHolder holder(){
        SurfaceTexture texture=new SurfaceTexture(0);textures.add(texture);Surface surface=new Surface(texture);
        return (SurfaceHolder)Proxy.newProxyInstance(getClass().getClassLoader(),new Class[]{SurfaceHolder.class},(p,m,a)->{
            if(m.getName().equals("getSurface"))return surface;
            if(m.getName().equals("equals"))return p==a[0];
            if(m.getName().equals("hashCode"))return System.identityHashCode(p);
            return null;});
    }
    @Before public void setup(){
        entry=Robolectric.buildActivity(MainRouteHarness.class).setup().get(); probe=Robolectric.buildActivity(OutputProbeActivity.class).setup().get();
        entry.output=probe.output; local=holder();out=holder();
        entry.view=new SurfaceView(entry){@Override public SurfaceHolder getHolder(){return local;}};
    }
    @After public void cleanup(){
        if(probe!=null&&probe.output!=null)probe.output.stop();
        if(local!=null&&local.getSurface().isValid())local.getSurface().release();
        if(out!=null&&out.getSurface().isValid())out.getSurface().release();
        for(SurfaceTexture t:textures)t.release();
    }
    @Test public void originalActivityEntrySwitchesNativeBindingAndKeepsGeometry(){
        entry.surfaceChanged(local,0,1600,900); assertSame(local.getSurface(),entry.lastTarget);assertEquals(1600,entry.panelW);assertEquals(900,entry.panelH);
        entry.output.target=new GuestOutput.Target(out,2560,1440,120);
        entry.outputChanged();assertSame(out.getSurface(),entry.lastTarget);assertEquals(2560,entry.frameArgs[0]);assertEquals(1440,entry.frameArgs[1]);assertEquals(120,entry.frameArgs[2]);
        assertEquals(1600,entry.frameArgs[4]);assertEquals(900,entry.frameArgs[5]);assertTrue(entry.onMonitor);
        int calls=entry.calls; entry.surfaceDestroyed(local);assertEquals(calls,entry.calls); // A late phone callback cannot clear the monitor.
        entry.output.target=null;entry.outputChanged();assertSame(local.getSurface(),entry.lastTarget);assertFalse(entry.onMonitor);assertEquals(1600,entry.frameArgs[0]);
        entry.surfaceDestroyed(local);assertNull(entry.lastTarget);assertEquals(0,entry.whose);
    }
    @Test public void inactiveOwnerCannotRebindOrDestroy(){
        entry.surfaceChanged(local,0,1920,1080);int calls=entry.calls;entry.now=null;
        entry.output.target=new GuestOutput.Target(out,1920,1080,60);entry.outputChanged();entry.surfaceDestroyed(local);assertEquals(calls,entry.calls);
    }
    @Test public void realColdBootEntryPublishesExact4kAndRebindsSurface() throws Exception{
        org.robolectric.util.ReflectionHelpers.setField(entry.output,"boot",new DesktopGeometry(3840,2160,60,160));
        entry.surfaceChanged(local,0,2672,1200);
        assertEquals(3840,entry.panelW);assertEquals(2160,entry.panelH);
        entry.output.target=new GuestOutput.Target(out,3840,2160,60);entry.outputChanged();
        entry.prepareDesktopPanelForBoot();assertEquals(3840,entry.request.w);assertEquals(2160,entry.request.h);assertEquals(60,entry.request.hz);
        assertEquals(3840,entry.frameArgs[0]);assertEquals(3840,entry.frameArgs[4]);assertEquals(2160,entry.frameArgs[5]);
        assertSame(out.getSurface(),entry.lastTarget);
        entry.output.target=null;entry.outputChanged();assertSame(local.getSurface(),entry.lastTarget);assertEquals(3840,entry.frameArgs[4]);
    }
    @Test public void nativeRefusalRetainsReportedGuestModeRatherThanPretendingResize() throws Exception{
        entry.surfaceChanged(local,0,2672,1200);
        org.robolectric.util.ReflectionHelpers.setField(entry.output,"boot",new DesktopGeometry(3840,2160,60,160));
        entry.overrideMode=new DesktopGeometry(2672,1200,120,400);
        entry.prepareDesktopPanelForBoot();assertEquals(3840,entry.request.w);assertEquals(2672,entry.panelW);assertEquals(1200,entry.panelH);
    }
    @Test public void guestInputBridgeUsesExistingRelativeMouseButtonsAndWheel(){
        entry.guestControls.move(12,-9);entry.guestControls.button(0,true);entry.guestControls.button(0,false);entry.guestControls.button(1,true);entry.guestControls.button(1,false);entry.guestControls.wheel(2);
        assertArrayEquals(new int[]{2,0,12,2,1,-9},entry.input.get(0));
        assertArrayEquals(new int[]{1,0x110,1},entry.input.get(1));assertArrayEquals(new int[]{1,0x110,0},entry.input.get(2));
        assertArrayEquals(new int[]{1,0x111,1},entry.input.get(3));assertArrayEquals(new int[]{1,0x111,0},entry.input.get(4));
        assertArrayEquals(new int[]{2,8,2,2,11,240},entry.input.get(5));assertEquals(0,entry.buttons);
        assertTrue(entry.guestControls.key(new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_A)));assertTrue(entry.keyReceived);
    }
    @Test public void externalPointerMapsToGuestPixelsUsingActualPanel(){
        entry.surfaceChanged(local,0,2672,1200);entry.panelW=3840;entry.panelH=2160;entry.panel=new droidmony.Panel(3840,2160,2672,1200,0);
        SurfaceView v=new SurfaceView(entry);v.layout(0,0,1920,1080);
        MotionEvent e=MotionEvent.obtain(0,10,MotionEvent.ACTION_DOWN,960,540,0);
        assertTrue(entry.guestControls.pointer(v,e,true));assertNotNull(entry.lastMap);assertEquals(1920,entry.lastMap.x(960,540));assertEquals(1080,entry.lastMap.y(960,540));e.recycle();
    }
    @Test public void unplugWhenPhoneSurfaceGoneClearsNativeTarget(){
        entry.surfaceChanged(local,0,1600,900);entry.output.target=new GuestOutput.Target(out,2048,1080,60);
        entry.outputChanged();local.getSurface().release();entry.output.target=null;entry.outputChanged();assertNull(entry.lastTarget);assertEquals(0,entry.whose);
    }
}
