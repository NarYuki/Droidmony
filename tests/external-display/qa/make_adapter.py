"""Test the actual changed Main display callbacks and guest-input adaptor, substituting only the native/guest boundary."""
from pathlib import Path
import sys
text=Path('app/src/main/java/moe/n4tsu/ash/Main.java').read_text()
def method(anchor):
    pos=text.index(anchor)
    depth=0
    for i in range(text.index('{',pos),len(text)):
        if text[i]=='{':depth+=1
        if text[i]=='}':
            depth-=1
            if not depth:return text[pos:i+1]
    raise ValueError(anchor)
methods=[method(a) for a in ('  void prepareDesktopPanelForBoot(', '  void outputChanged() {','  void bindOutput(','  public void surfaceChanged(','  public void surfaceDestroyed(')]
controls=method('  final GuestOutput.Host guestControls =').replace("Main.this", "MainRouteHarness.this")
Path(sys.argv[1]).write_text("""package moe.n4tsu.ash;
import android.app.Activity;
import android.view.*;
import android.os.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.CountDownLatch;
import droidmony.Panel;
public class MainRouteHarness extends Activity {
  GuestOutput output;boolean onMonitor,mknown,seen=true,pc=true,pad=false;MainRouteHarness now=this;
  int whose,dots,width,height,panelW,panelH,side,pose;Object turnOf=new Object();Panel panel;DesktopGeometry phoneGeometry;
  SurfaceView view;Handler h=new Handler(Looper.getMainLooper());CountDownLatch sized=new CountDownLatch(1);
  Surface lastTarget;int[] frameArgs;int calls;DesktopGeometry request,overrideMode;
  long desktopScreen(int w,int h,int hz,int dpi){request=new DesktopGeometry(w,h,hz,dpi);return (overrideMode==null?request:overrideMode).packed();}
  void surface(int which,Surface target,int w,int h,int hz,int dpi,int srcW,int srcH,int r){lastTarget=target;frameArgs=new int[]{w,h,hz,dpi,srcW,srcH,r};calls++;}
  void forgetFingers(){}void release(){}void devices(){}void pip(){}void follows(){}void lie(){}void posture(int p){}int pose(){return 0;}int rotation(){return 0;}int which(){return 0;}
  void guestFocusChanged(){}
  static class Recovery {boolean official;} Recovery rec;FileDescriptor touch=new FileDescriptor(),mouseFd=new FileDescriptor();int buttons;List<int[]> input=new ArrayList<>();
  FileDescriptor have(boolean kb,boolean mouse){return mouseFd;}
  void send(FileDescriptor d,int...event){if(d==mouseFd)input.add(event);}
  boolean keyReceived;Panel lastMap;MotionEvent lastPointer;
  @Override public boolean dispatchKeyEvent(KeyEvent e){keyReceived=true;return true;}
  boolean mouse(MotionEvent e,Panel p){lastMap=p;lastPointer=e;return true;}
  boolean fingers(View v,MotionEvent e,Panel p){lastMap=p;lastPointer=e;return true;}
"""+'\n'.join(methods)+'\n'+controls+';\n}\n')
