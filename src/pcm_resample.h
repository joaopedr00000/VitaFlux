#pragma once
#include <stdint.h>
/* Phase is absolute in the source, so interpolation survives block/seek boundaries. */
static inline int16_t vf_pcm_interp(int16_t a,int16_t b,unsigned frac,unsigned rate){
 return (int16_t)(((int64_t)a*(rate-frac)+(int64_t)b*frac)/rate);
}
static inline int16_t vf_pcm_le(const unsigned char *p){return (int16_t)((unsigned)p[0]|((unsigned)p[1]<<8));}
static inline int16_t vf_pcm_mono(const unsigned char *data,unsigned frame,unsigned ch){
 const unsigned char *p=data+(uint64_t)frame*ch*2;int v=vf_pcm_le(p);if(ch==2)v=(v+vf_pcm_le(p+2))/2;return (int16_t)v;
}
static inline int16_t vf_pcm_at(const unsigned char *data,unsigned frames,unsigned rate,unsigned ch,unsigned pos,unsigned out_rate){
 if(!frames||!rate||!out_rate)return 0;
 uint64_t phase=(uint64_t)pos*rate;unsigned frame=(unsigned)(phase/out_rate),frac=(unsigned)(phase%out_rate);
 if(frame>=frames)return 0;
 int16_t a=vf_pcm_mono(data,frame,ch),b=frame+1<frames?vf_pcm_mono(data,frame+1,ch):a;
 return vf_pcm_interp(a,b,frac,out_rate);
}
