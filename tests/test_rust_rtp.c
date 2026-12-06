#include "rtc_signal.h"
#include "rust_lab.h"
#include <assert.h>
#include <stdio.h>
static uint32_t seed=0x9e3779b9u;
static uint32_t rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 unsigned char p[128];unsigned accepted=0,rejected=0;
 for(unsigned i=0;i<100000;i++){
  for(unsigned j=0;j<sizeof p;j++)p[j]=(unsigned char)rnd();
  size_t n=rnd()%sizeof p;unsigned pt=111;
  p[0]=(i%3==0)?0x80:(0x80|(p[0]&63));p[1]=(i%5==0)?112:111;
  vf_span c={0};uint16_t seq=0;vf_rust_rtp_span r={0};
  int a=vf_rtp_payload_c(p,n,pt,&c,&seq),b=vf_rust_rtp(p,n,pt,&r);
  assert(a==b);if(a){assert((size_t)(c.p-p)==r.offset&&c.n==r.length&&seq==r.seq);accepted++;}else rejected++;
 }
 assert(accepted&&rejected);printf("RTP parity: %u accepted / %u rejected\n",accepted,rejected);return 0;
}
