#include "game_health.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned char memory[0x20000];
static uint64_t manager;
static int read_fake(uint64_t at,void *out,size_t n){
    if(at==0x3ad66b0 && n==8){memcpy(out,&manager,8);return manager!=0;}
    if(at<0x10000 || at+n>0x10000+sizeof memory)return 0;
    memcpy(out,memory+at-0x10000,n);return 1;
}
static void put(uint64_t at,uint64_t v,size_t n){memcpy(memory+at-0x10000,&v,n);}
static void insert(uint64_t table,uint32_t hash,uint32_t index){
    unsigned slot=hash%11;
    uint32_t key;
    while(read_fake(table+slot*8,&key,4)&&key)slot=(slot+1)%11;
    put(table+slot*8,hash,4);put(table+slot*8+4,index,4);
}
int main(void){
    int32_t life=0,max=0;
    assert(!game_health_read(0,read_fake,&life,&max));
    manager=0x10000;
    put(manager+0xe0,0x11000,8);put(manager+0xec,11,4);put(manager+0xd0,2,4);put(manager+0xd8,0x12000,8);
    // Force a collision before the life key. A direct hash-slot lookup would return the wrong value.
    put(0x11000+(0x31ab5580u%11)*8,123,4);
    insert(0x11000,0x31ab5580u,0);insert(0x11000,0xfbe01da1u,1);
    put(0x12000+0x1c,8,4);put(0x12000+40+0x1c,12,4);
    assert(game_health_read(0,read_fake,&life,&max)&&life==8&&max==12);
    put(0x12000+40+0x1c,0,4);assert(!game_health_read(0,read_fake,&life,&max));
    put(0x12000+40+0x1c,12,4);
    put(manager+0xe0,0,8);
    put(manager+0x140,0x13000,8);put(manager+0x14c,11,4);put(manager+0x130,2,4);put(manager+0x138,0x14000,8);
    insert(0x13000,0x31ab5580u,0);insert(0x13000,0xfbe01da1u,1);
    put(0x14000+0x28,0x15000,8);put(0x14000+64+0x28,0x15004,8);put(0x15000,4,4);put(0x15004,16,4);
    assert(game_health_read(0,read_fake,&life,&max)&&life==4&&max==16);
    put(0x14000+0x28,0,8);assert(!game_health_read(0,read_fake,&life,&max));
    puts("PASS: S32 health source, hash collisions, direct and indirect values, uninitialized state, invalid pointers.");
    return 0;
}
