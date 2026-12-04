#pragma once
#include <stdint.h>
#include <string.h>
#include <speex/speex_echo.h>
#include <speex/speex_preprocess.h>
#define VF_DSP_FRAME 320
typedef struct {SpeexEchoState *echo;SpeexPreprocessState *pre;int aec,ns;} vf_dsp;
static inline void vf_dsp_close(vf_dsp *d){
 if(d->pre)speex_preprocess_state_destroy(d->pre);
 if(d->echo)speex_echo_state_destroy(d->echo);
 memset(d,0,sizeof *d);
}
static inline int vf_dsp_open(vf_dsp *d){
 memset(d,0,sizeof *d);d->aec=d->ns=-1;
 d->echo=speex_echo_state_init(VF_DSP_FRAME,3200);
 d->pre=speex_preprocess_state_init(VF_DSP_FRAME,16000);
 if(!d->echo||!d->pre){vf_dsp_close(d);return 0;}
 int rate=16000,noise=-18,echo=-35,active=-12,off=0;
 speex_echo_ctl(d->echo,SPEEX_ECHO_SET_SAMPLING_RATE,&rate);
 speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_NOISE_SUPPRESS,&noise);
 speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_ECHO_SUPPRESS,&echo);
 speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_ECHO_SUPPRESS_ACTIVE,&active);
 speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_AGC,&off);
 return 1;
}
static inline void vf_dsp_process(vf_dsp *d,int16_t *mic,const int16_t *far,int aec,int ns){
 if(!d->echo||!d->pre)return;
 aec=!!aec;ns=!!ns;
 if(aec!=d->aec){
  speex_echo_state_reset(d->echo);
  speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_ECHO_STATE,aec?d->echo:NULL);
  d->aec=aec;
 }
 if(ns!=d->ns){speex_preprocess_ctl(d->pre,SPEEX_PREPROCESS_SET_DENOISE,&ns);d->ns=ns;}
 if(aec){int16_t clean[VF_DSP_FRAME];speex_echo_cancellation(d->echo,mic,far,clean);memcpy(mic,clean,sizeof clean);}
 if(aec||ns)speex_preprocess_run(d->pre,mic);
}
