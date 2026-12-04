#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint32_t h264[4],vp8[4],vp9[4];uint8_t rtx_apt[128];uint32_t primary_ssrc,rtx_ssrc;} vf_video_pts;
static inline void vf_pt_add(uint32_t m[4],unsigned pt){if(pt<128)m[pt/32]|=(uint32_t)1<<(pt%32);}
static inline int vf_pt_has(const uint32_t m[4],unsigned pt){return pt<128&&!!(m[pt/32]&((uint32_t)1<<(pt%32)));}
static inline int vf_pt_any(const uint32_t m[4]){return !!(m[0]|m[1]|m[2]|m[3]);}
/* Only explicit numeric SDP apt and FID mappings; no fixed payload guesses. */
static inline int vf_pt_codec(const vf_video_pts *p,unsigned pt){
 return vf_pt_has(p->h264,pt)?1:vf_pt_has(p->vp8,pt)?2:vf_pt_has(p->vp9,pt)?3:0;
}
static inline void vf_rtx_sdp(vf_video_pts *p,const char *sdp){
 const char *s=sdp;
 while(s&&*s){
  const char *e=strchr(s,'\n');size_t len=e?(size_t)(e-s):strlen(s);
  if(len<256){char line[256];memcpy(line,s,len);line[len]=0;
   unsigned pt,apt,primary,rtx;
   if(sscanf(line,"a=fmtp:%u apt=%u",&pt,&apt)==2&&pt<128&&apt<128&&vf_pt_codec(p,apt))p->rtx_apt[pt]=(uint8_t)(apt+1);
   if(sscanf(line,"a=ssrc-group:FID %u %u",&primary,&rtx)==2){if(!p->primary_ssrc){p->primary_ssrc=primary;p->rtx_ssrc=rtx;}else if(p->primary_ssrc!=primary||p->rtx_ssrc!=rtx){p->primary_ssrc=p->rtx_ssrc=0;return;}}
  }
  s=e?e+1:NULL;
 }
}
