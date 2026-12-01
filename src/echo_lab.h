#pragma once
#include <stdint.h>
#include <string.h>
/* Experimental correlated echo reduction, not production acoustic AEC.
 * 160ms history, 16kHz. Suppress only a strongly correlated delayed component. */
#define VF_ECHO_HISTORY 2560
typedef struct {int16_t data[VF_ECHO_HISTORY];unsigned used;} vf_echo_history;
static inline void vf_echo_push(vf_echo_history *h,const int16_t *out){
 memmove(h->data,h->data+320,(VF_ECHO_HISTORY-320)*sizeof(int16_t));
 for(int i=0;i<320;i++)h->data[VF_ECHO_HISTORY-320+i]=(int16_t)(((int)out[i*3]+out[i*3+1]+out[i*3+2])/3);
 if(h->used<VF_ECHO_HISTORY)h->used+=320;
}
static inline int vf_echo_reduce(const vf_echo_history *h,int16_t *mic){
 if(h->used<640)return 0;
 double energy=0;for(int i=0;i<320;i+=4)energy+=(double)mic[i]*mic[i];
 if(energy<80000)return 0;
 double best=0,gain=0;int offset=-1;
 int first=VF_ECHO_HISTORY-(int)h->used;
 for(int phase=0;phase<2;phase++){
  if(phase&&offset<0)break;
  int low=phase?offset-15:first,high=phase?offset+15:VF_ECHO_HISTORY-320;
  if(low<first)low=first;
  if(high>VF_ECHO_HISTORY-320)high=VF_ECHO_HISTORY-320;
  for(int j=low;j<=high;j+=phase?1:16){double xy=0,xx=0;
   for(int i=0;i<320;i+=4){double x=h->data[j+i];xy+=x*mic[i];xx+=x*x;}
   if(xx<80000||xy<=0)continue;
   double score=xy*xy/(xx*energy);
   if(score>best){best=score;offset=j;gain=xy/xx;}
  }
 }
 if(offset<0||best<0.64||gain<0.03||gain>2.0)return 0;
 gain*=0.85;
 for(int i=0;i<320;i++){int v=(int)(mic[i]-gain*h->data[offset+i]);mic[i]=(int16_t)(v>32767?32767:v<-32768?-32768:v);}
 return 1;
}
