#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VF_VIEW_W 640u
#define VF_VIEW_H 360u
#define VF_VIEW_FPS 30u
/* Vita AVC fallback is bounded to Full HD (including macroblock padding).
 * All displayed textures fit the 640x360 box without upscaling. */
#define VF_SOURCE_W 1920u
#define VF_SOURCE_H 1088u
static inline unsigned vf_view_width(unsigned height){return height==540?960u:height==480?854u:height==240?426u:height==144?256u:VF_VIEW_W;}
static inline int vf_video_fit_at(unsigned w,unsigned h,unsigned height,unsigned *ow,unsigned *oh){
 if(!w||!h||w>VF_SOURCE_W||h>VF_SOURCE_H)return 0;
 unsigned a=w,b=h;
 unsigned width=vf_view_width(height);
 if(height!=144&&height!=240&&height!=360&&height!=480&&height!=540)height=360;
 if(a>width){b=(unsigned)((uint64_t)b*width/a);a=width;}
 if(b>height){a=(unsigned)((uint64_t)a*height/b);b=height;}
 *ow=a?a:1;*oh=b?b:1;return 1;
}
static inline int vf_video_fit(unsigned w,unsigned h,unsigned *ow,unsigned *oh){return vf_video_fit_at(w,h,VF_VIEW_H,ow,oh);}
/* Bounded SPS parser: remove emulation prevention bytes, parse chroma and
 * cropping, and reject unsupported interlaced, non-8-bit, oversized streams. */
typedef struct {uint8_t data[2048];size_t n,bit;int bad;} vf_sps_bits;
static inline unsigned vf_sps_get(vf_sps_bits *b,unsigned n){
 if(n>32||b->bit>b->n*8||n>b->n*8-b->bit){b->bad=1;return 0;}
 unsigned v=0;while(n--){size_t k=b->bit++;v=(v<<1)|((b->data[k/8]>>(7-k%8))&1u);}return v;
}
static inline unsigned vf_sps_ue(vf_sps_bits *b){
 unsigned z=0;while(!b->bad&&!vf_sps_get(b,1)){if(++z>24){b->bad=1;return 0;}}
 if(b->bad)return 0;
 return ((1u<<z)-1u)+vf_sps_get(b,z);
}
static inline int vf_sps_se(vf_sps_bits *b){unsigned v=vf_sps_ue(b);return v&1?(int)((v+1)/2):-(int)(v/2);}
static inline int vf_sps_high(unsigned p){
 switch(p){case 44:case 83:case 86:case 100:case 110:case 118:case 122:case 128:case 134:case 135:case 138:case 139:case 144:case 244:return 1;default:return 0;}
}
typedef struct {unsigned coded_w,coded_h,w,h,refs,left,top;} vf_sps_size;
static inline int vf_sps_parse(const uint8_t *nal,size_t n,vf_sps_size *out){
 if(!nal||!out||n<4||n>2048||(nal[0]&31)!=7)return 0;
 vf_sps_bits b={0};unsigned zeros=0;
 for(size_t i=1;i<n;i++){unsigned x=nal[i];if(zeros>=2&&x==3){zeros=0;continue;}b.data[b.n++]=(uint8_t)x;zeros=x==0?zeros+1:0;}
 unsigned profile=vf_sps_get(&b,8);vf_sps_get(&b,16);vf_sps_ue(&b);
 unsigned chroma=1;
 if(vf_sps_high(profile)){
  chroma=vf_sps_ue(&b);if(chroma!=1)return 0;
  if(vf_sps_ue(&b)!=0||vf_sps_ue(&b)!=0)return 0;
  vf_sps_get(&b,1);
  if(vf_sps_get(&b,1))for(unsigned i=0;i<8;i++)if(vf_sps_get(&b,1)){
   int last=8,next=8;unsigned lim=i<6?16:64;
   for(unsigned j=0;j<lim;j++){if(next)next=(last+vf_sps_se(&b))&255;if(next)last=next;if(b.bad)return 0;}
  }
 }else if(profile!=66&&profile!=77&&profile!=88)return 0;
 unsigned logframe=vf_sps_ue(&b),poc=vf_sps_ue(&b);if(logframe>12||poc>2)return 0;
 if(poc==0){if(vf_sps_ue(&b)>12)return 0;}
 else if(poc==1){vf_sps_get(&b,1);vf_sps_se(&b);vf_sps_se(&b);unsigned count=vf_sps_ue(&b);if(count>255)return 0;while(count--)vf_sps_se(&b);}
 unsigned refs=vf_sps_ue(&b);if(refs>4)return 0;
 vf_sps_get(&b,1);
 unsigned mw=vf_sps_ue(&b),mh=vf_sps_ue(&b);
 if(mw>=VF_SOURCE_W/16||mh>=VF_SOURCE_H/16||!vf_sps_get(&b,1))return 0;
 vf_sps_get(&b,1);unsigned left=0,right=0,top=0,bottom=0;
 if(vf_sps_get(&b,1)){left=vf_sps_ue(&b);right=vf_sps_ue(&b);top=vf_sps_ue(&b);bottom=vf_sps_ue(&b);}
 unsigned cw=(mw+1)*16,ch=(mh+1)*16;
 if(b.bad||left>=cw/2||right>=cw/2||top>=ch/2||bottom>=ch/2||left+right>=cw/2||top+bottom>=ch/2)return 0;
 *out=(vf_sps_size){cw,ch,cw-2*(left+right),ch-2*(top+bottom),refs?refs:1,left*2,top*2};return 1;
}
static inline size_t vf_annex_start(const uint8_t *p,size_t n,size_t from,size_t *prefix){
 for(size_t i=from;i+3<=n;i++)if(!p[i]&&!p[i+1]){
  if(p[i+2]==1){*prefix=3;return i;}
  if(i+4<=n&&!p[i+2]&&p[i+3]==1){*prefix=4;return i;}
 }*prefix=0;return n;
}
/* Return 1 for a valid SPS, 0 if absent, -1 if malformed/unsupported. */
static inline int vf_au_sps(const uint8_t *p,size_t n,vf_sps_size *out){
 size_t pre=0,i=vf_annex_start(p,n,0,&pre);
 while(i<n){size_t off=i+pre,pre2=0,j=vf_annex_start(p,n,off,&pre2);
  if(off<j&&(p[off]&31)==7)return vf_sps_parse(p+off,j-off,out)?1:-1;
  i=j;pre=pre2;
 }return 0;
}
static inline int vf_au_has_nal(const uint8_t *p,size_t n,unsigned type){
 size_t pre=0,i=vf_annex_start(p,n,0,&pre);
 while(i<n){size_t off=i+pre;if(off<n&&(p[off]&31)==type)return 1;i=vf_annex_start(p,n,off,&pre);}return 0;
}
static inline int vf_au_has_idr(const uint8_t *p,size_t n){return vf_au_has_nal(p,n,5);}
/* Nearest-neighbour downscale: no allocation, no unaligned word reads. */
static inline void vf_rgba_fit(uint8_t *dst,unsigned ds,unsigned dw,unsigned dh,const uint8_t *src,unsigned ss,unsigned sw,unsigned sh){
 if(!dw||!dh||!sw||!sh)return;
 if(dw==sw&&dh==sh){for(unsigned y=0;y<dh;y++)memcpy(dst+(size_t)y*ds,src+(size_t)y*ss,(size_t)dw*4);return;}
 for(unsigned y=0;y<dh;y++){
  const uint8_t *row=src+(size_t)(y*sh/dh)*ss;uint8_t *d=dst+(size_t)y*ds;
  unsigned sy=0,rem=0,step=sw/dw,rest=sw%dw;
  for(unsigned x=0;x<dw;x++){memcpy(d+x*4,row+sy*4,4);sy+=step;rem+=rest;if(rem>=dw){rem-=dw;sy++;}}
 }
}

