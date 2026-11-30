#include "lk_signal.h"
#include "fluxer.h"
#include "tls/ws_client.h"
#include "console.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdlib.h>
static SceUID worker=-1;
static int cancel_flag,result;
static char url[9216],ca[256];
static int cancelled(void){return __atomic_load_n(&cancel_flag,__ATOMIC_ACQUIRE);}
static int lk_worker(SceSize n,void *arg){
 (void)n;(void)arg;
 int rc=-1,joined=0,offer=0;
 ws_client *w=cancelled()?NULL:ws_open(url,ca,NULL,"VitaFlux/VoiceLab2");
 vf_clear(url,sizeof url);
 if(w){
  char *buf=NULL;size_t cap=0;
  unsigned long long deadline=sceKernelGetProcessTimeWide()+12000000ull;
  while(!cancelled()&&sceKernelGetProcessTimeWide()<deadline){
   int binary=0,bytes=ws_recv_ex(w,&buf,&cap,&binary);
   if(bytes<0)break;
   if(bytes>0){
    int mask=binary?vf_lk_fields((const unsigned char*)buf,(size_t)bytes):-1;
    vf_clear(buf,(size_t)bytes);
    if(mask<0||(mask&4))break;
    if(mask&1){joined=1;console_logf("[livekit] JoinResponse received");}
    if(mask&2){offer=1;console_logf("[livekit] subscriber offer received");}
    if(joined&&offer){rc=1;break;}
   }else sceKernelDelayThread(20000);
  }
  if(joined){const unsigned char leave[]={0x42,0x00};ws_send_binary(w,leave,sizeof leave);}
  ws_close(w);
  if(buf){vf_clear(buf,cap);free(buf);}
 }
 if(cancelled())rc=-2;
 else if(rc<0&&joined)rc=-3;
 console_logf("[livekit] signaling result=%d join=%d offer=%d (no media)",rc,joined,offer);
 __atomic_store_n(&result,rc,__ATOMIC_RELEASE);return 0;
}
/* Called only by the Fluxer Gateway worker; never by the render thread. */
int vf_lk_begin(const char *endpoint,const char *token,const char *cacert){
 if(worker>=0){
  if(!__atomic_load_n(&result,__ATOMIC_ACQUIRE))return -1;
  sceKernelWaitThreadEnd(worker,NULL,NULL);sceKernelDeleteThread(worker);worker=-1;
 }
 if(!vf_lk_url(url,sizeof url,endpoint,token)){vf_clear(url,sizeof url);return -1;}
 snprintf(ca,sizeof ca,"%s",cacert);
 __atomic_store_n(&cancel_flag,0,__ATOMIC_RELEASE);
 __atomic_store_n(&result,0,__ATOMIC_RELEASE);
 worker=sceKernelCreateThread("vf_livekit",lk_worker,0x66,0x40000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);
 if(worker<0||sceKernelStartThread(worker,0,NULL)<0){
  if(worker>=0)sceKernelDeleteThread(worker);
  worker=-1;vf_clear(url,sizeof url);return -1;
 }
 return 0;
}
int vf_lk_result(void){return __atomic_load_n(&result,__ATOMIC_ACQUIRE);}
void vf_lk_cancel(void){__atomic_store_n(&cancel_flag,1,__ATOMIC_RELEASE);}
