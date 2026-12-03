#include "video_reorder.h"
#include "video_payload.h"
#include <assert.h>
int main(void){
 vf_reorder r={0};vf_reorder_packet q;uint8_t b=1;
 assert(vf_reorder_offer(&r,&b,1,65535,1,0,1)==1);assert(vf_reorder_pop(&r,&q)&&q.seq==65535);
 assert(vf_reorder_offer(&r,&b,1,1,1,1,2)==1);assert(!vf_reorder_pop(&r,&q));
 assert(vf_reorder_offer(&r,&b,1,0,1,0,3)==1);assert(vf_reorder_pop(&r,&q)&&q.seq==0);assert(vf_reorder_pop(&r,&q)&&q.seq==1);
 assert(vf_reorder_offer(&r,&b,1,100,1,1,4)==-1);assert(vf_reorder_pop(&r,&q)&&q.seq==100);
 vf_reorder_reset(&r);
 assert(vf_reorder_offer(&r,&b,1,100,1,0,1)==1&&vf_reorder_pop(&r,&q));
 assert(vf_reorder_offer(&r,&b,1,130,1,0,2)==1&&!vf_reorder_pop(&r,&q));
 assert(vf_reorder_offer(&r,&b,1,131,1,0,180003)==-1);
 assert(vf_reorder_pop(&r,&q)&&q.seq==130);
 assert(vf_reorder_pop(&r,&q)&&q.seq==131);
 vf_video_pts p={0};vf_pt_add(p.vp9,98);vf_rtx_sdp(&p,"a=fmtp:99 apt=98\r\na=ssrc-group:FID 10 11\r\n");assert(p.rtx_apt[99]==99&&p.primary_ssrc==10&&p.rtx_ssrc==11);return 0;
}
