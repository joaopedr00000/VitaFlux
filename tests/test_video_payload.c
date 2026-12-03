#include "video_payload.h"
#include <assert.h>
int main(void){vf_video_pts p={0};vf_pt_add(p.h264,96);vf_pt_add(p.h264,102);vf_pt_add(p.vp8,110);vf_pt_add(p.vp8,127);vf_pt_add(p.vp8,128);assert(vf_pt_has(p.h264,96)&&vf_pt_has(p.h264,102)&&!vf_pt_has(p.h264,110));assert(vf_pt_has(p.vp8,110)&&vf_pt_has(p.vp8,127)&&!vf_pt_has(p.vp8,128));return 0;}
