#pragma once
#include <stdint.h>
typedef struct { int down;float x,y; } MapFinger;
typedef struct { float pan_x,pan_y;int zoom,center; } MapGestureOutput;
typedef struct {
    int count,finger,drag,suppress,pinched;
    float last_x,last_y,start_x,start_y,distance;
    float tap_x,tap_y;
    uint64_t down_at,tap_at,last_at;
} MapGestures;
void map_gestures_reset(MapGestures *state);
MapGestureOutput map_gestures_update(MapGestures *state,uint64_t now,int enabled,int click,const MapFinger fingers[2]);
