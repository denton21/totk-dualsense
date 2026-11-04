#include "game_health.h"

// 1.4.3 main+0x61fdd0 is the game's S32 lookup. The HUD calls it with these exact key hashes.
static int lookup(uint64_t manager,uint32_t hash,HealthRead read,int32_t *value) {
    const unsigned map_offsets[2]={0xe0,0x140},capacity_offsets[2]={0xec,0x14c};
    const unsigned count_offsets[2]={0xd0,0x130},pool_offsets[2]={0xd8,0x138};
    for(int kind=0;kind<2;kind++) {
        uint64_t table=0,pool=0;uint32_t capacity=0,count=0;
        if(!read(manager+map_offsets[kind],&table,8)||!read(manager+capacity_offsets[kind],&capacity,4)||
           !read(manager+count_offsets[kind],&count,4)||!read(manager+pool_offsets[kind],&pool,8))return 0;
        if(!table||!pool||!capacity||capacity>4000000||count>4000000)continue;
        uint32_t slot=hash%capacity;
        for(uint32_t probe=0;probe<capacity && probe<256;probe++) {
            uint32_t entry[2];
            if(!read(table+(uint64_t)slot*8,entry,8))return 0;
            if(entry[0]==hash) {
                if(entry[1]>=count)return 0;
                uint64_t at=pool+(uint64_t)entry[1]*(kind?64:40);
                if(!kind)return read(at+0x1c,value,4);
                uint64_t pointer=0;
                return read(at+0x28,&pointer,8)&&pointer&&read(pointer,value,4);
            }
            if(!entry[0])break;
            slot=(slot+1)%capacity;
        }
    }
    return 0;
}

int game_health_read(uint64_t base,HealthRead read,int32_t *life,int32_t *maximum) {
    uint64_t manager=0;
    if(!read(base+0x3ad66b0,&manager,8)||!manager)return 0;
    if(!lookup(manager,0x31ab5580u,read,life)||!lookup(manager,0xfbe01da1u,read,maximum))return 0;
    return *life>=0 && *maximum>0 && *maximum<=40000 && *life<=40000;
}
