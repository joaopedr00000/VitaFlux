#pragma once
#include <stdint.h>
#include <string.h>
#define VF_OPUS_MAX_SAMPLES 5760
typedef struct {int16_t data[VF_OPUS_MAX_SAMPLES];unsigned pos,count;} vf_voice_pcm;
static inline int vf_voice_samples_valid(int n){return n>=120&&n<=VF_OPUS_MAX_SAMPLES&&n%120==0;}
static inline unsigned vf_voice_pcm_take(vf_voice_pcm *p,int16_t *out,unsigned want){
 unsigned n=p->count-p->pos;if(n>want)n=want;
 if(n)memcpy(out,p->data+p->pos,n*sizeof *out);
 p->pos+=n;if(p->pos==p->count)p->pos=p->count=0;return n;
}
static inline void vf_voice_pcm_set(vf_voice_pcm *p,unsigned n){p->pos=0;p->count=n<=VF_OPUS_MAX_SAMPLES?n:0;}

/* 60ms startup for share audio; do not stall on small packets filling queue. */
static inline int vf_stream_prefill(unsigned samples,unsigned count,unsigned capacity){return count&&(samples>=2880u||count>=capacity);}

static inline int vf_audio_prefill(unsigned samples,unsigned count,unsigned cap,unsigned target){return count&&(samples>=target||count>=cap);}

/* Bound mesh latency in samples, not packet count: Opus frames vary in size.
 * Retain at least one packet and use hysteresis to avoid repeated trimming. */
static inline unsigned vf_mesh_audio_target(int share){return share?5760u:2880u;}
static inline unsigned vf_mesh_audio_ceiling(int share){return share?9600u:5760u;}
static inline int vf_mesh_audio_trim(unsigned samples,unsigned count,int share){return count>1&&samples>vf_mesh_audio_target(share);}
static inline int vf_mesh_audio_overdue(unsigned samples,int share){return samples>vf_mesh_audio_ceiling(share);}
