#pragma once
#include "rotation.h"

// Last properties submitted for one visible buffer layer, under the screen lock.
struct Placement {
  enum { Geometry=1, Blend=2, Alpha=4 };
  ARect source,destination;
  int transform,transparency;
  float opacity;
  bool valid;

  static bool same(ARect a,ARect b){ return a.l==b.l&&a.t==b.t&&a.r==b.r&&a.b==b.b; }
  int update(ARect src,ARect dst,int turn,int blend,float alpha){
    int changed=0;
    if(!valid||transform!=turn||!same(source,src)||!same(destination,dst)){
      source=src; destination=dst; transform=turn; changed|=Geometry;
    }
    if(!valid||transparency!=blend){ transparency=blend; changed|=Blend; }
    if(!valid||opacity!=alpha){ opacity=alpha; changed|=Alpha; }
    valid=true;
    return changed;
  }
};
