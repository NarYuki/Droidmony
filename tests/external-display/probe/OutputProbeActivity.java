// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;

import android.app.Activity;
import android.graphics.*;
import android.os.Bundle;
import android.view.*;
import android.widget.*;

/** Independent test framebuffer, not a guest emulator. Actual selected Surface and input are exercised. */
public final class OutputProbeActivity extends Activity implements GuestOutput.Host,SurfaceHolder.Callback {
    GuestOutput output;SurfaceView phone;float x=.5f,y=.5f;boolean held;
    int leftClicks,rightClicks,wheel,keyCount,draws,buttons;String last="";
    DesktopGeometry source;Bitmap framebuffer;
    private final Paint ink=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
    @Override public void onCreate(Bundle b){
        super.onCreate(b);FrameLayout root=new FrameLayout(this);phone=new SurfaceView(this);
        phone.getHolder().addCallback(this);phone.setOnTouchListener((v,e)->pointer(v,e,false));root.addView(phone);
        output=new GuestOutput(this,root,1,this);
        // Snapshot the selected display before the Surface callbacks, like Main's guest boot.
        source=output.desktopBootGeometry();
        Button reset=new Button(this);reset.setText("重新初始化测试画布");reset.setOnClickListener(v->{source=output.desktopBootGeometry();if(source==null&&phone.getWidth()>0&&phone.getHeight()>0)source=new DesktopGeometry(phone.getWidth(),phone.getHeight(),60,160);free();draw();output.refreshPad();});
        root.addView(reset,new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.START));
        setContentView(root);
    }
    @Override protected void onStart(){super.onStart();output.start();}
    @Override protected void onStop(){output.stop();super.onStop();}
    @Override protected void onDestroy(){free();super.onDestroy();}
    void free(){if(framebuffer!=null){framebuffer.recycle();framebuffer=null;}}
    @Override public void surfaceCreated(SurfaceHolder h){}
    @Override public void surfaceChanged(SurfaceHolder h,int fmt,int w,int n){if(source==null&&DesktopGeometry.acceptable(w,n))source=new DesktopGeometry(w,n,60,160);draw();}
    @Override public void surfaceDestroyed(SurfaceHolder h){}
    @Override public void routeChanged(){draw();}
    @Override public String guestSize(){return source==null?"":"测试画布 "+source.w+"×"+source.h+"（非鸿蒙）";}
    @Override public void focusChanged(boolean yes){if(!yes){held=false;buttons=0;}draw();}
    @Override public void move(int dx,int dy){if(source==null)return;x=Math.max(0,Math.min(1,x+(float)dx/source.w));y=Math.max(0,Math.min(1,y+(float)dy/source.h));draw();}
    @Override public void button(int i,boolean down){if(i==0)held=down;if(!down){if(i==0)leftClicks++;else rightClicks++;}draw();}
    @Override public void wheel(int ticks){wheel+=ticks;draw();}
    @Override public boolean key(KeyEvent e){if(e.getKeyCode()==KeyEvent.KEYCODE_BACK)return false;if(e.getAction()==KeyEvent.ACTION_DOWN){keyCount++;last=KeyEvent.keyCodeToString(e.getKeyCode());draw();}return true;}
    @Override public boolean onKeyDown(int code,KeyEvent e){return code!=KeyEvent.KEYCODE_BACK&&key(e)||super.onKeyDown(code,e);}
    @Override public boolean pointer(View v,MotionEvent e,boolean external){
        if(v.getWidth()==0||v.getHeight()==0||source==null)return false;
        float s=Math.min((float)v.getWidth()/source.w,(float)v.getHeight()/source.h),l=(v.getWidth()-s*source.w)/2,t=(v.getHeight()-s*source.h)/2;
        x=Math.max(0,Math.min(1,(e.getX()-l)/(source.w*s)));y=Math.max(0,Math.min(1,(e.getY()-t)/(source.h*s)));
        if(e.isFromSource(InputDevice.SOURCE_MOUSE)){
            if(e.getActionMasked()==MotionEvent.ACTION_SCROLL)wheel+=Math.round(e.getAxisValue(MotionEvent.AXIS_VSCROLL));
            int next=e.getButtonState()&3;
            if(e.getActionMasked()==MotionEvent.ACTION_UP||e.getActionMasked()==MotionEvent.ACTION_CANCEL)next=0;
            if((buttons&1)!=0&&(next&1)==0)leftClicks++;
            if((buttons&2)!=0&&(next&2)==0)rightClicks++;
            buttons=next;held=(buttons&1)!=0;
        }else if(e.getActionMasked()==MotionEvent.ACTION_UP)leftClicks++;
        draw();return true;
    }
    private void draw(){
        if(output==null||phone==null||source==null)return;
        GuestOutput.Target t=output.target;SurfaceHolder holder=t!=null&&t.valid()?t.holder:phone.getHolder();
        if(holder==null||holder.getSurface()==null||!holder.getSurface().isValid())return;
        Canvas target;try{target=holder.lockCanvas();}catch(RuntimeException e){return;}if(target==null)return;
        try{
            if(framebuffer==null)framebuffer=Bitmap.createBitmap(source.w,source.h,Bitmap.Config.ARGB_8888);
            Canvas c=new Canvas(framebuffer);int w=framebuffer.getWidth(),n=framebuffer.getHeight();c.drawColor(0xff112131);
            float d=Math.max(1,Math.min(w,n)/450f);ink.setColor(0xff26435d);
            for(int i=0;i<w;i+=Math.max(1,(int)(32*d)))c.drawLine(i,0,i,n,ink);
            for(int i=0;i<n;i+=Math.max(1,(int)(32*d)))c.drawLine(0,i,w,i,ink);
            ink.setColor(0xffbee5ff);ink.setTextSize(19*d);
            c.drawText("外屏原生尺寸验收 · 测试画布（非鸿蒙）",16*d,40*d,ink);
            ink.setTextSize(14*d);c.drawText("实际分配画布 "+w+"×"+n+" · 实际 Surface "+target.getWidth()+"×"+target.getHeight(),16*d,70*d,ink);
            c.drawText("左键 "+leftClicks+"  右键 "+rightClicks+"  滚轮 "+wheel+"  键盘 "+keyCount+" "+last,16*d,100*d,ink);
            ink.setColor(held?0xffffb467:0xff74f3c3);c.drawCircle(x*w,y*n,10*d,ink);
            target.drawColor(Color.BLACK);float scale=Math.min((float)target.getWidth()/w,(float)target.getHeight()/n),l=(target.getWidth()-w*scale)/2,top=(target.getHeight()-n*scale)/2;
            target.drawBitmap(framebuffer,null,new RectF(l,top,l+w*scale,top+n*scale),ink);draws++;
        }catch(OutOfMemoryError oom){target.drawColor(Color.BLACK);free();}
        finally{holder.unlockCanvasAndPost(target);}
    }
}
