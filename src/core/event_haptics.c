#include "event_haptics.h"
#include "audio_probe.h"
#include <math.h>
#include <string.h>

void event_voice_reset(EventVoice *voice){memset(voice,0,sizeof *voice);for(int i=0;i<3;i++)voice->cosine[i]=1;voice->initialized=1;}

typedef struct { float hz[3],weight[3],release_ms,grain_ms; } Texture;
static const Texture textures[]={
    {{85,170,285},{.35f,.40f,.25f},25,7},   // unspecified contact
    {{75,140,235},{.65f,.25f,.10f},35,12},  // earth: rounded weight
    {{90,205,300},{.35f,.50f,.15f},9,3},    // stone: abrupt, firm contact
    {{112,180,275},{.70f,.25f,.05f},19,7},  // wood: hollow body
    {{85,245,330},{.15f,.65f,.20f},40,4},   // metal: fine ringing
    {{55,105,190},{.70f,.23f,.07f},70,18},  // water: low, broad displacement
    {{65,150,260},{.50f,.20f,.30f},50,14},  // snow: compression and crunch
    {{70,180,310},{.15f,.30f,.55f},12,3},   // sand: light, fast grains
    {{75,165,280},{.30f,.25f,.45f},22,7},   // grass: short rustling contact
    {{60,115,200},{.75f,.20f,.05f},65,20},  // mud: slow, heavy release
    {{95,270,340},{.10f,.65f,.25f},27,4},   // ice: bright, hard contact
    {{80,130,210},{.80f,.17f,.03f},24,12},  // cloth: damped contact
    {{95,210,300},{.40f,.40f,.20f},16,5},   // loose bones: clattering texture
};

