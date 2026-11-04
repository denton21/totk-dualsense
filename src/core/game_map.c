#include "game_map.h"
#include <math.h>
#include <string.h>
int game_map_read(uint64_t base,uint64_t screen,uint64_t seen,uint64_t now,MapRead read,GameMapView *v){
    memset(v,0,sizeof *v);
    if(!screen || !seen || now<seen || now-seen>100000000ull)return 0;
    uint64_t type=0;uint8_t modal=1;
    if(!read(screen,&type,8) || type!=base+0x372b158)return 0; // Verified UIMapScreen vtable, game 1.4.3.
    if(!read(screen+0x198,&v->flags,4) || !read(screen+0xcb0,&v->local_flags,4) ||
       !read(screen+0xc4c,&modal,1) || !read(screen+0x2b4,&v->zoom,4) ||
       !read(screen+0x2bc,&v->scale,4) || !read(screen+0x2c8,&v->x,4) || !read(screen+0x2cc,&v->y,4))return 0;
    // Its three popup panes take input before the ordinary map controls in main+0x2154790.
    for(int i=0;i<3;i++){
        uint64_t pane=0,control=0;uint8_t state=1;
        if(!read(screen+0x248+0x10*i,&pane,8) || !read(pane+0x20,&control,8) ||
           !read(control+0x91,&state,1) || state)return 0;
    }
    // 0x1200 is an opening transition, not an open-screen flag: flags are zero on the interactive map.
    return !((v->flags|v->local_flags)&0xf00000) && !modal &&
           v->zoom>=0 && v->zoom<=4 && isfinite(v->x) && isfinite(v->y) && isfinite(v->scale) && v->scale>.00001f;
}

void game_map_drag(const GameMapView *v,float dx,float dy,float centers[6]){
    // The map renderer multiplies world distances by this live, interpolated zoom scale.
    // Apply equal screen-space travel at every zoom; keep the original map's world limits.
    float x=fmaxf(-5000,fminf(5000,v->x+dx*600.f/v->scale));
    float y=fmaxf(-4000,fminf(4000,v->y+dy*600.f/v->scale));
    // Target, displayed and previous center advance together, bypassing stick deadzone and easing.
    for(int i=0;i<3;i++){centers[2*i]=x;centers[2*i+1]=y;}
}
