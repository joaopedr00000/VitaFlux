#pragma once
#include "video_rtp.h"
/* RFC 9628: bounded base spatial layer. Temporal layers are accepted.
 * A missing packet invalidates inter-frame references. No guessed payload IDs. */
static inline int vf_vp9_payload_layer(const uint8_t *p,size_t n,size_t *off,int *begin,int *end,unsigned *sid){
 if(!p||!n)return 0;
 size_t k=1;unsigned d=p[0],f=d&16;
 *begin=!!(d&8);*end=!!(d&4);*sid=0;
 if(d&128){if(k>=n)return 0;unsigned id=p[k++];if(id&128){if(k>=n)return 0;k++;}}
 if(d&32){if(k>=n)return 0;unsigned l=p[k++];*sid=(l>>1)&7;if(!*sid&&(l&1))return 0;
  if(!f){if(k>=n)return 0;k++;}}
 if(f&&(d&64)){unsigned refs=0,v;do{if(k>=n||++refs>3)return 0;v=p[k++];if(!(v>>1))return 0;}while(v&1);}
 if(d&2){
  if(k>=n)return 0;
  unsigned ss=p[k++],layers=(ss>>5)+1;
  if(ss&16){if(n-k<4*layers)return 0;k+=4*layers;}
  if(ss&8){if(k>=n)return 0;unsigned groups=p[k++];while(groups--){if(k>=n)return 0;unsigned refs=(p[k++]>>2)&3;if(n-k<refs)return 0;k+=refs;}}
 }
 if(k>=n)return 0;
 *off=k;return 1;
}
static inline int vf_vp9_payload(const uint8_t *p,size_t n,size_t *off,int *begin,int *end){unsigned sid;return vf_vp9_payload_layer(p,n,off,begin,end,&sid)&&sid==0;}
/* Report a damaged previous picture separately from a complete new one.
 * Ignore orphan fragments of the same damaged picture, never feed a partial AU. */
static inline int vf_vp9_push_policy(vf_h264_au *a,const uint8_t *p,size_t n,uint16_t seq,uint32_t ts,int marker,int base_only,int *lost,int *filtered){
 size_t off=0;int b=0,e=0;unsigned sid=0;*lost=0;*filtered=0;
 if(a->fu&&(int16_t)(seq-a->next)<0)return 0;
 int gap=a->fu&&seq!=a->next;
 if(!vf_vp9_payload_layer(p,n,&off,&b,&e,&sid)||(marker&&!e)){
  *lost=!(a->bad&&a->ts==ts);vf_au_reset(a);a->bad=1;a->ts=ts;a->fu=1;a->next=(uint16_t)(seq+1);return 0;
 }
 unsigned tid=0;if(base_only&&(p[0]&32)){size_t k=1;if(p[0]&128){unsigned pic=p[k++];if(pic&128)k++;}tid=p[k]>>5;}
 if(sid||tid){
  if(tid)*filtered=1;
  if(a->started||gap){*lost=1;vf_au_reset(a);}
  a->fu=1;a->next=(uint16_t)(seq+1);return 0;
 }
 if(b){
  *lost=gap||a->started;vf_au_reset(a);a->started=1;a->ts=ts;
 }else if(!a->started||a->ts!=ts||gap){
  *lost=!(a->bad&&a->ts==ts);vf_au_reset(a);a->bad=1;a->ts=ts;a->fu=1;a->next=(uint16_t)(seq+1);return 0;
 }
 a->fu=1;a->next=(uint16_t)(seq+1);
 if(!vf_au_put(a,p+off,n-off)){*lost=1;vf_au_reset(a);a->bad=1;a->ts=ts;a->fu=1;a->next=(uint16_t)(seq+1);return 0;}
 if(e){a->started=0;return a->n?1:0;}return 0;
}
static inline int vf_vp9_push_ex(vf_h264_au *a,const uint8_t *p,size_t n,uint16_t seq,uint32_t ts,int marker,int *lost){int filtered=0;return vf_vp9_push_policy(a,p,n,seq,ts,marker,0,lost,&filtered);}
static inline int vf_vp9_push(vf_h264_au *a,const uint8_t *p,size_t n,uint16_t seq,uint32_t ts,int marker){
 int lost=0;int rc=vf_vp9_push_ex(a,p,n,seq,ts,marker,&lost);return lost?-1:rc;
}
typedef struct {const uint8_t *p;size_t n,bit;int bad;} vf_vp9_bits;
static inline unsigned vf_vp9_get(vf_vp9_bits *b,unsigned n){
 if(n>24||b->bit>b->n*8||n>b->n*8-b->bit){b->bad=1;return 0;}
 unsigned x=0;while(n--){size_t i=b->bit++;x=(x<<1)|((b->p[i/8]>>(7-i%8))&1u);}return x;
}
static inline int vf_vp9_size_ok(unsigned w,unsigned h){return w&&h&&((w<=1280&&h<=720)||(w<=720&&h<=1280));}
static inline int vf_vp9_key(const uint8_t *p,size_t n){
 if(!n||(p[0]&0xf0)!=0x80)return -1; /* frame marker 2, profile 0 */
 return !(p[0]&8)&&!(p[0]&4);
}
typedef struct {unsigned w[8],h[8];} vf_vp9_refs;
static inline int vf_vp9_sync(vf_vp9_bits *b){return vf_vp9_get(b,24)==0x498342&&!b->bad;}
static inline void vf_vp9_dimensions(vf_vp9_bits *b,unsigned *w,unsigned *h){*w=vf_vp9_get(b,16)+1;*h=vf_vp9_get(b,16)+1;}
/* Reject non-profile-0, oversized coded/render frames,
 * and references not established by an accepted frame. Guard before libvpx
 * allocates surfaces. Commit reference state only after successful decode. */