/* The hardware decoder writes uncached physical memory. Read each selected
 * source row sequentially into cached scratch before gathering pixels. */
static inline void vf_rgba_fit_cached(uint8_t *dst,unsigned ds,unsigned dw,unsigned dh,const uint8_t *src,unsigned ss,unsigned sw,unsigned sh,uint8_t *scratch,size_t capacity){
 if(!dw||!dh||!sw||!sh)return;
 if(dw==sw||!scratch||capacity<(size_t)sw*4){vf_rgba_fit(dst,ds,dw,dh,src,ss,sw,sh);return;}
 unsigned step=sw/dw,rest=sw%dw;
 for(unsigned y=0;y<dh;y++){
  memcpy(scratch,src+(size_t)(y*sh/dh)*ss,(size_t)sw*4);
  uint8_t *d=dst+(size_t)y*ds;unsigned sx=0,rem=0;
  for(unsigned x=0;x<dw;x++){memcpy(d+x*4,scratch+sx*4,4);sx+=step;rem+=rest;if(rem>=dw){rem-=dw;sx++;}}
 }
}

/* Rate cap for display only; decode all reference AUs. Full HD and 540p
 * use 24fps maximum; keep established lower-resolution non-HD profiles. */
static inline unsigned vf_video_target_fps(unsigned q,int hd,unsigned limit){
 if(q<=144)return 5;
 if(q<=240)return 10;
 unsigned cap=(hd||q>=540)?24:30;
 return limit<cap?limit:cap;
}
/* Deadline-based pacing, not elapsed-since-last-frame gating. A 30fps
 * input at 24fps should retain 4/5 pictures, not fall to 15fps.
 * No catch-up burst after a long input gap; reset on profile change. */
typedef struct {uint64_t next;unsigned fps;} vf_video_pacer;
static inline int vf_video_pace(vf_video_pacer *p,uint64_t now,unsigned fps){
 if(!fps)return 0;
 uint64_t step=(1000000ull+fps-1)/fps;
 if(p->fps!=fps||!p->next){p->fps=fps;p->next=now+step;return 1;}
 if(now<p->next)return 0;
 if(now-p->next>=step)p->next=now+step;
 else p->next+=step;
 return 1;
}
