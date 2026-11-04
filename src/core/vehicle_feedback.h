#pragma once
#include "sound_owner.h"
typedef struct { uint64_t actor,integrator,at;float gain,target_gain,hz,target_hz;double phase[2];int active; } VehicleFeedback;
void vehicle_feedback_update(VehicleFeedback *s,uint64_t actor,uint64_t now,int live,const GameVehicle *v);
void vehicle_feedback_render(VehicleFeedback *s,float *pcm,int frames,uint64_t now);
