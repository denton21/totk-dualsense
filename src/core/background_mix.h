#pragma once
// Applies the tactile background gain in place, then adds only actuator channels to the output.
void background_mix(float *gain,float *pcm,float *background,int frames,int foreground_event);
