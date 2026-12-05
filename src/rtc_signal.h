#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Bounded protobuf reader/writer for the LiveKit signaling subset.
 * The caller never logs the returned byte spans (SDP, grants, credentials). */
typedef struct {const unsigned char *p;size_t n;} vf_span;
typedef struct {vf_span rest;unsigned field,wire;uint64_t value;vf_span bytes;} vf_pb;
static inline int vf_var(vf_span *s,uint64_t *v){
 *v=0;
 for(unsigned i=0;i<10;i++){
  if(!s->n)return 0;
  unsigned b=*s->p++;s->n--;
  if(i==9&&(b&254))return 0;
  *v|=(uint64_t)(b&127)<<(7*i);
  if(!(b&128))return 1;
 }return 0;
}
static inline int vf_next(vf_pb *r){
 if(!r->rest.n)return 0;
 uint64_t tag,len=0;
 if(!vf_var(&r->rest,&tag)||!(tag>>3)||(tag>>3)>0x1fffffff)return -1;
 r->field=(unsigned)(tag>>3);r->wire=(unsigned)(tag&7);r->value=0;
 switch(r->wire){case 0:if(!vf_var(&r->rest,&r->value))return -1;break;case 1:len=8;break;case 2:if(!vf_var(&r->rest,&len))return -1;break;case 5:len=4;break;default:return -1;}
 if(len>r->rest.n)return -1;
 r->bytes=(vf_span){r->rest.p,(size_t)len};r->rest.p+=(size_t)len;r->rest.n-=(size_t)len;return 1;
}
static inline int vf_text(vf_span s,char *out,size_t cap){
 if(!cap||s.n>=cap||memchr(s.p,0,s.n))return 0;
 memcpy(out,s.p,s.n);out[s.n]=0;return 1;
}
typedef struct {unsigned char *p;size_t n,cap;int ok;} vf_writer;
static inline void vf_put_var(vf_writer *w,uint64_t v){
 do{if(!w->ok||w->n>=w->cap){w->ok=0;return;}unsigned char b=v&127;v>>=7;w->p[w->n++]=(unsigned char)(b|(v?128:0));}while(v);
}
static inline void vf_put_num(vf_writer *w,unsigned field,uint64_t v){vf_put_var(w,(uint64_t)field<<3);vf_put_var(w,v);}
static inline void vf_put_bytes(vf_writer *w,unsigned field,const void *p,size_t n){
 vf_put_var(w,((uint64_t)field<<3)|2);vf_put_var(w,n);
 if(!w->ok||n>w->cap-w->n){w->ok=0;return;}if(n)memcpy(w->p+w->n,p,n);w->n+=n;
}
static inline void vf_put_text(vf_writer *w,unsigned field,const char *s){vf_put_bytes(w,field,s,strlen(s));}
/* Raw RTP payload after authenticated SRTP processing by libdatachannel. */
static inline int vf_rtp_payload_c(const unsigned char *p,size_t n,unsigned pt,vf_span *out,uint16_t *seq){
 if(n<12||(p[0]>>6)!=2||(p[1]&127)!=pt)return 0;
 size_t off=12+4*(p[0]&15);if(off>n)return 0;
 if(p[0]&16){if(n-off<4)return 0;size_t ex=4+4*((size_t)p[off+2]*256+p[off+3]);if(ex>n-off)return 0;off+=ex;}
 if(p[0]&32){unsigned pad=p[n-1];if(!pad||pad>n-off)return 0;n-=pad;}
 if(n<=off)return 0;
 *seq=(uint16_t)(((unsigned)p[2]<<8)|p[3]);*out=(vf_span){p+off,n-off};return 1;
}

#ifdef VF_RUST_LAB
#include "rust_lab.h"
#endif
static inline int vf_rtp_payload(const unsigned char *p,size_t n,unsigned pt,vf_span *out,uint16_t *seq){
#ifdef VF_RUST_LAB
 if(vf_rust_enabled){
  vf_rust_rtp_span r;
  if(!vf_rust_rtp(p,n,pt,&r))return 0;
  if(r.offset>n||r.length>n-r.offset||!r.length)return 0;
  *seq=r.seq;*out=(vf_span){p+r.offset,r.length};return 1;
 }
#endif
 return vf_rtp_payload_c(p,n,pt,out,seq);
}

/* RFC 2198 RED: recover the primary block using negotiated payload types. */
enum {VF_RTP_OK=0,VF_RTP_HEADER=1,VF_RTP_TYPE=2,VF_RTP_RED=3};
static inline int vf_rtp_audio(const unsigned char *p,size_t n,unsigned opus_pt,int red_pt,vf_span *out,uint16_t *seq,uint32_t *ts){
 if(n<12||(p[0]>>6)!=2)return VF_RTP_HEADER;
 unsigned pt=p[1]&127;
 if(pt!=opus_pt&&(red_pt<0||pt!=(unsigned)red_pt))return VF_RTP_TYPE;
 if(!vf_rtp_payload(p,n,pt,out,seq))return VF_RTP_HEADER;
 *ts=((uint32_t)p[4]<<24)|((uint32_t)p[5]<<16)|((uint32_t)p[6]<<8)|p[7];
 if(pt==opus_pt)return VF_RTP_OK;
 size_t off=0,skip=0;
 while(off<out->n&&(out->p[off]&128)){
  if(out->n-off<4)return VF_RTP_RED;
  size_t len=((size_t)(out->p[off+2]&3)<<8)|out->p[off+3];
  if(len>out->n-skip)return VF_RTP_RED;
  skip+=len;off+=4;
 }
 if(off>=out->n||(out->p[off]&127)!=opus_pt)return VF_RTP_RED;
 off++;if(skip>=out->n-off)return VF_RTP_RED;
 off+=skip;out->p+=off;out->n-=off;return VF_RTP_OK;
}
