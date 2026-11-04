#include "sound_owner.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[0x30000];
static const uint64_t base=0x10000000;
static int recycle_asset;
static int read_fake(uint64_t at,void *out,size_t n){
    if(at<base || at-base+n>sizeof memory)return 0;memcpy(out,memory+at-base,n);
    if(recycle_asset && at==base+0xd000){uint64_t foreign=base+0x5100;memcpy(memory+0x7020,&foreign,8);recycle_asset=0;}
    return 1;
}
static void q(int at,uint64_t v){memcpy(memory+at,&v,8);}
static void d(int at,int v){memcpy(memory+at,&v,4);}
static void one(int head,int object,int offset){q(head,base+object+offset);q(head+8,base+object+offset);d(head+16,1);d(head+20,offset);q(object+offset,base+head);q(object+offset+8,base+head);}
int main(void){
    q(0x1218,base+0x2000);memcpy(memory+0x2000,"Player",7);q(0x1228,base+0x3000);
    q(0x3068,base+0x4000);q(0x4010,base+0x1000);q(0x4078,base+0x5000);
    one(0x5028,0x6000,0x10);q(0x6028,base+0x5000);
    one(0x6080,0x7000,8);q(0x7018,base+0x6000);q(0x7020,base+0x5000);q(0x7070,base+0x8000);d(0x7078,42);d(0x8008,42);
    q(0x80e8,base+0x9000);q(0x9008,base+0xa000);q(0xa0e0,base+0xb000);
    one(0xb0f0,0xc000,0x218);q(0xc080,base+0xd000);d(0xd014,0x10440000);q(0xd088,0x1825f2380);q(0xd090,8192);
    SoundOwners s;sound_owners_read(base+0x1000,read_fake,&s);assert(s.count==1);
    assert(sound_owner_match(&s,0x10440000,0x1825f2380,8192)==SOUND_OWNER_PLAYER);
    assert(sound_owner_match(&s,0x10440000,0x1825f2380+16,32));
    assert(!sound_owner_match(&s,0x10450000,0x1825f2380,8192)); // Reused voice ID, different renderer node.
    assert(!sound_owner_match(&s,0x10440000,0x1825f2381,8192)); // Different/oversized wave buffer.
    assert(!sound_owner_match(&s,0x10440000,0,0));
    recycle_asset=1;sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);q(0x7020,base+0x5000);
    d(0x8008,43);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);d(0x8008,42);
    q(0x7020,base+0x5100);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);q(0x7020,base+0x5000);
    q(0x4010,base+0x1100);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);q(0x4010,base+0x1000);
    d(0x5038,65);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);d(0x5038,1);
    q(0x3068,0);q(0x3230,base+0xe000);q(0xe018,base+0x1000);q(0xe070,base+0xf000);d(0xe078,7);q(0xf040,base+0x10000);d(0xf048,7);
    q(0x10228,base+0x3000);q(0x3068,base+0x4000);q(0x4010,base+0x10000);
    sound_owners_read(base+0x1000,read_fake,&s);assert(s.count==1 && s.voices[0].owner==SOUND_OWNER_EQUIPMENT);
    d(0xf048,8);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count); // Stale equipment actor link.
    q(0x3230,0);q(0x3410,base+0x27000);q(0x27018,base+0x1000);d(0x27038,1);d(0x27044,1);
    q(0x27028,base+0x26000);d(0x27030,7);q(0x26040,base+0x20000);d(0x26048,7);
    q(0x20218,base+0x28100);memcpy(memory+0x28100,"SpObj_ControlStick_A_01",23);q(0x20228,base+0x21000);
    q(0x21480,base+0x22000);q(0x22018,base+0x20000);q(0x22028,base+0x23000);
    d(0x23058,1);d(0x2305c,64);q(0x23060,base+0x24000);q(0x24000,base+0x25000);
    q(0x25008,base+0x26000);d(0x25010,7);q(0x21068,base+0x4000);q(0x4010,base+0x20000);
    sound_owners_read(base+0x1000,read_fake,&s);assert(s.count==1 && s.voices[0].owner==SOUND_OWNER_VEHICLE);
    d(0x27038,0);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);d(0x27038,1);
    d(0x25010,6);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);d(0x25010,7);
    q(0x22028,0);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);q(0x22028,base+0x23000);
    d(0x23058,65);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);d(0x23058,1);
    GameVehicle vehicle;assert(game_vehicle_read(base+0x1000,read_fake,&vehicle) && vehicle.count==1 && vehicle.motion_valid && !vehicle.wheels);
    float bad=NAN;memcpy(memory+0x239f8,&bad,4);assert(game_vehicle_read(base+0x1000,read_fake,&vehicle) && !vehicle.motion_valid);d(0x239f8,0);
    d(0x15ac,0x40);assert(!game_vehicle_read(base+0x1000,read_fake,&vehicle));d(0x15ac,0);
    memcpy(memory+0x2000,"Enemy_",7);sound_owners_read(base+0x1000,read_fake,&s);assert(!s.count);
    puts("PASS: exact Player/equipment/controlled-assembly SLink ownership, source/actor generations, renderer node and wave buffer identity, bounded lists, dismount/foreign owner/stale part rejection.");return 0;
}
