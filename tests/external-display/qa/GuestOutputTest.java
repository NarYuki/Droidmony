// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;

import android.app.*;
import android.graphics.*;
import android.hardware.display.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import org.junit.*;
import org.junit.runner.RunWith;
import org.robolectric.*;
import org.robolectric.annotation.*;
import org.robolectric.shadows.*;
import org.robolectric.util.ReflectionHelpers;
import static org.junit.Assert.*;
import java.time.Duration;
import java.util.*;

@RunWith(RobolectricTestRunner.class) @Config(sdk=34,manifest=Config.NONE) @LooperMode(LooperMode.Mode.PAUSED)
public class GuestOutputTest {
    OutputProbeActivity activity;
    Button switcher; GuestOutput output;
    @Before public void setup(){
        RuntimeEnvironment.getApplication().getSharedPreferences("external-output",0).edit().putBoolean("auto-single",false).commit();
        activity=Robolectric.buildActivity(OutputProbeActivity.class).setup().get();
        output=activity.output; switcher=ReflectionHelpers.getField(output,"switcher"); idle();
    }
    static void idle(){ShadowLooper.shadowMainLooper().idle();}
    int plug(int flags){ int id=ShadowDisplayManager.addDisplay("w960dp-h540dp-mdpi",2 /* Android external display type */); Display d=activity.getSystemService(DisplayManager.class).getDisplay(id); Shadows.shadowOf(d).setFlags(flags|Display.FLAG_PRESENTATION); idle(); return id; }
    void unplug(int id){ ShadowDisplayManager.removeDisplay(id); idle(); }
    Presentation window(){ return ReflectionHelpers.getField(output,"showing"); }
    // Robolectric has no SurfaceFlinger; give the callback a real framework Surface object
    // backed by the test shadow rather than claiming the shadow has delivered a GPU frame.
    SurfaceHolder target(){
        Surface backing=new Surface(new SurfaceTexture(0)); SurfaceHolder fallback=new SurfaceView(activity).getHolder();
        return (SurfaceHolder)java.lang.reflect.Proxy.newProxyInstance(getClass().getClassLoader(),new Class[]{SurfaceHolder.class},
            (proxy,method,args)->{
                if(method.getName().equals("getSurface")) return backing;
                if(method.getName().equals("equals"))return proxy==args[0];
                if(method.getName().equals("hashCode"))return System.identityHashCode(proxy);
                if(method.getName().equals("lockCanvas"))return backing.lockCanvas(null);
                if(method.getName().equals("unlockCanvasAndPost")){backing.unlockCanvasAndPost((Canvas)args[0]);return null;}
                return method.invoke(fallback,args);
            });
    }
    @Test public void desktopBootUsesExact4kAndDeclinesOversize(){
        assertEquals(new Point(1920,1080),GuestOutput.desktopSize(1920,1080)); assertEquals(new Point(3840,2160),GuestOutput.desktopSize(3840,2160));
        assertEquals(new Point(2560,1080),GuestOutput.desktopSize(2560,1080)); assertEquals(new Point(1920,1080),GuestOutput.desktopSize(1080,1920));assertNull(GuestOutput.desktopSize(7680,4320));assertNull(GuestOutput.desktopSize(0,0));
    }
    @Test public void defaultUsesPhone(){assertFalse(output.active());assertNull(window());assertEquals(View.GONE,switcher.getVisibility());}
    @Test public void privateExternalNeverOffered(){plug(Display.FLAG_PRIVATE);assertNull(window());assertEquals(View.GONE,switcher.getVisibility());}
    @Test public void optInButtonChoosesOnlyEligibleMonitor(){ int id=plug(0); assertEquals(View.VISIBLE,switcher.getVisibility());assertNull(window());
        switcher.performClick();idle(); assertNotNull(window()); assertTrue(window().isShowing()); assertEquals(id,window().getDisplay().getDisplayId()); }
    @Test public void manualPhoneDoesNotReopenOnUnrelatedChange(){int id=plug(0); switcher.performClick(); idle(); switcher.performClick(); idle();
        output.onDisplayChanged(id); assertNull(window());}
    @Test public void removalAndReplugRequireConsentAgain(){int id=plug(0); switcher.performClick();idle();Presentation old=window();assertNotNull(old);
        unplug(id);assertFalse(old.isShowing());assertNull(window());assertFalse(output.active());plug(0);assertNull(window());}
    @Test public void reconnectAndStop(){int id=plug(0);switcher.performClick();idle();Presentation w=window();assertNotNull(w);
        output.stop();assertNull(window());assertFalse(w.isShowing());output.start();idle();assertEquals(id,window().getDisplay().getDisplayId());}
    @Test public void pipYieldsAndRestores(){int id=plug(0);switcher.performClick();idle();output.pause(true);assertNull(window());
        output.pause(false);idle(); assertEquals(id,window().getDisplay().getDisplayId());}
    @Test public void ambiguousDisplaysDoNotAutoChoose(){plug(0);plug(0); assertNull(window());switcher.performClick();idle();
        AlertDialog picker=ReflectionHelpers.getField(output,"picker"); assertTrue(picker.isShowing()); assertNull(window());}
    @Test public void explicitAutoConnectThenUnplug(){int id=plug(0);switcher.performLongClick();
        AlertDialog dialog=ReflectionHelpers.getField(output,"picker");dialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();idle();
        assertEquals(id,window().getDisplay().getDisplayId());unplug(id);assertNull(window());int next=plug(0);assertEquals(next,window().getDisplay().getDisplayId());}

