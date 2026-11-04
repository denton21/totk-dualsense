#include "game_map.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[0x3000];
static int read_map(uint64_t at,void *out,size_t size){if(at<0x10000000 || at+size>0x10003000)return 0;memcpy(out,memory+at-0x10000000,size);return 1;}
int main(void){
    uint64_t type=0x700372b158ull;uint32_t flags=0x1200;int zoom=2;float x=12.5f,y=-30,scale=.5f;
    memcpy(memory,&type,8);memcpy(memory+0x198,&flags,4);memcpy(memory+0x2b4,&zoom,4);memcpy(memory+0x2c8,&x,4);memcpy(memory+0x2cc,&y,4);
    memcpy(memory+0x2bc,&scale,4);
    for(int i=0;i<3;i++){
        uint64_t pane=0x10001000+0x200*i,control=pane+0x80;
        memcpy(memory+0x248+0x10*i,&pane,8);memcpy(memory+0x1020+0x200*i,&control,8);
    }
    GameMapView view;
    assert(game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));assert(view.zoom==2 && view.x==12.5f);
    float centers[6],half[6];game_map_drag(&view,.1f,-.1f,centers);
    assert(fabsf(centers[0]-132.5f)<.001f && fabsf(centers[1]+150)<.001f);
    for(int i=1;i<3;i++)assert(centers[2*i]==centers[0] && centers[2*i+1]==centers[1]);
    GameMapView small=view;small.scale*=.5f;game_map_drag(&small,.1f,-.1f,half);
    assert(fabsf((half[0]-small.x)*small.scale-(centers[0]-view.x)*view.scale)<.001f);
    small=view;game_map_drag(&small,.05f,-.05f,half);small.x=half[0];small.y=half[1];game_map_drag(&small,.05f,-.05f,half);
    for(int i=0;i<6;i++)assert(fabsf(centers[i]-half[i])<.001f); // no polling-rate dependence
    small.x=4999;small.y=-3999;game_map_drag(&small,1,-1,half);assert(half[0]==5000 && half[1]==-4000);
    scale=0;memcpy(memory+0x2bc,&scale,4);assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));
    scale=.5f;memcpy(memory+0x2bc,&scale,4);
    flags=0;memcpy(memory+0x198,&flags,4);assert(game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));
    flags=0x101200;memcpy(memory+0x198,&flags,4);assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));
    flags=0x1200;memcpy(memory+0x198,&flags,4);memory[0xc4c]=1;assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));memory[0xc4c]=0;
    for(int i=0;i<3;i++){
        memory[0x1111+0x200*i]=1;assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));memory[0x1111+0x200*i]=0;
    }
    assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1500000000,read_map,&view));
    type++;memcpy(memory,&type,8);assert(!game_map_read(0x7000000000ull,0x10000000,1000000000,1050000000,read_map,&view));
    assert(!game_map_read(0x7000000000ull,0,1000000000,1050000000,read_map,&view));
    puts("PASS: direct drag, equal screen travel across zooms, polling independence, coherent center buffers, world limits; live map, input block, popup panes, modal, stale callback and invalid pointer gates.");return 0;
}
