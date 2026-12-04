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
 /* Two spatial layers: base ends without marker, enhancement skipped. */
 vf_au_reset(a);uint8_t base[]={0x2e,0,0,0x20,0x82},enh[]={0x2c,3,0,0x82};
 assert(vf_vp9_push(a,base,sizeof base,10,8,0)==1);
 assert(vf_vp9_push(a,enh,sizeof enh,11,8,1)==0);
 assert(vf_vp9_size_ok(1280,720)&&!vf_vp9_size_ok(1920,1080));
 /* A new independent picture can survive a missing end of its predecessor. */
 vf_au_reset(a);int lost=0;uint8_t single[]={0x0c,0x82};
 assert(vf_vp9_push_ex(a,start,sizeof start,20,9,0,&lost)==0&&!lost);
 assert(vf_vp9_push_ex(a,single,sizeof single,22,10,1,&lost)==1&&lost&&a->n==1&&a->data[0]==0x82);
 vf_au_reset(a);
 assert(vf_vp9_push_ex(a,end,sizeof end,30,11,0,&lost)==0&&lost);
 assert(vf_vp9_push_ex(a,end,sizeof end,31,11,1,&lost)==0&&!lost);
 assert(vf_vp9_push_ex(a,single,sizeof single,32,12,1,&lost)==1&&!lost);
 vf_au_reset(a);int filtered=0;uint8_t t0[]={0x2c,0,0,0x82},t1[]={0x2c,0x20,0,0x82};
 assert(vf_vp9_push_policy(a,t0,sizeof t0,50,1,1,1,&lost,&filtered)==1&&!lost&&!filtered);
 assert(vf_vp9_push_policy(a,t1,sizeof t1,51,2,1,1,&lost,&filtered)==0&&!lost&&filtered);
 assert(vf_vp9_push_policy(a,t0,sizeof t0,52,3,1,1,&lost,&filtered)==1&&!lost&&!filtered);
 free(a);return 0;
}
