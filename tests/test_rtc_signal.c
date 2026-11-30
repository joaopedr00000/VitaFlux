#include "rtc_signal.h"
#include <assert.h>
int main(void){
 unsigned char b[64];vf_writer w={b,0,sizeof b,1};
 vf_put_text(&w,1,"offer");vf_put_text(&w,2,"v=0");vf_put_num(&w,3,42);
 vf_pb p={.rest={b,w.n}};
 assert(vf_next(&p)==1&&p.field==1&&p.bytes.n==5);
 char txt[16];assert(vf_text(p.bytes,txt,sizeof txt)&&!strcmp(txt,"offer"));
 assert(vf_next(&p)==1&&p.field==2);assert(vf_next(&p)==1&&p.value==42);assert(!vf_next(&p));
 unsigned char bad[]={10,255,255};p=(vf_pb){.rest={bad,sizeof bad}};assert(vf_next(&p)==-1);
 unsigned char rtp[]={0x90,111,0,1,0,0,0,0,0,0,0,1,0xbe,0xde,0,1,0,0,0,0,0xaa,0xbb};
 vf_span out;uint16_t seq;assert(vf_rtp_payload(rtp,sizeof rtp,111,&out,&seq)&&seq==1&&out.n==2&&out.p[0]==0xaa);
 assert(!vf_rtp_payload(rtp,sizeof rtp,112,&out,&seq));assert(!vf_rtp_payload(rtp,16,111,&out,&seq));
 return 0;
}
