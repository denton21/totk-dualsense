#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int (*MapRead)(uint64_t,void *,size_t);
typedef struct { int zoom;float x,y,scale;uint32_t flags,local_flags; } GameMapView;
int game_map_read(uint64_t base,uint64_t screen,uint64_t seen,uint64_t now,MapRead read,GameMapView *view);
void game_map_drag(const GameMapView *view,float dx,float dy,float centers[6]);
