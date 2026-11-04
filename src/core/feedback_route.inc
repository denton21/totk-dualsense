// Per-voice routing carries game-controlled fades and strength. The PC master volume is applied only to the speaker.
static float ds_feedback_route_gain(AudioRenderer *r,Mixer *m,ServerVoice *v){
    float loudest=0;
    int channels=(int)v->in.channel_count;
    if(v->in.splitter_id!=SPLITTER_UNUSED && v->in.splitter_id<(uint32_t)m->nsplit){
        const SplitInfo *split=&m->split[v->in.splitter_id];
        for(int c=0;c<channels;c++)for(int k=c;k<split->ndest;k+=channels){
            const SplitDest *destination=&m->dest[split->ids[k]];
            if(!destination->used || !mix_valid(r,destination->dest))continue;
            float energy=0;
            for(int b=0;b<r->mixes[destination->dest].buffer_count && b<24;b++)energy+=destination->vol[b]*destination->vol[b];
            loudest=fmaxf(loudest,sqrtf(energy)*fabsf(r->mixes[destination->dest].volume));
        }
    }else if(mix_valid(r,v->in.mix_id)){
        for(int c=0;c<channels;c++){
            int32_t id=v->in.channel_ids[c];if(id<0 || id>=r->param.voice_count*6)continue;
            float energy=0;
            for(int b=0;b<r->mixes[v->in.mix_id].buffer_count && b<24;b++)energy+=r->channels[id].mix[b]*r->channels[id].mix[b];
            loudest=fmaxf(loudest,sqrtf(energy)*fabsf(r->mixes[v->in.mix_id].volume));
        }
    }
    return isfinite(loudest)?loudest:0;
}

