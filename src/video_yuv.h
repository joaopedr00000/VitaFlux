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
