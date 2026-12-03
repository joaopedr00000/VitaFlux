#include "video_vp9.h"
#include "video_payload.h"
#include <assert.h>
#include <stdlib.h>
int main(void){
 vf_h264_au *a=calloc(1,sizeof *a);assert(a);
 uint8_t start[]={0x88,1,0x82,0x49},end[]={0x84,1,0x83};
 assert(vf_vp9_push(a,start,sizeof start,65535,1,0)==0);
 assert(vf_vp9_push(a,end,sizeof end,0,1,1)==1&&a->n==3);
 assert(vf_vp9_push(a,start,sizeof start,3,2,0)<0);
 uint8_t bad[]={0x2c,2,0,1};size_t off;int b,e;assert(!vf_vp9_payload(bad,sizeof bad,&off,&b,&e));
 uint8_t shortp[]={0x8c,128};assert(!vf_vp9_payload(shortp,sizeof shortp,&off,&b,&e));
 uint8_t key[]={0x82,0x49,0x83,0x42,0x20,0x27,0xf0,0x16,0x70,0x00};
 vf_vp9_refs refs={0};unsigned w=0,h=0;
 assert(vf_vp9_key(key,sizeof key)==1);
 assert(vf_vp9_guard(key,sizeof key,&refs,&w,&h)==1&&w==640&&h==360);
 assert(vf_vp9_guard(key,4,&refs,&w,&h)<0);
 key[5]=0xff;assert(vf_vp9_guard(key,sizeof key,&refs,&w,&h)<0);
 vf_video_pts pts={0};vf_pt_add(pts.vp9,98);assert(vf_pt_has(pts.vp9,98)&&!vf_pt_has(pts.vp8,98));
 free(a);return 0;
}
