/*
 * VitaFluxerBackgroundVoice - adapted from BackgroundVoice by rodi
 * (rodingley/ThePurpleChat, commit 31f8dc2, MIT).
 * Runs in SceShell, no hooks. The plugin handles IPC only, never credentials.
 */
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>
#include "background_lease.h"

#define LOG "ur0:data/VitaFluxerBackgroundVoice.txt"
#define NOT_FOUND 0x80802012u
#define ENOENT_VITA 0x80010002u
static volatile int running=1;
static SceUID worker=-1;
static vf_bg_request keep;
static vf_bg_state state;

static void say(const char *msg,int code){
 char line[160];
 int n=sceClibSnprintf(line,sizeof line,"%u %s 0x%08X\n",(unsigned)(sceKernelGetSystemTimeWide()/1000000ULL),msg,(unsigned)code);
 if(n<=0||n>=(int)sizeof line)return;
 SceUID fd=sceIoOpen(LOG,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
 if(fd>=0){sceIoWrite(fd,line,n);sceIoClose(fd);}
}
static int exists(const char *path){SceIoStat st;return sceIoGetstat(path,&st)>=0;}
static int stopped(void){SceIoStat st;return (unsigned)sceIoGetstat(VF_BG_STOP,&st)!=ENOENT_VITA;}
static int exact(const char *path,void *buf,SceSize size){
 SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);
 if(fd<0)return 0;
 int n=sceIoRead(fd,buf,size);char tail;int more=sceIoRead(fd,&tail,1);
 sceIoClose(fd);return n==(int)size&&more==0;
}
/* Require confirmed absence, not merely an old heartbeat. A suspended or
 * otherwise unresponsive but still resident process must never be duplicated. */
static int service_absent(void){
 SceUID id=-1;int rc=sceAppMgrGetIdByName(&id,VF_BG_SERVICE_TITLE);
 return (unsigned)rc==NOT_FOUND;
}
static int publish_request(void){
 SceUID fd=sceIoOpen(VF_BG_RESTART_TMP,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
 if(fd<0)return fd;
 int n=sceIoWrite(fd,&keep,sizeof keep),rc=sceIoSyncByFd(fd,0),cl=sceIoClose(fd);
 if((unsigned)rc==0x80010016u&&cl>=0)rc=sceIoSync("ux0:",0);
 if(n!=(int)sizeof keep||rc<0||cl<0){sceIoRemove(VF_BG_RESTART_TMP);return -1;}
 if(stopped()||!exists(VF_BG_KEEP)){sceIoRemove(VF_BG_RESTART_TMP);return -1;}
 /* Only the watchdog can write here while a connected lease is reserved. */
 sceIoRemove(VF_BG_REQ);
 rc=sceIoRename(VF_BG_RESTART_TMP,VF_BG_REQ);
 if(rc<0)sceIoRemove(VF_BG_RESTART_TMP);
 return rc;
}
static int start_service(void){
 static int (*launch)(const char*,const char*,SceSize,const char*,int,const void*);
 if(!launch){
  uintptr_t fn=0;
  int rc=taiGetModuleExportFunc("SceDriverUser",0xA6605D6Fu,0xCECFC7CBu,&fn);
  if(rc<0||!fn)return rc<0?rc:-1;
  launch=(void*)fn;
 }
 uint32_t opt[0x80/4];sceClibMemset(opt,0,sizeof opt);opt[0]=sizeof opt;
 return launch("ux0:app/" VF_BG_MAIN_TITLE "/eboot2.bin",VF_BG_SERVICE_TITLE,VF_BG_MEMORY_KIB*1024u,NULL,1,opt);
}
static int keeper(SceSize argc,void *arg){
 (void)argc;(void)arg;
 /* Wait for ux0 to mount. Never recover an intention left from another boot.
  * A call started during these 20 seconds may run but will not be restored. */
 for(int i=0;i<10&&running;i++)sceKernelDelayThread(2000000);
 if(!running)return 0;
 sceIoMkdir("ur0:data",0777);sceIoRemove(LOG);
 int old=sceIoRemove(VF_BG_KEEP);
 if(old<0&&(unsigned)old!=ENOENT_VITA){say("disabled: could not discard previous intent",old);return 0;}
 say("keeper ready",0);
 uint64_t lease=0,next=0;unsigned tries=0;
 unsigned char nonce[16];sceClibMemset(nonce,0,sizeof nonce);
 while(running){
  sceKernelDelayThread(2000000);if(!running)break;
  uint64_t now=sceKernelGetSystemTimeWide(),busy=0;
  if(stopped()||!exact(VF_BG_KEEP,&keep,sizeof keep)||!exact(VF_BG_BUSY,&busy,sizeof busy)||!vf_bg_lease_live(keep.issued,now)||busy!=keep.issued||keep.magic!=VF_BG_MAGIC){
   lease=next=0;tries=0;continue;
  }
  if(lease!=keep.issued||!vf_bg_same(nonce,keep.nonce,sizeof nonce)){
   lease=keep.issued;next=0;tries=0;sceClibMemcpy(nonce,keep.nonce,sizeof nonce);
   say("keeping authenticated-call intent",0);
  }
  if(!exact(VF_BG_STATE,&state,sizeof state)||!vf_bg_same(state.nonce,keep.nonce,sizeof nonce))continue;
  if(state.stage==3&&now>=state.tick&&now-state.tick<VF_BG_GONE_US){
   if(next)say("secure media alive again",0);
   next=0;tries=0;continue;
  }
  if(!vf_bg_resume_allowed(&keep,&state,busy,now)||!service_absent())continue;
  if(!next){next=now+VF_BG_RETRY_US;say("service absent; waiting for game memory allocation",0);continue;}
  if(now<next||tries>=VF_BG_TRIES)continue;
  /* Re-read lease and stop state immediately before publication and launch. */
  vf_bg_request check;uint64_t current=0;
  if(stopped()||!exact(VF_BG_KEEP,&check,sizeof check)||!vf_bg_same(&keep,&check,sizeof keep)||!exact(VF_BG_BUSY,&current,sizeof current)||current!=busy)continue;
  if(!exact(VF_BG_STATE,&state,sizeof state)||!vf_bg_resume_allowed(&keep,&state,busy,sceKernelGetSystemTimeWide())||!service_absent())continue;
  tries++;int rc=publish_request();
  if(rc>=0&&!stopped()&&exists(VF_BG_KEEP)&&service_absent())rc=start_service();
  say("restart result",rc);next=sceKernelGetSystemTimeWide()+VF_BG_RETRY_US;
  if(tries==VF_BG_TRIES)say("retry limit reached",tries);
 }
 return 0;
}
int module_start(SceSize argc,const void *args){
 (void)argc;(void)args;running=1;
 worker=sceKernelCreateThread("VitaFluxerVoiceKeeper",keeper,0x10000100+20,0x3000,0,0,NULL);
 if(worker<0)return SCE_KERNEL_START_NO_RESIDENT;
 if(sceKernelStartThread(worker,0,NULL)<0){sceKernelDeleteThread(worker);worker=-1;return SCE_KERNEL_START_NO_RESIDENT;}
 return SCE_KERNEL_START_SUCCESS;
}
int _start(SceSize argc,const void *args) __attribute__((weak,alias("module_start")));
int module_stop(SceSize argc,const void *args){
 (void)argc;(void)args;running=0;
 if(worker>=0){sceKernelWaitThreadEnd(worker,NULL,NULL);sceKernelDeleteThread(worker);worker=-1;}
 return SCE_KERNEL_STOP_SUCCESS;
}