static inline int vf_vp9_guard_one(const uint8_t *p,size_t n,vf_vp9_refs *refs,unsigned *w,unsigned *h){
 if(!p||!n||n>VF_AU_MAX)return -1;
 vf_vp9_bits b={p,n,0,0};if(vf_vp9_get(&b,2)!=2||vf_vp9_get(&b,1)||vf_vp9_get(&b,1))return -1;
 if(vf_vp9_get(&b,1)){unsigned i=vf_vp9_get(&b,3);*w=refs->w[i];*h=refs->h[i];return !b.bad&&vf_vp9_size_ok(*w,*h)?0:-1;}
 unsigned inter=vf_vp9_get(&b,1),show=vf_vp9_get(&b,1),err=vf_vp9_get(&b,1),refresh=255;
 if(!inter){
  if(!vf_vp9_sync(&b))return -1;
  unsigned color=vf_vp9_get(&b,3);if(color==7)return -1;vf_vp9_get(&b,1);
  vf_vp9_dimensions(&b,w,h);
 }else{
  unsigned intra=show?0:vf_vp9_get(&b,1);
  if(!err)vf_vp9_get(&b,2);
  if(intra){if(!vf_vp9_sync(&b))return -1;refresh=vf_vp9_get(&b,8);vf_vp9_dimensions(&b,w,h);}
  else{
   refresh=vf_vp9_get(&b,8);unsigned idx[3];
   for(unsigned i=0;i<3;i++){idx[i]=vf_vp9_get(&b,3);vf_vp9_get(&b,1);if(!vf_vp9_size_ok(refs->w[idx[i]],refs->h[idx[i]]))return -1;}
   unsigned found=0;
   for(unsigned i=0;i<3;i++)if(vf_vp9_get(&b,1)){*w=refs->w[idx[i]];*h=refs->h[idx[i]];found=1;break;}
   if(!found)vf_vp9_dimensions(&b,w,h);
  }
 }
 if(!vf_vp9_size_ok(*w,*h)||b.bad)return -1;
 if(vf_vp9_get(&b,1)){unsigned rw,rh;vf_vp9_dimensions(&b,&rw,&rh);if(!vf_vp9_size_ok(rw,rh))return -1;}
 if(b.bad)return -1;
 for(unsigned i=0;i<8;i++)if(refresh&(1u<<i)){refs->w[i]=*w;refs->h[i]=*h;}
 return inter?0:1;
}
/* Validate each member of a bounded superframe before decode. */
static inline int vf_vp9_guard(const uint8_t *p,size_t n,vf_vp9_refs *refs,unsigned *w,unsigned *h){
 if(!p||!n||n>VF_AU_MAX)return -1;
 vf_vp9_refs next=*refs;unsigned last=p[n-1],count=(last&7)+1,mag=((last>>3)&3)+1;
 size_t index=2+count*mag;
 if((last&0xe0)!=0xc0||index>n||p[n-index]!=last)
   return vf_vp9_guard_one(p,n,refs,w,h);
 size_t off=0,k=n-index+1;int first=-1;
 for(unsigned i=0;i<count;i++){
  uint32_t len=0;for(unsigned j=0;j<mag;j++)len|=(uint32_t)p[k++]<<(8*j);
  if(!len||len>n-index-off)return -1;
  int rc=vf_vp9_guard_one(p+off,len,&next,w,h);
  if(rc<0)return -1;
  if(!i)first=rc;
  off+=len;
 }
 if(off!=n-index)return -1;
 *refs=next;return first;
}
