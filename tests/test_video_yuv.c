#include "video_yuv.h"
#include <assert.h>
#include <string.h>
int main(void){
 uint8_t y[15],u[6],v[6],a[80],b[80];
 for(unsigned i=0;i<15;i++)y[i]=(uint8_t)(i*17);
 for(unsigned i=0;i<6;i++){u[i]=(uint8_t)(i*41);v[i]=(uint8_t)(255-i*37);}
 memset(a,0,sizeof a);memset(b,0,sizeof b);
 vf_yuv_rgba_scalar(a,20,y,5,u,3,v,3,5,3);
 vf_yuv_rgba_pair(b,20,y,5,u,3,v,3,5,3);
 assert(!memcmp(a,b,sizeof a));memset(b,0,sizeof b);vf_yuv_rgba_neon(b,20,y,5,u,3,v,3,5,3);assert(!memcmp(a,b,sizeof a));uint8_t nv[80]={0};vf_yuv_nv12(nv,8,y,5,u,3,v,3,5,3);assert(nv[0]==y[0]&&nv[7]==y[4]&&nv[24]==u[0]&&nv[25]==v[0]&&nv[32]==u[3]);uint8_t yy[51],uu[18],vv[18],aa[204],bb[204];for(unsigned i=0;i<51;i++)yy[i]=(uint8_t)(i*47);for(unsigned i=0;i<18;i++){uu[i]=(uint8_t)(i*23);vv[i]=(uint8_t)(255-i*13);}vf_yuv_rgba_scalar(aa,68,yy,17,uu,9,vv,9,17,3);vf_yuv_rgba_neon(bb,68,yy,17,uu,9,vv,9,17,3);assert(!memcmp(aa,bb,sizeof aa));return 0;
}
