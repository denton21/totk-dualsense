#include "map_gestures.h"
#include <math.h>
#include <string.h>

void map_gestures_reset(MapGestures *s){memset(s,0,sizeof *s);}
static int valid(MapFinger f){return f.down && isfinite(f.x) && isfinite(f.y) && f.x>=0 && f.x<=1 && f.y>=0 && f.y<=1;}
static float distance(float x,float y){return hypotf(x,y*.5625f);}
MapGestureOutput map_gestures_update(MapGestures *s,uint64_t now,int enabled,int click,const MapFinger fingers[2]){
    MapGestureOutput out={0};
    int first=valid(fingers[0]),second=valid(fingers[1]),count=first+second;
    if(!enabled || (s->last_at && now<s->last_at)){
        map_gestures_reset(s);s->suppress=click || count;s->last_at=now;return out;
    }
    s->last_at=now;
    if(click)s->suppress=1;
    if(s->suppress){
        s->count=0;s->tap_at=0;s->pinched=0;s->drag=0;
        if(!click && !count)s->suppress=0;
        return out;
    }
    if(count==2){
        float span=distance(fingers[0].x-fingers[1].x,fingers[0].y-fingers[1].y);
        if(s->count!=2 || s->distance<.10f)s->distance=span;
        if(!s->pinched && s->distance>=.10f){
            float change=s->distance-span,threshold=fmaxf(.08f,s->distance*.30f);
            if(fabsf(change)>=threshold){out.zoom=change>0?1:-1;s->pinched=1;}
        }
        s->tap_at=0;s->drag=1;
    }else if(count==1){
        int finger=first?0:1;float x=fingers[finger].x,y=fingers[finger].y;
        if(s->count!=1 || s->finger!=finger){
            s->start_x=s->last_x=x;s->start_y=s->last_y=y;s->down_at=now;
            s->drag=s->count==2;
        }else{
            float travel=distance(x-s->start_x,y-s->start_y);
            if(!s->drag && travel>.012f){s->drag=1;out.pan_x=x-s->start_x;out.pan_y=y-s->start_y;}
            else if(s->drag){out.pan_x=x-s->last_x;out.pan_y=y-s->last_y;}
            s->last_x=x;s->last_y=y;
            if(s->drag)s->tap_at=0;
        }
        s->finger=finger;
    }else{
        if(s->count==1 && !s->drag && now>=s->down_at && now-s->down_at<=220000000ull){
            if(s->tap_at && now>=s->tap_at && now-s->tap_at<=300000000ull && distance(s->start_x-s->tap_x,s->start_y-s->tap_y)<.08f){out.center=1;s->tap_at=0;}
            else{s->tap_at=now;s->tap_x=s->start_x;s->tap_y=s->start_y;}
        }
        s->drag=0;s->pinched=0;
    }
    s->count=count;
    return out;
}
