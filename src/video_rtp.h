#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VF_AU_MAX (512u*1024u)
typedef struct {unsigned char data[VF_AU_MAX];size_t n;uint32_t ts;uint16_t next;int started,fu,bad;} vf_h264_au;
static inline void vf_au_reset(vf_h264_au *a){a->n=0;a->started=0;a->fu=0;a->bad=0;}
static inline int vf_au_put(vf_h264_au *a,const void *p,size_t n){if(n>VF_AU_MAX-a->n)return 0;memcpy(a->data+a->n,p,n);a->n+=n;return 1;}
static inline int vf_au_nal(vf_h264_au *a,const unsigned char *p,size_t n){const unsigned char code[]={0,0,0,1};return n&&vf_au_put(a,code,4)&&vf_au_put(a,p,n);}
/* RFC 6184 packetization mode 1: single NAL, STAP-A and FU-A. Drop broken AUs. */
static inline int vf_h264_push(vf_h264_au *a,const unsigned char *p,size_t n,uint16_t seq,uint32_t ts,int marker){
 if(!a->started||ts!=a->ts){vf_au_reset(a);a->started=1;a->ts=ts;a->next=seq;}
 if(seq!=a->next){if((int16_t)(seq-a->next)<0)return 0;a->bad=1;}
 a->next=(uint16_t)(seq+1);
 if(!n||a->bad)goto finish;
 unsigned type=p[0]&31;
 if(type>=1&&type<=23){if(a->fu||!vf_au_nal(a,p,n))a->bad=1;}
 else if(type==24){size_t k=1;if(a->fu)a->bad=1;while(!a->bad&&k<n){if(n-k<2){a->bad=1;break;}size_t len=((size_t)p[k]<<8)|p[k+1];k+=2;if(!len||len>n-k||!vf_au_nal(a,p+k,len)){a->bad=1;break;}k+=len;}}
 else if(type==28&&n>=3){unsigned start=p[1]&128,end=p[1]&64;unsigned char nal=(p[0]&224)|(p[1]&31);
  if(start){if(a->fu||end||!vf_au_nal(a,&nal,1))a->bad=1;else a->fu=1;}
  else if(!a->fu)a->bad=1;
  if(!a->bad&&!vf_au_put(a,p+2,n-2))a->bad=1;
  if(end)a->fu=0;
 }else a->bad=1;
 finish: if(marker){int ok=!a->bad&&!a->fu&&a->n;a->started=0;return ok?1:-1;}return 0;
}
