#pragma once
#include <stdint.h>
static inline uint8_t vf_rgb_clip(int v){return (uint8_t)(v<0?0:v>255?255:v);}
static inline void vf_yuv_pixel(uint8_t *d,int y,int r,int g,int b){
 int c=y-16;if(c<0)c=0;c*=298;
 d[0]=vf_rgb_clip((c+r+128)>>8);d[1]=vf_rgb_clip((c+g+128)>>8);d[2]=vf_rgb_clip((c+b+128)>>8);d[3]=255;
}
/* I420 -> RGBA, limited-range BT.601, same as original path. */
static inline void vf_yuv_rgba_scalar(uint8_t *dst,unsigned ds,const uint8_t *yp,unsigned ys,const uint8_t *up,unsigned us,const uint8_t *vp,unsigned vs,unsigned w,unsigned h){
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){int u=up[(y/2)*us+x/2]-128,v=vp[(y/2)*vs+x/2]-128;vf_yuv_pixel(dst+y*ds+x*4,yp[y*ys+x],409*v,-100*u-208*v,516*u);}
}
static inline void vf_yuv_rgba_pair(uint8_t *dst,unsigned ds,const uint8_t *yp,unsigned ys,const uint8_t *up,unsigned us,const uint8_t *vp,unsigned vs,unsigned w,unsigned h){
 for(unsigned y=0;y<h;y+=2)for(unsigned x=0;x<w;x+=2){
  int u=up[(y/2)*us+x/2]-128,v=vp[(y/2)*vs+x/2]-128,r=409*v,g=-100*u-208*v,b=516*u;
  vf_yuv_pixel(dst+y*ds+x*4,yp[y*ys+x],r,g,b);
  if(x+1<w)vf_yuv_pixel(dst+y*ds+(x+1)*4,yp[y*ys+x+1],r,g,b);
  if(y+1<h){vf_yuv_pixel(dst+(y+1)*ds+x*4,yp[(y+1)*ys+x],r,g,b);
   if(x+1<w)vf_yuv_pixel(dst+(y+1)*ds+(x+1)*4,yp[(y+1)*ys+x+1],r,g,b);}
 }
}

#include <string.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define VF_YUV_NEON 1
#else
#define VF_YUV_NEON 0
#endif
/* I420 to NV12, contiguous Y then UV with independent source strides.
 * Caller supplies positive dimensions and an even pitch >= 2*ceil(w/2). */
