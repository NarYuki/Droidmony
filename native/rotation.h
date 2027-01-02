#pragma once
struct ARect{ int l,t,r,b; };

// HarmonyOS reports rectangles on its fixed physical panel. Only Android's surface turns.
struct Viewport {
  int w,h,rotation;
  enum Mode { Fit, Native, Stretch, Fill }; // shared DisplayMode
  double scaleX,scaleY,left,top;
  void fit(int panelW,int panelH,int surfaceW,int surfaceH,int r,int mode=Fit){
    w=panelW; h=panelH; rotation=r&3;
    int width=rotation&1?h:w,height=rotation&1?w:h;
    double sx=(double)surfaceW/width,sy=(double)surfaceH/height;
    switch(mode){
      case Native: scaleX=scaleY=1; break;
      case Stretch: scaleX=sx; scaleY=sy; break;
      case Fill: scaleX=scaleY=sx>sy?sx:sy; break;
      default: scaleX=scaleY=sx<sy?sx:sy;
    }
    left=(surfaceW-width*scaleX)/2; top=(surfaceH-height*scaleY)/2;
  }
  // The ANativeWindowTransform of a picture that HarmonyOS itself wants turned clockwise by so many quarters (a page on its side).
  // Display.getRotation() counts counterclockwise turns from panel to surface.
  int turned(int quarters)const{ const int tr[]={0,4,3,7}; return tr[(quarters+4-rotation)&3]; }
  ARect place(ARect d)const{
    switch(rotation){
      case 1:d={d.t,w-d.r,d.b,w-d.l}; break;
      case 2:d={w-d.r,h-d.b,w-d.l,h-d.t}; break;
      case 3:d={h-d.b,d.l,h-d.t,d.r}; break;
    }
    // Round shared edges, not widths, so adjacent layers still meet after a resize.
    auto edge=[](double v){ return (int)__builtin_floor(v+.5); };
    return {edge(left+d.l*scaleX),edge(top+d.t*scaleY),edge(left+d.r*scaleX),edge(top+d.b*scaleY)};
  }
};

// Where a point of a turned picture (0 to 1 from its left and top) lies in the picture before the turn.
static inline void unturn(int quarters,float&x,float&y){
  float a=x,b=y;
  switch(quarters&3){ case 1:x=b; y=1-a; break; case 2:x=1-a; y=1-b; break; case 3:x=1-b; y=a; break; }
}
