#include "map_gestures.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static MapGestureOutput update(MapGestures *s,int ms,int enabled,int click,MapFinger a,MapFinger b){MapFinger f[2]={a,b};return map_gestures_update(s,1000000000ull+(uint64_t)ms*1000000,enabled,click,f);}
int main(void){
    MapGestures s={0};MapFinger up={0},a={1,.2f,.4f},b={1,.8f,.4f};MapGestureOutput o;
    update(&s,0,0,0,a,up);a.x=.4f;o=update(&s,10,0,0,a,up);assert(!o.pan_x && !o.zoom && !o.center);
    update(&s,20,1,0,up,up);a.x=.2f;update(&s,30,1,0,a,up);a.x=.3f;o=update(&s,50,1,0,a,up);assert(fabsf(o.pan_x-.1f)<.0001f);
    o=update(&s,60,1,0,a,up);assert(!o.pan_x);
    update(&s,70,1,0,up,up);a.x=.2f;update(&s,100,1,0,a,b);a.x=.3f;b.x=.7f;
    o=update(&s,120,1,0,a,b);assert(o.zoom==1 && !o.pan_x);
    a.x=.15f;b.x=.85f;o=update(&s,140,1,0,a,b);assert(!o.zoom && !o.pan_x);
    o=update(&s,150,1,0,a,up);assert(!o.pan_x && !o.zoom && !o.center); // second finger lifts without a jump
    update(&s,160,1,0,up,up);
    a.x=.3f;b.x=.7f;update(&s,170,1,0,a,b);
    a.x=.2f;b.x=.8f;o=update(&s,180,1,0,a,b);assert(o.zoom==-1);
    a.x=.05f;b.x=.95f;o=update(&s,190,1,0,a,b);assert(!o.zoom);
    update(&s,195,1,0,up,up);
    a.x=.47f;b.x=.53f;update(&s,200,1,0,a,b);
    a.x=.46f;b.x=.54f;o=update(&s,210,1,0,a,b);assert(!o.zoom);
    update(&s,220,1,0,up,up);
    a.x=.2f;b.x=.8f;update(&s,230,1,0,a,b);
    a.x=.23f;b.x=.77f;o=update(&s,240,1,0,a,b);assert(!o.zoom); // a small pinch does not change the map
    a.x=.49f;b.x=.51f;o=update(&s,250,1,0,a,b);assert(o.zoom==1); // even a full squeeze is only one level
    update(&s,260,1,0,a,up);a.x=.2f;b.x=.8f;o=update(&s,270,1,0,a,b);assert(!o.zoom);
    update(&s,280,1,0,up,up);
    map_gestures_reset(&s);a=(MapFinger){1,.5f,.5f};
    update(&s,200,1,0,a,up);o=update(&s,240,1,0,up,up);assert(!o.center);
    update(&s,340,1,0,a,up);o=update(&s,380,1,0,up,up);assert(o.center);
    o=update(&s,400,1,0,up,up);assert(!o.center);
    update(&s,500,1,1,a,up);a.x=.9f;o=update(&s,520,1,0,a,up);assert(!o.pan_x && !o.center);
    update(&s,540,1,0,up,up);update(&s,560,1,0,a,up);a.x=.8f;o=update(&s,580,1,0,a,up);assert(o.pan_x<0);
    o=update(&s,600,0,0,a,up);assert(!o.pan_x && !o.zoom && !o.center);
    a.x=NAN;o=update(&s,620,1,0,a,up);assert(!o.pan_x && !o.zoom);
    puts("PASS: map-only pan, one level per pinch until all contacts lift, tiny pinch rejection, both directions, two-to-one continuity, double-tap center, click suppression, invalid contacts.");return 0;
}