    @Test public void preconnectedMonitorDeterminesColdBootBeforeSurface(){
        output.stop();RuntimeEnvironment.getApplication().getSharedPreferences("external-output",0).edit().remove("auto-single").commit();
        int id=ShadowDisplayManager.addDisplay("w3840dp-h2160dp-land-mdpi",2);
        Shadows.shadowOf(activity.getSystemService(DisplayManager.class).getDisplay(id)).setFlags(Display.FLAG_PRESENTATION);
        OutputProbeActivity cold=Robolectric.buildActivity(OutputProbeActivity.class).create().get();
        DesktopGeometry g=cold.output.desktopBootGeometry();assertNotNull(g);assertEquals(3840,g.w);assertEquals(2160,g.h);assertNull(ReflectionHelpers.getField(cold.output,"showing"));
        assertEquals(3840,cold.source.w);assertFalse(cold.output.active());
        cold.output.start();idle();Presentation p=ReflectionHelpers.getField(cold.output,"showing");assertNotNull(p);assertEquals(id,p.getDisplay().getDisplayId());
        assertFalse((p.getWindow().getAttributes().flags&WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE)!=0);
        cold.output.stop();
    }
    @Test public void noAutoSelectionWhenTwoMonitorsAlreadyAttached(){
        output.stop();RuntimeEnvironment.getApplication().getSharedPreferences("external-output",0).edit().remove("auto-single").commit();plug(0);plug(0);
        OutputProbeActivity cold=Robolectric.buildActivity(OutputProbeActivity.class).create().get();
        assertNull(cold.output.desktopBootGeometry());cold.output.start();idle();assertNull(ReflectionHelpers.getField(cold.output,"showing"));cold.output.stop();
    }
    @Test public void realPresentationDispatchesKeysAndPhysicalMouseToOwnHost(){
        int id=plug(0);switcher.performClick();idle();Presentation p=window();
        SurfaceHolder.Callback cb=(SurfaceHolder.Callback)p;SurfaceHolder h=target();
        activity.source=new DesktopGeometry(1920,1080,60,160);
        cb.surfaceChanged(h,0,1920,1080);
        assertTrue(p.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_A)));assertEquals(1,activity.keyCount);
        SurfaceView v=ReflectionHelpers.getField(p,"view");v.layout(0,0,1920,1080);
        MotionEvent mouse=MotionEvent.obtain(0,1,MotionEvent.ACTION_HOVER_MOVE,1440,270,0);mouse.setSource(InputDevice.SOURCE_MOUSE);
        assertTrue(p.dispatchGenericMotionEvent(mouse));assertEquals(.75f,activity.x,.01f);assertEquals(.25f,activity.y,.01f);
        mouse.recycle();cb.surfaceDestroyed(h);h.getSurface().release();output.stop();
    }
    @Test public void removalNeverAutoTransfersToAnotherAlreadyConnectedMonitor(){
        int first=plug(0);switcher.performLongClick();AlertDialog dlg=ReflectionHelpers.getField(output,"picker");dlg.getButton(AlertDialog.BUTTON_POSITIVE).performClick();idle();
        assertEquals(first,window().getDisplay().getDisplayId());int second=plug(0);
        unplug(first);assertNull(window());unplug(second);int next=plug(0);assertEquals(next,window().getDisplay().getDisplayId());
    }
    @Test public void staleSurfaceCallbackCannotReplaceNewRoute(){int id=plug(0);switcher.performClick();idle();
        SurfaceHolder.Callback old=(SurfaceHolder.Callback)window();assertNotNull(old);unplug(id);plug(0);switcher.performClick();idle();
        SurfaceHolder.Callback next=(SurfaceHolder.Callback)window();assertNotSame(old,next);
        SurfaceHolder holder=target();
        next.surfaceChanged(holder,0,960,540); assertTrue(holder.getSurface().isValid());assertTrue(output.active());assertEquals(holder,output.target.holder);
        old.surfaceDestroyed(holder);old.surfaceChanged(new SurfaceView(activity).getHolder(),0,10,10);assertEquals(holder,output.target.holder);
        next.surfaceChanged(holder,0,1280,720);assertEquals(1280,output.target.w);
        SurfaceHolder phone=target(); Surface[] last={null}; int[] geo={0,0,0};
        GuestOutput.Bind sink=(s,w,h,hz)->{last[0]=s;geo[0]=w;geo[1]=h;geo[2]=hz;};
        assertTrue(GuestOutput.bind(output,phone,480,800,60,sink));
        assertSame(holder.getSurface(),last[0]);assertEquals(1280,geo[0]);assertEquals(720,geo[1]);
        next.surfaceDestroyed(holder);assertFalse(output.active());
        assertTrue(GuestOutput.bind(output,phone,480,800,60,sink));assertSame(phone.getSurface(),last[0]);assertArrayEquals(new int[]{480,800,60},geo);
        phone.getSurface().release();assertFalse(GuestOutput.bind(output,phone,480,800,60,sink));
        holder.getSurface().release(); }
}
