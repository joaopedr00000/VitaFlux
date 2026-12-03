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
 assert(!memcmp(a,b,sizeof a));return 0;
}
