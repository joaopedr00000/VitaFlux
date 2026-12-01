#include "video_rtp.h"
#include <assert.h>
static vf_h264_au a;
int main(void){
 unsigned char one[]={0x65,1,2},start[]={0x7c,0x85,1,2},end[]={0x7c,0x45,3,4},stap[]={24,0,2,0x67,1,0,2,0x68,2};
 assert(vf_h264_push(&a,one,sizeof one,1,10,1)==1&&a.n==7&&a.data[4]==0x65);
 assert(vf_h264_push(&a,start,sizeof start,2,20,0)==0);
 assert(vf_h264_push(&a,end,sizeof end,3,20,1)==1&&a.n==9&&a.data[8]==4);
 assert(vf_h264_push(&a,start,sizeof start,4,30,0)==0);
 assert(vf_h264_push(&a,end,sizeof end,6,30,1)==-1);
 assert(vf_h264_push(&a,stap,sizeof stap,7,40,1)==1&&a.n==12&&a.data[4]==0x67&&a.data[10]==0x68);
 assert(vf_h264_push(&a,stap,4,8,50,1)==-1);return 0;
}
