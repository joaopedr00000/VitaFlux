#pragma once
#include "video_rtp.h"
/* RFC 7741 payload descriptor. Check optional extensions before reading them. */
static inline int vf_vp8_payload(const unsigned char *p,size_t n,size_t *off,int *start){
 if(!p||!n||!off||!start)return 0;
 unsigned d=p[0];size_t k=1;
 if(d&0x40)return 0;
 *start=(d&0x10)&&!(d&0x0f);
 if(d&0x80){
  if(k>=n)return 0;
  unsigned x=p[k++];
  if(x&0x80){if(k>=n)return 0;unsigned id=p[k++];if(id&0x80){if(k>=n)return 0;k++;}}
  if(x&0x40){if(k>=n)return 0;k++;}
  if(x&0x30){if(k>=n)return 0;k++;}
 }
 if(k>=n)return 0;
 *off=k;return 1;
}
/* fu is used only here as "have sequence"; keep across completed VP8 frames.
 * Sequence gaps including completely lost frames invalidate inter-frame references. */
static inline int vf_vp8_push(vf_h264_au *a,const unsigned char *p,size_t n,uint16_t seq,uint32_t ts,int marker){
 size_t off=0;int start=0;
 if(a->fu&&(int16_t)(seq-a->next)<0)return 0;
 if(!vf_vp8_payload(p,n,&off,&start)){vf_au_reset(a);return -1;}
 int gap=(a->fu&&seq!=a->next)||(a->started&&ts!=a->ts);
 if(!a->started||ts!=a->ts){
  vf_au_reset(a);
  if(!start)return -1;
  if(gap&&(p[off]&1))return -1;
  a->started=1;a->ts=ts;a->next=seq;
 }else if(gap||start){vf_au_reset(a);return -1;}
 a->next=(uint16_t)(seq+1);a->fu=1;
 if(!vf_au_put(a,p+off,n-off)){vf_au_reset(a);return -1;}
 if(marker){a->started=0;return a->n?1:-1;}
 return 0;
}
/* Bound decoded VP8 before libvpx allocates its reference surfaces. */
static inline int vf_vp8_size_ok(unsigned w,unsigned h){
 return w>=16&&h>=16&&((w<=640&&h<=360)||(w<=360&&h<=640));
}
static inline int vf_vp8_key_size(const unsigned char *p,size_t n,unsigned *w,unsigned *h){
 if(!p||!n)return -1;
 if(p[0]&1)return 0;
 if(n<10||p[3]!=0x9d||p[4]!=0x01||p[5]!=0x2a)return -1;
 *w=((unsigned)p[6]|((unsigned)p[7]<<8))&0x3fff;
 *h=((unsigned)p[8]|((unsigned)p[9]<<8))&0x3fff;
 return vf_vp8_size_ok(*w,*h)?1:-1;
}
