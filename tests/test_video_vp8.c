#include <assert.h>
#include "video_vp8.h"
int main(void){
 vf_h264_au a={0};unsigned w=0,h=0;
 unsigned char p[]={0x90,0xf0,0x81,0x02,0x12,0x00,0,0,0,0x9d,1,0x2a,0x80,2,0x68,1};
 assert(vf_vp8_push(&a,p,sizeof p,65535,10,0)==0);
 unsigned char q[]={0x00,0x12,0x34};
 assert(vf_vp8_push(&a,q,sizeof q,0,10,1)==1);
 assert(vf_vp8_key_size(a.data,a.n,&w,&h)==1&&w==640&&h==360);
 assert(vf_vp8_push(&a,p,sizeof p,5,11,0)==0);
 assert(vf_vp8_push(&a,q,sizeof q,7,11,1)==-1);
 assert(vf_vp8_push(&a,q,sizeof q,8,12,1)==-1);
 assert(vf_vp8_push(&a,p,2,9,12,1)==-1);
 vf_au_reset(&a);
 unsigned char delta[]={0x10,1,2,3};
 assert(vf_vp8_push(&a,p,sizeof p,20,20,1)==1);
 assert(vf_vp8_push(&a,delta,sizeof delta,22,21,1)==-1);
 assert(!vf_vp8_size_ok(8,8));assert(vf_vp8_size_ok(16,16));assert(vf_vp8_size_ok(360,640));assert(!vf_vp8_size_ok(1280,720));assert(!vf_vp8_size_ok(640,480));
 return 0;
}
