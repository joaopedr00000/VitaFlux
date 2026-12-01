#include "echo_lab.h"
#include <assert.h>
#include <stdio.h>
int main(void){vf_echo_history h={0};int16_t output[960],mic[320];uint32_t r=42;
 for(int j=0;j<8;j++){for(int i=0;i<320;i++){r=r*1664525u+1013904223u;int16_t v=(int16_t)((int)(r>>20)-2048);output[i*3]=output[i*3+1]=output[i*3+2]=v;}vf_echo_push(&h,output);}
 long before=0,after=0;for(int i=0;i<320;i++){mic[i]=h.data[960+i]/2;before+=mic[i]*mic[i];}
 assert(vf_echo_reduce(&h,mic));for(int i=0;i<320;i++)after+=mic[i]*mic[i];assert(after<before/4);
 puts("echo correlation lab: PASS");return 0;}
