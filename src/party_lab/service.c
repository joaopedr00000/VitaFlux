/* Background voice feasibility test. No login, remote SDP, transmission or persistent microphone data. */
#include "party_lab/protocol.h"
#include "party_lab/sim_call.h"
#include <psp2/appmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/audioout.h>
#include <rtc/rtc.h>
#include <stdarg.h>
#include <stdlib.h>
#include <malloc.h>
unsigned int _newlib_heap_size_user=8*1024*1024;
static uint64_t start;
static void record(const char *fmt,va_list a){
 char b[384],line[450];vsnprintf(b,sizeof b,fmt,a);
 int n=snprintf(line,sizeof line,"%llu %s\n",(unsigned long long)((sceKernelGetSystemTimeWide()-start)/1000),b);
 if(n>0&&n<(int)sizeof line){SceUID f=sceIoOpen(BG4_DIR "/log.txt",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0600);if(f>=0){sceIoWrite(f,line,n);sceIoSyncByFd(f,0);sceIoClose(f);}}
}
void console_logf(const char *fmt,...){va_list a;va_start(a,fmt);record(fmt,a);va_end(a);}
void console_dbgf(const char *fmt,...){va_list a;va_start(a,fmt);record(fmt,a);va_end(a);}
void vf_rtc_diag(int stage,int code){console_logf("[rtc] stage=%d rc=%d",stage,code);}
extern void vf_rtc_pthread_boot(void);
extern int vf_rtc_runtime_selftest(void),vf_rtc_preload_checked(void),vf_rtc_cleanup_checked(void);
static int budget(const char *stage){
 SceAppMgrBudgetInfo b={0};b.size=sizeof b;int rc=sceAppMgrGetBudgetInfo(&b);struct mallinfo m=mallinfo();
 console_logf("[budget] %s rc=%d mode=%d total_kib=%u free_kib=%u heap_used=%u heap_free=%u",stage,rc,b.app_mode,b.total_user_rw_mem/1024,b.free_user_rw/1024,(unsigned)m.uordblks,(unsigned)m.fordblks);
 return rc>=0&&b.total_user_rw_mem>0&&b.total_user_rw_mem/1024<=16384;
}
int main(void){
 start=sceKernelGetSystemTimeWide();sceIoMkdir(BG4_DIR,0777);
 sceIoRemove(BG4_DIR "/log.prev.txt");sceIoRename(BG4_DIR "/log.txt",BG4_DIR "/log.prev.txt");
 console_logf("VitaParty Flux L1 build=%s requested=16384KiB heap=8192KiB",VF_BUILD_ID);
 bg4_request r={0};int ok=0,pc=-1,track=-1,rtc_started=0,net=0,ctl=0;void *pool=NULL;
 if(!bg4_read(BG4_REQUEST,&r,sizeof r)||sceIoRemove(BG4_REQUEST)<0||r.magic!=BG4_MAGIC||r.mic<2||r.mic>5||r.guild[0]||r.channel[0]||start<r.issued||start-r.issued>30000000ULL||bg4_stopping()){console_logf("invalid request");goto done;}
 if(!budget("entry")){console_logf("budget not verified or exceeds cap");goto done;}
 if(!bg4_write(BG4_ACTIVE,&start,sizeof start))goto done;
 if(r.mic>=VF_BG_RTC){
  int rc=sceSysmoduleLoadModule(SCE_SYSMODULE_NET);console_logf("[net] module rc=%d",rc);if(rc<0)goto done;
  pool=malloc(1024*1024);if(!pool)goto done;
  SceNetInitParam np={.memory=pool,.size=1024*1024,.flags=0};
  rc=sceNetInit(&np);console_logf("[net] init rc=%d",rc);if(rc<0)goto done;net=1;
  rc=sceNetCtlInit();if(rc<0)goto done;ctl=1;
  vf_rtc_pthread_boot();if(vf_rtc_runtime_selftest()<0)goto done;
  rtc_started=1;if(vf_rtc_preload_checked()<0)goto done;budget("rtc-preload");
  rtcConfiguration cfg={0};cfg.certificateType=RTC_CERTIFICATE_ECDSA;cfg.disableAutoNegotiation=true;cfg.forceMediaTransport=true;cfg.mtu=1200;cfg.bindAddress="0.0.0.0";
  pc=rtcCreatePeerConnection(&cfg);console_logf("[rtc] peer rc=%d",pc);if(pc<0)goto done;
  rtcTrackInit tr={0};tr.direction=RTC_DIRECTION_SENDRECV;tr.codec=RTC_CODEC_OPUS;tr.payloadType=111;tr.ssrc=1;tr.mid="0";tr.name="lab";tr.msid="lab";tr.trackId="audio";
  track=rtcAddTrackEx(pc,&tr);console_logf("[rtc] opus track rc=%d",track);if(track<0)goto done;
  /* Retain real RTC peer/Opus track resources while the local audio workload runs. No SDP or remote transport. */
  budget("rtc-peer");
 }
 if(bg4_stopping())goto done;
 bg4_sim_call(r.mic==BG4_SIM_MIC_MODE||r.mic==VF_BG_RTC_MIC,start+180000000ULL,SCE_AUDIO_OUT_PORT_TYPE_VOICE);
 ok=bg4_exists(BG4_READY);
done:
 if(rtc_started){if(track>=0)rtcDeleteTrack(track);if(pc>=0)rtcDeletePeerConnection(pc);int rc=vf_rtc_cleanup_checked();console_logf("[rtc] cleanup rc=%d",rc);if(rc<0){/* Process exit owns remaining library threads and network resources. */net=ctl=0;pool=NULL;}}
 if(ctl)sceNetCtlTerm();if(net)sceNetTerm();free(pool);
 budget("exit");console_logf("END ready=%d stop=%d",ok,bg4_stopping());
 if(!ok){unsigned char one=1;bg4_write(BG4_FAILED,&one,1);}
 sceIoRemove(BG4_ACTIVE);sceIoRemove(BG4_READY);sceIoRemove(BG4_REQUEST);
 return sceAppMgrDestroyAppByAppId(-2);
}
