#include "lk_signal.h"
#include <assert.h>
int main(void){
 char url[1024];const unsigned char join[]={0x0a,1,0},offer[]={0x1a,1,0},leave[]={0x42,0},broken[]={0x0a,127},bad[]={0x80};
 assert(vf_lk_fields(join,sizeof join)==1);
 assert(vf_lk_fields(offer,sizeof offer)==2);
 assert(vf_lk_fields(leave,sizeof leave)==4);
 assert(vf_lk_fields(broken,sizeof broken)==-1);
 assert(vf_lk_fields(bad,sizeof bad)==-1);
 assert(vf_lk_url(url,sizeof url,"wss://voice.example.com/livekit/","a.b.c"));
 assert(strstr(url,"/livekit/rtc?access_token=a.b.c"));
 assert(!vf_lk_url(url,sizeof url,"ws://voice.example.com","a.b.c"));
 assert(!vf_lk_url(url,sizeof url,"wss://voice.example.com?x=1","a.b.c"));
 assert(!vf_lk_url(url,sizeof url,"wss://voice.example.com","a.b.c&bad"));
 assert(!vf_lk_url(url,8,"wss://voice.example.com","a.b.c"));
 return 0;
}
