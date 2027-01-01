// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;

import android.app.*;
import android.graphics.*;
import android.hardware.display.DisplayManager;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.util.ArrayList;
import java.util.Locale;

/** One guest owner, two possible real windows. No recording or cross-application input. */
final class GuestOutput implements DisplayManager.DisplayListener {
    interface Host extends GuestTrackpad.Sink {
        void routeChanged();
        boolean key(KeyEvent e);
        boolean pointer(View v, MotionEvent e, boolean external);
        default void focusChanged(boolean focused){}
        default String guestSize(){return "";}
    }
    static final class Target {
        final SurfaceHolder holder; final Surface surface; final int w,h,hz;
        Target(SurfaceHolder holder,int w,int h,int hz){this.holder=holder;this.surface=holder==null?null:holder.getSurface();this.w=w;this.h=h;this.hz=hz;}
        Surface surface(){return surface;}
        boolean valid(){Surface s=surface();return w>0&&h>0&&s!=null&&s.isValid();}
    }
    private final Activity activity;
    private final Host host;
    private final DisplayManager displays;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final TextView pad;
    private final Button switcher;
    private final GuestTrackpad gesture;
    private WindowOnDisplay showing;
    private AlertDialog picker;
    private boolean started,paused,phoneOnly;
    private int selected=-1,failed=-1;
    private boolean automatic;
    private final boolean zh;
    // Single publication: native bridge never sees Surface from one callback and size from another.
    volatile Target target;
    private volatile DesktopGeometry boot;
    boolean active(){Target t=target;return t!=null&&t.valid();}
    boolean hasWindowFocus(){return showing!=null&&showing.focused&&showing.isShowing();}
    DesktopGeometry desktopBootGeometry(){DesktopGeometry g=boot;return g==null?null:g.desktop();}
    static Point desktopSize(int w,int h){return DesktopGeometry.acceptable(w,h)?new Point(Math.max(w,h),Math.min(w,h)):null;}
    interface Bind { void to(Surface s,int w,int h,int hz); }
    static boolean bind(GuestOutput out, SurfaceHolder phone,int pw,int ph,int refresh,Bind sink){
        Target ext=out==null?null:out.target;
        if(ext!=null&&ext.valid()){sink.to(ext.surface(),ext.w,ext.h,ext.hz);return true;}
        Surface local=phone==null?null:phone.getSurface();
        if(local==null||!local.isValid()||pw<=0||ph<=0)return false;
        sink.to(local,pw,ph,refresh);return true;
    }
    GuestOutput(Activity activity,FrameLayout root,int at,Host host){
        this.activity=activity;this.host=host;displays=activity.getSystemService(DisplayManager.class);
        automatic=activity.getSharedPreferences("external-output",0).getBoolean("auto-single",true);
        zh=Locale.getDefault().getLanguage().equals("zh");
        gesture=new GuestTrackpad(ui,host,ViewConfiguration.get(activity).getScaledTouchSlop(),activity.getResources().getDisplayMetrics().density);
        pad=new TextView(activity);pad.setGravity(Gravity.CENTER);pad.setTextSize(17);pad.setTextColor(0xffdce7ef);pad.setBackgroundColor(0xff16202a);
        pad.setVisibility(View.GONE);pad.setFocusableInTouchMode(true);
        pad.setOnTouchListener((v,e)->{
            if(e.isFromSource(InputDevice.SOURCE_MOUSE))return host.pointer(v,e,false);
            if(e.getActionMasked()==MotionEvent.ACTION_DOWN)v.requestUnbufferedDispatch(e);
            return gesture.onTouch(e);
        });
        pad.setOnGenericMotionListener((v,e)->e.isFromSource(InputDevice.SOURCE_MOUSE)&&host.pointer(v,e,false));
        pad.setPointerIcon(PointerIcon.getSystemIcon(activity,PointerIcon.TYPE_NULL));
        root.addView(pad,at,new FrameLayout.LayoutParams(-1,-1));
        switcher=new Button(activity);switcher.setAllCaps(false);switcher.setVisibility(View.GONE);
        FrameLayout.LayoutParams lp=new FrameLayout.LayoutParams(-2,-2,Gravity.BOTTOM|Gravity.END);
        int gap=Math.round(12*activity.getResources().getDisplayMetrics().density);lp.setMargins(gap,gap,gap,gap);root.addView(switcher,lp);
        switcher.setOnClickListener(v->choose());
        switcher.setOnLongClickListener(v->{closePicker();picker=new AlertDialog.Builder(activity)
            .setTitle(zh?"自动外屏":"Auto external display")
            .setMessage(zh?"启动或插接时，一个公开演示显示器即自动启用；可能包括已连接的无线屏。多个显示器时手动选。":"A unique public presentation display is selected automatically (may include an already connected wireless display); multiple displays require selection.")
            .setPositiveButton(zh?"开启":"Enable",(d,w)->auto(true)).setNegativeButton(zh?"关闭":"Disable",(d,w)->auto(false)).create();picker.show();return true;});
        // Before either window has supplied a Surface and before Main starts its boot worker.
        boot=DesktopGeometry.display(pick(candidates()));
    }
    void refreshPad(){
        Target t=target;if(t==null)return;
        String size=host.guestSize();
        pad.setText((zh?"鸿蒙触控板\n单指移动 · 轻点左键 · 长按拖动\n双指轻点右键 · 双指滚动":"Guest trackpad\nMove · tap · hold to drag\nTwo fingers: right click or scroll")
            +"\n"+(zh?"外屏缓冲 ":"Display buffer ")+t.w+"×"+t.h+(size.isEmpty()?"":"\n"+size));
    }
    private void auto(boolean yes){
        automatic=yes;activity.getSharedPreferences("external-output",0).edit().putBoolean("auto-single",yes).apply();phoneOnly=!yes;selected=-1;sync();
    }
    private ArrayList<Display> candidates(){
        ArrayList<Display> ds=new ArrayList<>();Display here=activity.getDisplay();
        if(here==null||displays==null)return ds;
        for(Display d:displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)){
            if(d.isValid()&&d.getState()!=Display.STATE_OFF&&d.getDisplayId()!=Display.DEFAULT_DISPLAY&&d.getDisplayId()!=here.getDisplayId()&&
                (d.getFlags()&Display.FLAG_PRIVATE)==0&&DesktopGeometry.display(d)!=null)ds.add(d);
        }
        return ds;
    }
    private Display pick(ArrayList<Display> ds){
        if(phoneOnly)return null;
        for(Display d:ds)if(d.getDisplayId()==selected&&selected!=failed)return d;
        return automatic&&ds.size()==1&&ds.get(0).getDisplayId()!=failed?ds.get(0):null;
    }
    void start(){if(started||displays==null)return;started=true;displays.registerDisplayListener(this,ui);sync();}
    void stop(){if(!started)return;started=false;displays.unregisterDisplayListener(this);closePicker();close();switcher.setVisibility(View.GONE);boot=null;}
    void pause(boolean yes){if(paused==yes)return;paused=yes;sync();}
    void cancelGesture(){gesture.cancel();}
    @Override public void onDisplayAdded(int id){sync();}
    @Override public void onDisplayRemoved(int id){
        // Unplugging one selected monitor must not transfer the guest to a different already-connected display.
        if(showing!=null&&showing.getDisplay().getDisplayId()==id)phoneOnly=true;
        if(id==selected)selected=-1;if(id==failed)failed=-1;closePicker();sync();
    }
    @Override public void onDisplayChanged(int id){
        sync();WindowOnDisplay w=showing;
        if(w!=null&&w.getDisplay().getDisplayId()==id)w.updateMode();
    }
    private void sync(){
        if(!started||paused||activity.isFinishing()||activity.isDestroyed()){
            closePicker();close();boot=null;switcher.setVisibility(View.GONE);return;
        }
        ArrayList<Display> ds=candidates();
        boolean still=false;
        if(showing!=null)for(Display d:ds)still|=d.getDisplayId()==showing.getDisplay().getDisplayId();
        if(!still||phoneOnly)close();
        if(ds.isEmpty()){phoneOnly=false;selected=failed=-1;}
        if(showing==null){Display d=pick(ds);boot=DesktopGeometry.display(d);if(d!=null)open(d);}
        boot=showing!=null?DesktopGeometry.display(showing.getDisplay()):null;
        switcher.setVisibility(ds.isEmpty()?View.GONE:View.VISIBLE);
        switcher.setText(showing==null?(zh?"投到外屏":"Use display"):(zh?"返回手机":"Use phone"));
    }
    private void choose(){
        if(showing!=null){phoneOnly=true;selected=-1;close();sync();return;}
        ArrayList<Display> ds=candidates();if(ds.isEmpty()){sync();return;}
        if(ds.size()==1){failed=-1;selected=ds.get(0).getDisplayId();phoneOnly=false;sync();return;}
        closePicker();String[] names=new String[ds.size()];
        for(int i=0;i<names.length;i++){Display d=ds.get(i);DesktopGeometry g=DesktopGeometry.display(d);names[i]=d.getName()+(g==null?"":"  "+g.w+"×"+g.h);}
        picker=new AlertDialog.Builder(activity).setTitle(zh?"选择外屏":"Choose display").setItems(names,(d,i)->{
            if(started&&!paused&&ds.get(i).isValid()){phoneOnly=false;failed=-1;selected=ds.get(i).getDisplayId();sync();}
        }).create();picker.show();
    }
    private void closePicker(){if(picker!=null){picker.dismiss();picker=null;}}
    private void open(Display d){
        if(showing!=null)return;
        try{
            WindowOnDisplay w=new WindowOnDisplay(d);showing=w;
            w.setOnDismissListener(dialog->{if(showing==w){showing=null;failed=d.getDisplayId();boot=null;clear();host.focusChanged(false);sync();}});
            w.show();
        }catch(WindowManager.InvalidDisplayException|WindowManager.BadTokenException|SecurityException e){failed=d.getDisplayId();close();boot=null;}
    }
    private void clear(){
        gesture.cancel();Target old=target;target=null;pad.setVisibility(View.GONE);
        if(old!=null)host.routeChanged();
    }
    private void close(){
        WindowOnDisplay old=showing;showing=null;boot=null;clear();
        if(old!=null){old.focused=false;old.dismiss();host.focusChanged(false);}
    }
    private final class WindowOnDisplay extends Presentation implements SurfaceHolder.Callback {
        private SurfaceView view;
        private int requestedW,requestedH;
        private boolean focused;
        WindowOnDisplay(Display display){super(activity,display);setCancelable(false);setCanceledOnTouchOutside(false);}
        @Override protected void onCreate(Bundle b){
            super.onCreate(b);
            Window win=getWindow();
            if(win!=null){
                win.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(Color.BLACK));
                win.clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE);
                win.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON|WindowManager.LayoutParams.FLAG_FULLSCREEN);
                win.setLayout(-1,-1);win.setDecorFitsSystemWindows(false);
            }
            view=new SurfaceView(getContext());view.setFocusable(true);view.setFocusableInTouchMode(true);
            view.setPointerIcon(PointerIcon.getSystemIcon(getContext(),PointerIcon.TYPE_NULL));view.getHolder().addCallback(this);
            setContentView(view);view.requestFocus();updateMode();hideBars();
        }
        private void hideBars(){
            Window w=getWindow();if(w!=null){WindowInsetsController c=w.getInsetsController();if(c!=null){c.hide(WindowInsets.Type.systemBars());c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);}}
        }
        void updateMode(){
            DesktopGeometry g=DesktopGeometry.display(getDisplay());
            if(showing!=this||g==null||view==null)return;boot=g;
            if(g.w!=requestedW||g.h!=requestedH){
                requestedW=g.w;requestedH=g.h;view.getHolder().setFixedSize(g.w,g.h);
            }
            Target t=target;
            if(t!=null&&t.holder==view.getHolder()&&t.hz!=g.hz){target=new Target(t.holder,t.w,t.h,g.hz);host.routeChanged();refreshPad();}
        }
        @Override public void onWindowFocusChanged(boolean yes){super.onWindowFocusChanged(yes);focused=yes;if(yes)hideBars();if(showing==this)host.focusChanged(yes);}
        @Override public boolean dispatchKeyEvent(KeyEvent e){return (showing==this&&active()&&host.key(e))||super.dispatchKeyEvent(e);}
        private boolean forward(MotionEvent e){
            if(showing!=this||!active()||view==null||view.getWidth()<1||view.getHeight()<1)return false;
            int[] pos=new int[2];view.getLocationInWindow(pos);
            MotionEvent local=MotionEvent.obtain(e);local.offsetLocation(-pos[0],-pos[1]);boolean used=host.pointer(view,local,true);local.recycle();return used;
        }
        @Override public boolean dispatchTouchEvent(MotionEvent e){return forward(e)||super.dispatchTouchEvent(e);}
        @Override public boolean dispatchGenericMotionEvent(MotionEvent e){return (e.isFromSource(InputDevice.SOURCE_MOUSE)&&forward(e))||super.dispatchGenericMotionEvent(e);}
        @Override public void surfaceCreated(SurfaceHolder h){}
        @Override public void surfaceChanged(SurfaceHolder h,int fmt,int w,int n){
            if(showing!=this||!started||paused||w<=0||n<=0||h.getSurface()==null||!h.getSurface().isValid())return;
            DesktopGeometry g=DesktopGeometry.display(getDisplay());if(g==null)return;
            Target next=new Target(h,w,n,g.hz),prior=target;
            if(prior!=null&&prior.holder==h&&prior.w==w&&prior.h==n&&prior.hz==g.hz)return;
            target=next;pad.setVisibility(View.VISIBLE);refreshPad();host.routeChanged();
        }
        @Override public void surfaceDestroyed(SurfaceHolder h){Target t=target;if(showing==this&&t!=null&&t.holder==h)clear();}
    }
}