void event_voice_render(EventVoice *v,int profile,const float *planes,int stride,int channels,int frames,float volume,float *out){
    int kind=profile&255,material=(profile>>DS_MATERIAL_SHIFT)&15,side=(profile>>DS_SIDE_SHIFT)&3;
    int phase=(profile>>DS_PHASE_SHIFT)&15;
    float gain=0;
    Texture texture=textures[material<13?material:0];
    switch(kind){
    case DS_SOUND_STEP: gain=.38f;break;
    case DS_SOUND_LAND: gain=.38f;break;
    case DS_SOUND_CLIMB: gain=.22f;break;
    case DS_SOUND_SWIM: gain=.11f;texture=textures[DS_MAT_WATER];break;
    case DS_SOUND_GLIDE: gain=.04f;texture=(Texture){{48,110,230},{.45f,.20f,.35f},40,10};break;
    case DS_SOUND_ULTRAHAND: gain=.30f;texture=(Texture){{70,145,260},{.50f,.30f,.20f},30,6};break;
    case DS_SOUND_RECALL: gain=.35f;texture=(Texture){{95,185,330},{.30f,.45f,.25f},20,4};break;
    case DS_SOUND_FUSE: gain=.35f;texture=(Texture){{110,225,310},{.55f,.25f,.20f},24,5};break;
    case DS_SOUND_ASCEND: gain=.48f;texture=(Texture){{55,120,240},{.65f,.20f,.15f},55,13};break;
    case DS_SOUND_PICKUP: gain=.10f;texture=(Texture){{125,230,310},{.10f,.65f,.25f},8,3};break;
    case DS_SOUND_UI: gain=.035f;texture=(Texture){{130,270,330},{.05f,.80f,.15f},5,2};break;
    case DS_SOUND_HORSE: gain=material?.08f:.20f;if(!material)texture=textures[DS_MAT_SOFT];break;
    case DS_SOUND_JUMP: gain=.16f;break;
    case DS_SOUND_SURF: gain=.06f;break;
    case DS_SOUND_ROLL: gain=.12f;break;
    case DS_SOUND_ICE_BREAK: gain=.12f;break;
    case DS_SOUND_WHEEL:
        gain=phase==DS_PHASE_IMPACT?.12f:.09f;texture=(Texture){{65,145,275},{.65f,.25f,.10f},25,5};break;
    case DS_SOUND_FAN: gain=.055f;texture=(Texture){{75,170,290},{.25f,.55f,.20f},40,8};break;
    case DS_SOUND_ROCKET: gain=phase==DS_PHASE_ENTER?.22f:.13f;texture=(Texture){{55,125,250},{.65f,.25f,.10f},45,6};break;
    case DS_SOUND_FIRE: gain=.13f;texture=(Texture){{65,150,310},{.40f,.20f,.40f},35,3};break;
    case DS_SOUND_ELECTRIC: gain=.17f;texture=(Texture){{105,220,330},{.10f,.40f,.50f},7,2};break;
    case DS_SOUND_ICE: gain=.13f;texture=(Texture){{90,270,340},{.15f,.60f,.25f},25,4};break;
    case DS_SOUND_BURN: gain=.10f;texture=(Texture){{65,150,310},{.40f,.20f,.40f},35,3};break;
    case DS_SOUND_FREEZE: gain=.09f;texture=(Texture){{95,270,340},{.15f,.60f,.25f},25,4};break;
    case DS_SOUND_SHOCK: gain=.11f;texture=(Texture){{105,220,330},{.10f,.40f,.50f},7,2};break;
    default:return;
    }
    if(profile&DS_SOUND_STRONG)gain*=1.35f;
    if(phase==DS_PHASE_SEARCH)gain*=.22f;
    if(phase==DS_PHASE_IMPACT)gain*=1.25f;
    if(phase==DS_PHASE_RELEASE || phase==DS_PHASE_EXIT)gain*=kind==DS_SOUND_ASCEND?1.25f:.60f;
    if(phase==DS_PHASE_CANCEL)gain*=.45f;
    if(profile&DS_SOUND_LOOP){
        float scale=kind==DS_SOUND_ULTRAHAND?1.8f:kind==DS_SOUND_ASCEND?1.15f:kind==DS_SOUND_RECALL?1:kind==DS_SOUND_FUSE?1:kind>=DS_SOUND_WHEEL?.70f:.45f;
        float cap=kind==DS_SOUND_ASCEND || kind==DS_SOUND_ULTRAHAND || kind==DS_SOUND_GLIDE?.50f:kind==DS_SOUND_RECALL || kind==DS_SOUND_FUSE?.35f:.095f;
        gain=fminf(gain*scale,cap);
    }
    float left=side==2?.35f:side==1?1:.7071f,right=side==1?.35f:side==2?1:.7071f;
    const double tau=6.283185307179586;
    float step_sine[3],step_cosine[3];
    if(!v->initialized)event_voice_reset(v);
    for(int band=0;band<3;band++){
        float norm=1/sqrtf(v->sine[band]*v->sine[band]+v->cosine[band]*v->cosine[band]);
        v->sine[band]*=norm;v->cosine[band]*=norm;
        step_sine[band]=(float)sin(tau*texture.hz[band]/48000);step_cosine[band]=(float)cos(tau*texture.hz[band]/48000);
    }
    float release=1-expf(-1/(48*texture.release_ms)),grain_release=1-expf(-1/(48*texture.grain_ms));
    for(int i=0;i<frames;i++){
        float sample=0;
        for(int c=0;c<channels;c++)sample+=planes[c*stride+i];
        sample*=volume/channels;
        if(!isfinite(sample))sample=0;
        float absolute=fabsf(sample);
        v->envelope+=(absolute-v->envelope)*(absolute>v->envelope?.01036f:release);
        v->low+=(sample-v->low)*.0117f;
        v->mid+=(sample-v->mid)*.1454f;
        float bands[3]={fabsf(v->low),fabsf(v->mid-v->low),fabsf(sample-v->mid)};
        for(int band=0;band<3;band++){
            float target=bands[band];float fall=band==2?grain_release:release;
            v->energy[band]+=(target-v->energy[band])*(target>v->energy[band]?.03f:fall);
        }
        float grain=fminf(v->energy[2]/(v->envelope+.015f),2);
        v->grain+=(grain-v->grain)*.02f;
        float levels[3]={sqrtf(fmaxf(0,v->envelope*2.5f)),sqrtf(fmaxf(0,v->energy[1]*4)),sqrtf(fmaxf(0,v->energy[2]*4))*(.25f+.55f*v->grain)};
        float value=0;
        for(int band=0;band<3;band++){
            float old_sine=v->sine[band];
            v->sine[band]=old_sine*step_cosine[band]+v->cosine[band]*step_sine[band];
            v->cosine[band]=v->cosine[band]*step_cosine[band]-old_sine*step_sine[band];
            value+=fminf(levels[band],1.5f)*texture.weight[band]*v->sine[band];
        }
        // Three tactile bands retain the voice's slow weight, contact transients and fine grains independently.
        value=gain*(value*.9f+v->low*.25f);
        value*=kind==DS_SOUND_STEP?.50f:1.85f; // User's walking/running setting; other effects retain 2.2 strength.
        if(profile&DS_SOUND_LOOP){float limit=kind==DS_SOUND_ASCEND?.28f:.22f;value=limit*tanhf(value/limit);}
        out[2*i]+=value*left;out[2*i+1]+=value*right;
    }
}

float damage_update(DamageTracker *t,uint64_t actor,uint64_t now,int live,int32_t life,int32_t maximum){
    float result=0;
    int valid=actor && maximum>0 && life>=0 && life<=maximum;
    if(valid && live && t->live && t->actor==actor && t->maximum==maximum && now>=t->at && now-t->at<=150000000ull && life<t->life)
        result=fminf(.30f+.10f*sqrtf((t->life-life)/4.f),.65f);
    *t=(DamageTracker){actor,now,life,maximum,valid && live};
    return result;
}

void damage_render(float *pcm,int frames,uint64_t now,uint64_t event,float severity){
    if(!event || severity<=0)return;
    const double tau=6.283185307179586;
    for(int i=0;i<frames;i++){
        uint64_t at=now+(uint64_t)i*1000000000ull/48000;
        if(at<event || at-event>260000000ull)continue;
        double age=(at-event)/1e9;
        float onset=(float)fmin(age/.003,1);
        float body=severity*onset*(float)(exp(-age/.075)*sin(tau*85*age));
        float edge=severity*.35f*onset*(float)(exp(-age/.025)*sin(tau*210*age));
        pcm[4*i+2]+=body+edge*.6f;pcm[4*i+3]+=body*.85f+edge;
    }
}
