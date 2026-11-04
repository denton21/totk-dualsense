#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int (*SoundOwnerRead)(uint64_t,void *,size_t);
enum { SOUND_OWNER_PLAYER=1,SOUND_OWNER_EQUIPMENT=2,SOUND_OWNER_VEHICLE=3 };
typedef struct { uint32_t node;int owner;uint64_t address[4],size[4]; } OwnedSound;
typedef struct { unsigned count;OwnedSound voices[128]; } SoundOwners;
typedef struct { uint64_t control,integrator,parts[64];unsigned count,wheels;float engine,rotation;int motion_valid; } GameVehicle;
int game_vehicle_read(uint64_t player,SoundOwnerRead read,GameVehicle *out);
void sound_owners_read(uint64_t player,SoundOwnerRead read,SoundOwners *out);
int sound_owner_match(const SoundOwners *s,uint32_t node,uint64_t address,uint64_t size);