static inline void vf_yuv_nv12(uint8_t *dst,unsigned pitch,const uint8_t *yp,unsigned ys,const uint8_t *up,unsigned us,const uint8_t *vp,unsigned vs,unsigned w,unsigned h){
 for(unsigned j=0;j<h;j++){
  uint8_t *d=dst+j*pitch;const uint8_t *s=yp+j*ys;
  memcpy(d,s,w);memset(d+w,s[w-1],pitch-w);
 }
 uint8_t *uv=dst+(size_t)pitch*h;unsigned cw=(w+1)/2;
 for(unsigned j=0;j<(h+1)/2;j++){
  uint8_t *d=uv+j*pitch;const uint8_t *u=up+j*us,*v=vp+j*vs;unsigned x=0;
#if VF_YUV_NEON
  for(;x+8<=cw;x+=8){uint8x8x2_t z;z.val[0]=vld1_u8(u+x);z.val[1]=vld1_u8(v+x);vst2_u8(d+2*x,z);}
#endif
  for(;x<cw;x++){d[2*x]=u[x];d[2*x+1]=v[x];}
  for(unsigned k=2*cw;k<pitch;k+=2){d[k]=u[cw-1];d[k+1]=v[cw-1];}
 }
}
/* Bit-identical to limited-range BT.601 scalar, including clipping. */
static inline void vf_yuv_rgba_neon(uint8_t *dst,unsigned ds,const uint8_t *yp,unsigned ys,const uint8_t *up,unsigned us,const uint8_t *vp,unsigned vs,unsigned w,unsigned h){
#if VF_YUV_NEON
 for(unsigned j=0;j<h;j++){
  unsigned x=0;uint8_t *d=dst+j*ds;const uint8_t *l=yp+j*ys,*u=up+(j/2)*us,*v=vp+(j/2)*vs;
  for(;x+8<=w;x+=8){
   int16_t uu[8],vv[8];for(unsigned k=0;k<8;k++){uu[k]=(int)u[(x+k)/2]-128;vv[k]=(int)v[(x+k)/2]-128;}
   int16x8_t c=vreinterpretq_s16_u16(vmovl_u8(vqsub_u8(vld1_u8(l+x),vdup_n_u8(16))));
   int16x8_t a=vld1q_s16(uu),b=vld1q_s16(vv);
   uint8x8x4_t out;int16x4_t r[2],g[2],bl[2];
   for(unsigned k=0;k<2;k++){
    int16x4_t cc=k?vget_high_s16(c):vget_low_s16(c),uc=k?vget_high_s16(a):vget_low_s16(a),vc=k?vget_high_s16(b):vget_low_s16(b);
    int32x4_t base=vaddq_s32(vmull_n_s16(cc,298),vdupq_n_s32(128));
    r[k]=vshrn_n_s32(vmlal_n_s16(base,vc,409),8);
    g[k]=vshrn_n_s32(vmlal_n_s16(vmlal_n_s16(base,uc,-100),vc,-208),8);
    bl[k]=vshrn_n_s32(vmlal_n_s16(base,uc,516),8);
   }
   out.val[0]=vqmovun_s16(vcombine_s16(r[0],r[1]));out.val[1]=vqmovun_s16(vcombine_s16(g[0],g[1]));out.val[2]=vqmovun_s16(vcombine_s16(bl[0],bl[1]));out.val[3]=vdup_n_u8(255);vst4_u8(d+x*4,out);
  }
  for(;x<w;x++){int uc=u[x/2]-128,vc=v[x/2]-128;vf_yuv_pixel(d+x*4,l[x],409*vc,-100*uc-208*vc,516*uc);}
 }
#else
 vf_yuv_rgba_pair(dst,ds,yp,ys,up,us,vp,vs,w,h);
#endif
}

/* Planar AVC output -> reduced NV12. Preserve chroma phase, sample visible
 * dimensions only, and use sequential NEON loads for exact half scale. */
static inline void vf_i420_scale_nv12(uint8_t *dst,unsigned dw,unsigned dh,const uint8_t *yp,const uint8_t *up,const uint8_t *vp,unsigned pitch,unsigned sw,unsigned sh){
 for(unsigned j=0;j<dh;j++){
  const uint8_t *r=yp+(size_t)(j*sh/dh)*pitch;uint8_t *d=dst+(size_t)j*dw;unsigned i=0;
#if VF_YUV_NEON
  if(sw==2*dw)for(;i+16<=dw;i+=16){uint8x16x2_t a=vld2q_u8(r+2*i);vst1q_u8(d+i,a.val[0]);}
#endif
  unsigned pos=i*sw/dw,rem=i*sw%dw,step=sw/dw,rest=sw%dw;
  for(;i<dw;i++){d[i]=r[pos];pos+=step;rem+=rest;if(rem>=dw){rem-=dw;pos++;}}
 }
 unsigned cw=dw/2,ch=dh/2,scw=sw/2,sch=sh/2;uint8_t *uv=dst+(size_t)dw*dh;
 for(unsigned j=0;j<ch;j++){
  const uint8_t *u=up+(size_t)(j*sch/ch)*(pitch/2),*v=vp+(size_t)(j*sch/ch)*(pitch/2);uint8_t *d=uv+(size_t)j*dw;unsigned i=0;
#if VF_YUV_NEON
  if(scw==2*cw)for(;i+8<=cw;i+=8){uint8x8x2_t a=vld2_u8(u+2*i),b=vld2_u8(v+2*i),pair;pair.val[0]=a.val[0];pair.val[1]=b.val[0];vst2_u8(d+2*i,pair);}
#endif
  unsigned pos=i*scw/cw,rem=i*scw%cw,step=scw/cw,rest=scw%cw;
  for(;i<cw;i++){d[2*i]=u[pos];d[2*i+1]=v[pos];pos+=step;rem+=rest;if(rem>=cw){rem-=cw;pos++;}}
 }
}
