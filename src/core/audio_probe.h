#pragma once
#include <stdint.h>
// The renderer calls this before mixing. It identifies the original sample payload, without changing or copying audio.
enum { DS_SOUND_NONE,DS_SOUND_UI,DS_SOUND_BOW_DRAW,DS_SOUND_BOW_RELEASE,DS_SOUND_ULTRAHAND,DS_SOUND_PICKUP,
       DS_SOUND_STEP,DS_SOUND_LAND,DS_SOUND_CLIMB,DS_SOUND_SWIM,DS_SOUND_GLIDE,DS_SOUND_RECALL,DS_SOUND_FUSE,
       DS_SOUND_ASCEND,DS_SOUND_HORSE,DS_SOUND_JUMP,DS_SOUND_SURF,DS_SOUND_ROLL,DS_SOUND_ICE_BREAK,
       DS_SOUND_WHEEL,DS_SOUND_FAN,DS_SOUND_ROCKET,DS_SOUND_FIRE,DS_SOUND_ELECTRIC,DS_SOUND_ICE,DS_SOUND_VOICE,DS_SOUND_BURN,DS_SOUND_FREEZE,DS_SOUND_SHOCK,DS_SOUND_COUNT,DS_SOUND_FRESH=256 };
// Speech and dialogue never drive haptics or the controller speaker.
enum { DS_MAT_DEFAULT,DS_MAT_SOFT,DS_MAT_STONE,DS_MAT_WOOD,DS_MAT_METAL,DS_MAT_WATER,
       DS_MAT_SNOW,DS_MAT_SAND,DS_MAT_GRASS,DS_MAT_MUD,DS_MAT_ICE,DS_MAT_CLOTH,DS_MAT_BONE };
#define DS_MATERIAL_SHIFT 9
#define DS_SIDE_SHIFT 13
#define DS_SOUND_STRONG (1<<15)
#define DS_SOUND_LOOP (1<<16)
#define DS_PHASE_SHIFT 17
enum { DS_PHASE_DEFAULT,DS_PHASE_SEARCH,DS_PHASE_ENTER,DS_PHASE_TRAVEL,DS_PHASE_HOLD,
       DS_PHASE_IMPACT,DS_PHASE_RELEASE,DS_PHASE_EXIT,DS_PHASE_CANCEL };
void ds_audio_probe_reset(unsigned voice);
void ds_audio_probe_begin(void);
void ds_audio_probe_end(void);
int ds_audio_probe(uint32_t voice,uint64_t address,uint64_t size,uint32_t sample_rate,uint64_t played,float volume,int is_new);
