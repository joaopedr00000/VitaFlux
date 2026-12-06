#include "rust_lab.h"
#include "rtc_signal.h"
#include "console.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
int vf_rust_enabled=0;
static uint32_t rng=0x9e3779b9u;
static uint32_t rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int verify(void){
 unsigned char p[64];for(unsigned i=0;i<1024;i++){
  for(unsigned j=0;j<sizeof p;j++)p[j]=(unsigned char)rnd();
  size_t n=rnd()%sizeof p;p[0]=i%3==0?0x80:(0x80|(p[0]&63));p[1]=i%5==0?112:111;
  vf_span c={0};uint16_t seq=0;vf_rust_rtp_span r={0};
  int a=vf_rtp_payload_c(p,n,111,&c,&seq),b=vf_rust_rtp(p,n,111,&r);
  if(a!=b||(a&&((size_t)(c.p-p)!=r.offset||c.n!=r.length||seq!=r.seq)))return 0;
 }return 1;
}
void vf_rust_lab_boot(void){
 SceKernelFreeMemorySizeInfo before={0},after={0};before.size=sizeof before;after.size=sizeof after;
 int mb=sceKernelGetFreeMemorySize(&before);
 int ok=verify();if(!ok){console_logf("[rust-lab] parity FAIL; C fallback");return;}
 unsigned char p[64]={0x80,111};volatile unsigned cs=0,rs=0;
 const unsigned loops=20000;uint64_t t=sceKernelGetSystemTimeWide();
 for(unsigned i=0;i<loops;i++){p[2]=(unsigned char)(i>>8);p[3]=(unsigned char)i;vf_span c;uint16_t seq;if(vf_rtp_payload_c(p,sizeof p,111,&c,&seq))cs+=seq+(unsigned)c.n;}
 uint64_t c_us=sceKernelGetSystemTimeWide()-t;t=sceKernelGetSystemTimeWide();
 for(unsigned i=0;i<loops;i++){p[2]=(unsigned char)(i>>8);p[3]=(unsigned char)i;vf_rust_rtp_span r;if(vf_rust_rtp(p,sizeof p,111,&r))rs+=r.seq+(unsigned)r.length;}
 uint64_t r_us=sceKernelGetSystemTimeWide()-t;
 int ma=sceKernelGetFreeMemorySize(&after);int parity=cs==rs;
 /* Prefer C unless the experimental Rust backend wins this exact workload
    by at least 10%; this is a microbenchmark, not a full-call benchmark. */
 vf_rust_enabled=parity&&r_us>0&&c_us>0&&r_us*10<=c_us*9;
 console_logf("[rust-lab] parity=%d backend=%s loops=%u c_us=%u rust_us=%u checksum=%u",parity,vf_rust_enabled?"rust":"C",loops,(unsigned)c_us,(unsigned)r_us,(unsigned)rs);
 console_logf("[rust-lab] RAM before_rc=%d after_rc=%d user_before=%d user_after=%d cdram_before=%d cdram_after=%d",mb,ma,before.size_user,after.size_user,before.size_cdram,after.size_cdram);
}
