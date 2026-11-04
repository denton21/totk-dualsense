#pragma once
#include <SDL3/SDL.h>
#include "hd_rumble.h"

// Called before ov_input converts the game's per-side, two-band values to ordinary SDL rumble.
void ds_native_vibration(int side, const HdValue *value, int permitted);
void ds_native_permit(int permitted);
// The input backend owns the gamepad lifetime and serializes these calls with its SDL accesses.
void ds_native_tick(SDL_Gamepad *gamepad, int game_has_input);
void ds_native_detach(SDL_Gamepad *gamepad);
int ds_native_owns(SDL_Gamepad *gamepad);
void ds_native_shutdown(void);
void ds_native_charge_updated(uint64_t component);
void ds_native_map_observed(uint64_t screen);
void ds_native_notice_observed(uint64_t manager,int kind,int index,int accepted);
void ds_native_glide_observed(uint64_t action,int phase);
void ds_native_map_input(SDL_Gamepad *gamepad,uint64_t *buttons,int32_t right[2]);
void ds_native_audio_begin(int frames,int sample_rate);
void ds_native_audio_voice(unsigned voice,uint32_t node,uint64_t address,uint64_t size,int sound,const float *planes,int stride,int channels,int frames,float volume,float master_volume);
void ds_native_audio_end(int frames);
