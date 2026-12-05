#include "video_payload.h"
#include <assert.h>
int main(void){vf_video_pts p={0};vf_pt_add(p.h264,96);vf_pt_add(p.h264,102);vf_pt_add(p.vp8,110);vf_pt_add(p.vp8,127);vf_pt_add(p.vp8,128);assert(vf_pt_has(p.h264,96)&&vf_pt_has(p.h264,102)&&!vf_pt_has(p.h264,110));assert(vf_pt_has(p.vp8,110)&&vf_pt_has(p.vp8,127)&&!vf_pt_has(p.vp8,128));vf_rtx_sdp(&p,"a=fmtp:97 apt=96\r\na=fmtp:111 apt=110\r\na=fmtp:112 apt=103\r\na=ssrc-group:FID 123 456\r\n");assert(p.rtx_apt[97]==97&&p.rtx_apt[111]==111&&!p.rtx_apt[112]);assert(p.primary_ssrc==123&&p.rtx_ssrc==456);return 0;}
