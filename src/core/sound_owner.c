#include "sound_owner.h"
#include <string.h>
#include <math.h>

static uint64_t pointer(uint64_t at,SoundOwnerRead read){uint64_t p=0;read(at,&p,8);return p;}
static int integer(uint64_t at,SoundOwnerRead read){int n=0;read(at,&n,4);return n;}
static uint64_t actor_link(uint64_t link,SoundOwnerRead read){
    uint64_t entry=pointer(link+8,read);int generation=integer(link+0x10,read);
    return entry && generation!=-1 && integer(entry+0x48,read)==generation?pointer(entry+0x40,read):0;
}
typedef struct { uint64_t head,node;int count,offset; } List;
static List list(uint64_t head,int maximum,SoundOwnerRead read){
    unsigned char raw[24];List s={0};
    if(!head || !read(head,raw,sizeof raw))return s;
    s.head=head;memcpy(&s.node,raw+8,8);memcpy(&s.count,raw+16,4);memcpy(&s.offset,raw+20,4);
    if(s.count<0 || s.count>maximum || s.offset<0 || s.offset>0x400)s.count=0;
    return s;
}
static uint64_t next(List *s,SoundOwnerRead read){
    if(s->count--<=0 || !s->node || s->node==s->head)return 0;
    uint64_t result=s->node-(unsigned)s->offset;s->node=pointer(s->node+8,read);return result;
}
static void read_actor(uint64_t actor,int owner,SoundOwnerRead read,SoundOwners *out){
    uint64_t component=pointer(pointer(actor+0x228,read)+0x68,read);
    if(!component || pointer(component+0x10,read)!=actor)return;
    uint64_t user=pointer(component+0x78,read),event;
    List events=list(user+0x28,64,read);
    while((event=next(&events,read))){
        if(pointer(event+0x28,read)!=user)continue;
        List assets=list(event+0x80,32,read);uint64_t asset;
        while((asset=next(&assets,read))){
            if(pointer(asset+0x18,read)!=event || pointer(asset+0x20,read)!=user)continue;
            uint64_t source=pointer(asset+0x70,read);int id=integer(asset+0x78,read);
            if(!source || integer(source+8,read)!=id)continue;
            uint64_t controller=pointer(source+0xe8,read),proxy=pointer(controller+8,read),atom=pointer(proxy+0xe0,read),voice;
            List voices=list(atom+0xf0,16,read);
            while((voice=next(&voices,read)) && out->count<128){
                uint64_t info=pointer(voice+0x80,read);unsigned char raw[0x168];
                if(!info || !read(info,raw,sizeof raw))continue;
                OwnedSound v={.owner=owner};memcpy(&v.node,raw+0x14,4);
                for(int i=0;i<4;i++){memcpy(&v.address[i],raw+0x88+i*0x38,8);memcpy(&v.size[i],raw+0x90+i*0x38,8);}
                // Recheck recycled handles after following the graph. A snapshot never grants ownership by timing or filename.
                if(pointer(asset+0x70,read)==source && integer(asset+0x78,read)==id && integer(source+8,read)==id && pointer(voice+0x80,read)==info &&
                   pointer(asset+0x18,read)==event && pointer(asset+0x20,read)==user &&
                   pointer(event+0x28,read)==user && pointer(component+0x78,read)==user)out->voices[out->count++]=v;
            }
        }
    }
}
int game_vehicle_read(uint64_t actor,SoundOwnerRead read,GameVehicle *v){
    memset(v,0,sizeof *v);char label[64];uint64_t player_name=pointer(actor+0x218,read);uint32_t flags=0;
    if(!actor || !player_name || !read(player_name,label,sizeof label) || !memchr(label,0,sizeof label) || strcmp(label,"Player") ||
       !read(actor+0x5ac,&flags,4) || (flags&0x40))return 0;
    uint64_t rider=pointer(pointer(actor+0x228,read)+0x410,read);
    if(!rider || pointer(rider+0x18,read)!=actor || integer(rider+0x38,read)!=1 || integer(rider+0x44,read)!=1)return 0;
    uint64_t target=actor_link(rider+0x20,read),name=pointer(target+0x218,read);char text[64];
    if(!target || !name || !read(name,text,sizeof text) || !memchr(text,0,sizeof text) || strcmp(text,"SpObj_ControlStick_A_01"))return 0;
    uint64_t receiver=pointer(pointer(target+0x228,read)+0x480,read);
    if(!receiver || pointer(receiver+0x18,read)!=target)return 0;
    uint64_t integrator=pointer(receiver+0x28,read);int count=integer(integrator+0x58,read),capacity=integer(integrator+0x5c,read);
    uint64_t array=pointer(integrator+0x60,read);int contains_target=0;
    if(!integrator || !array || count<1 || count>64 || capacity<count || capacity>64)return 0;
    for(int i=0;i<count;i++){
        uint64_t part=actor_link(pointer(array+i*8,read),read),back=pointer(pointer(part+0x228,read)+0x480,read);
        if(!part || !back || pointer(back+0x18,read)!=part || pointer(back+0x28,read)!=integrator)return 0;
        v->parts[v->count++]=part;contains_target|=part==target;
        uint64_t part_name=pointer(part+0x218,read);
        if(part_name && read(part_name,text,sizeof text) && memchr(text,0,sizeof text) &&
           (!strcmp(text,"SpObj_SwitchWheel_B_01") || !strcmp(text,"SpObj_FastWheel_A_01")))v->wheels++;
    }
    if(!contains_target || pointer(receiver+0x28,read)!=integrator || integer(rider+0x38,read)!=1 || actor_link(rider+0x20,read)!=target)return 0;
    v->control=target;v->integrator=integrator;
    v->motion_valid=read(integrator+0x9f8,&v->engine,4) && read(integrator+0x9fc,&v->rotation,4) &&
                    isfinite(v->engine) && isfinite(v->rotation) && fabsf(v->engine)<=1000 && fabsf(v->rotation)<=1000;
    return 1;
}
void sound_owners_read(uint64_t actor,SoundOwnerRead read,SoundOwners *out){
    out->count=0;char name[64];uint64_t p=pointer(actor+0x218,read);
    if(!actor || !p || !read(p,name,sizeof name) || !memchr(name,0,sizeof name) || strcmp(name,"Player"))return;
    read_actor(actor,SOUND_OWNER_PLAYER,read,out);
    uint64_t equipment=pointer(pointer(actor+0x228,read)+0x230,read);
    if(equipment && pointer(equipment+0x18,read)==actor)
        for(int i=0;i<5;i++){uint64_t item=actor_link(equipment+0x20+i*0x18,read);if(item && item!=actor)read_actor(item,SOUND_OWNER_EQUIPMENT,read,out);}
    GameVehicle vehicle;
    if(game_vehicle_read(actor,read,&vehicle)){
        unsigned before=out->count;
        for(unsigned i=0;i<vehicle.count;i++)read_actor(vehicle.parts[i],SOUND_OWNER_VEHICLE,read,out);
        uint64_t rider=pointer(pointer(actor+0x228,read)+0x410,read),receiver=pointer(pointer(vehicle.control+0x228,read)+0x480,read);
        if(pointer(receiver+0x28,read)!=vehicle.integrator || integer(rider+0x38,read)!=1 || actor_link(rider+0x20,read)!=vehicle.control)out->count=before;
    }
}
int sound_owner_match(const SoundOwners *s,uint32_t node,uint64_t address,uint64_t size){
    if(!address || !size)return 0;
    for(unsigned i=0;i<s->count;i++)if(s->voices[i].node==node){
        const OwnedSound *v=&s->voices[i];
        for(int j=0;j<4;j++)if(address>=v->address[j] && address-v->address[j]<v->size[j] && size<=v->size[j]-(address-v->address[j]))return v->owner;
    }
    return 0;
}
