// SPDX-License-Identifier: AGPL-3.0-only
package moe.n4tsu.ash;

import android.graphics.Point;
import android.util.DisplayMetrics;
import android.view.Display;

/** Immutable geometry, measured from the active physical display mode, separate from view and Surface dimensions. */
final class DesktopGeometry {
    final int w,h,hz,dpi;
    DesktopGeometry(int w,int h,int hz,int dpi){this.w=w;this.h=h;this.hz=hz;this.dpi=dpi;}
    static boolean acceptable(int w,int h){return w>=2&&h>=2&&w<=8192&&h<=8192&&(long)w*h<=16777216;}
    static int ppi(float x,float y,int fallback){
        return x>=100&&x<=800&&y>=100&&y<=800&&Math.max(x,y)/Math.min(x,y)<1.5f
            ? Math.round((x+y)/2):Math.max(120,Math.min(640,fallback));
    }
    static DesktopGeometry display(Display d){
        if(d==null||!d.isValid()||d.getState()==Display.STATE_OFF)return null;
        Display.Mode m=d.getMode(); if(m==null)return null;
        Point logical=new Point();d.getRealSize(logical);
        int w=m.getPhysicalWidth(),h=m.getPhysicalHeight();
        // Physical modes are in panel orientation; Android's current view can be rotated.
        if(logical.x>0&&logical.y>0&&((w>=h)!=(logical.x>=logical.y))){int t=w;w=h;h=t;}
        if(!acceptable(w,h))return null;
        DisplayMetrics dm=new DisplayMetrics();d.getRealMetrics(dm);
        return new DesktopGeometry(w,h,Math.max(1,Math.min(1000,Math.round(m.getRefreshRate()))),ppi(dm.xdpi,dm.ydpi,dm.densityDpi));
    }
    // These are PC guest startup dimensions. Keep the existing landscape desktop on portrait monitors rather than inventing a new guest orientation.
    DesktopGeometry desktop(){return w>=h?this:new DesktopGeometry(h,w,hz,dpi);}
    static DesktopGeometry unpack(long n){
        if(n==0)return null;
        int w=(int)((n>>>48)&65535),h=(int)((n>>>32)&65535),hz=(int)((n>>>16)&65535),dpi=(int)(n&65535);
        return acceptable(w,h)&&hz>0&&dpi>0?new DesktopGeometry(w,h,hz,dpi):null;
    }
    long packed(){return ((long)w<<48)|((long)h<<32)|((long)hz<<16)|dpi;}
}
