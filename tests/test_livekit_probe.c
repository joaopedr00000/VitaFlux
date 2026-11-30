#include "livekit_probe.h"
#include <assert.h>
int main(void){
 char url[4096];const char *jwt="aaaaaaa.bbbbbbbb.cccccccc";
 assert(vf_lk_url("wss://voice.fluxer.app",jwt,url,sizeof url)&&strstr(url,"/rtc?access_token="));
 assert(vf_lk_url("wss://voice.fluxer.media/livekit/",jwt,url,sizeof url)&&strstr(url,"/livekit/rtc?"));
 assert(!vf_lk_url("ws://voice.fluxer.app",jwt,url,sizeof url));
 assert(!vf_lk_url("wss://fluxer.app.evil.net",jwt,url,sizeof url));
 assert(!vf_lk_url("wss://voice.fluxer.app", "a.b.c&x=1",url,sizeof url));
 const unsigned char yes[]={10,2,8,1},no[]={18,2,8,1},bad[]={10,8,8,1};
 assert(vf_lk_signal(yes,sizeof yes)==1);assert(vf_lk_signal(no,sizeof no)==0);assert(vf_lk_signal(bad,sizeof bad)==-1);
 return 0;
}
