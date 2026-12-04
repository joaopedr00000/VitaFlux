#include "voice_dsp.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 vf_dsp d;assert(vf_dsp_open(&d));
 int16_t mic[320],far[320]={0},original[320];
 for(int i=0;i<320;i++)mic[i]=original[i]=(int16_t)(i*3-480);
 vf_dsp_process(&d,mic,far,0,0);assert(!memcmp(mic,original,sizeof mic));
 /* Delayed synthetic echo; run adaptation then verify finite PCM and
  * attenuation after convergence. This is not a physical acoustic test. */
 uint32_t seed=17;int16_t hist[640]={0};unsigned pos=0;int64_t before=0,after=0;
 for(int f=0;f<300;f++){
  for(int i=0;i<320;i++){seed=seed*1664525u+1013904223u;far[i]=(int16_t)((int)(seed>>19)-4096);hist[pos]=far[i];mic[i]=hist[(pos+640-400)%640]/2;pos=(pos+1)%640;if(f>=250)before+=(int64_t)mic[i]*mic[i];}
  vf_dsp_process(&d,mic,far,1,0);
  if(f>=250)for(int i=0;i<320;i++)after+=(int64_t)mic[i]*mic[i];
 }
 printf("synthetic echo energy before=%lld after=%lld\n",(long long)before,(long long)after);
 assert(before>0&&after<before);
 vf_dsp_process(&d,mic,far,0,1);vf_dsp_process(&d,mic,far,0,0);
 memcpy(mic,original,sizeof mic);vf_dsp_process(&d,mic,far,0,0);assert(!memcmp(mic,original,sizeof mic));
 vf_dsp_close(&d);return 0;
}
