/* Explicit, standalone test launcher; no production credentials. */
#include "party_lab/protocol.h"
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/sysmodule.h>
#include <psp2/bgapputil.h>
#include <psp2/kernel/processmgr.h>
static void stop(void){unsigned char one=1;bg4_write(BG4_STOP,&one,1);}
static void event(int rc){char b[100];int n=snprintf(b,sizeof b,"start rc=%08x\n",(unsigned)rc);if(n>0&&n<(int)sizeof b)bg4_write(BG4_LAUNCH_LOG,b,n);}
int main(void){
 sceIoMkdir("ux0:data",0777);sceIoMkdir(BG4_DIR,0777);
 vita2d_init();vita2d_pgf *font=vita2d_load_default_pgf();if(!font){vita2d_fini();return 1;}
 const char *status="Choose a mode. Close Discord / VitaFlux first.";
 unsigned prev=0;int armed=0;uint64_t wait=0;
 for(;;){
  SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);unsigned press=p.buttons&~prev;prev=p.buttons;if(!armed){if(!p.buttons)armed=1;press=0;}
  if(wait){if(bg4_exists(BG4_FAILED)){wait=0;status="Service failed. Send log.txt.";}else if(bg4_exists(BG4_READY)){wait=0;status="Ready. Press PS, then open a game.";}else if(sceKernelGetSystemTimeWide()>=wait){wait=0;stop();status="Timeout. Send log.txt and launcher.txt.";}}
  if(press&SCE_CTRL_CIRCLE){stop();break;}
  if(press&SCE_CTRL_SQUARE){stop();wait=0;status="Stop requested. Wait for END.";}
  if(!wait&&(press&(SCE_CTRL_START|SCE_CTRL_SELECT|SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE))){
   uint64_t now=sceKernelGetSystemTimeWide(),last=0;
   if(bg4_exists(BG4_REQUEST)||(bg4_read(BG4_ACTIVE,&last,sizeof last)&&now>=last&&now-last<15000000ULL))status="Already active. Stop first.";
   else{
    bg4_request r={0};r.magic=BG4_MAGIC;r.issued=now;r.mic=(press&SCE_CTRL_START)?BG4_SIM_MODE:(press&SCE_CTRL_SELECT)?BG4_SIM_MIC_MODE:(press&SCE_CTRL_CROSS)?VF_BG_RTC:VF_BG_RTC_MIC;
    sceIoRemove(BG4_STOP);sceIoRemove(BG4_ACTIVE);sceIoRemove(BG4_READY);sceIoRemove(BG4_FAILED);sceIoRemove(BG4_DIR "/request.tmp");
    if(!bg4_write(BG4_DIR "/request.tmp",&r,sizeof r)||sceIoRename(BG4_DIR "/request.tmp",BG4_REQUEST)<0)status="Request failed.";
    else{int rc=sceSysmoduleLoadModule(SCE_SYSMODULE_BG_APP_UTIL);if(rc>=0)rc=sceBgAppUtilStartBgApp(0);event(rc);
     if(rc<0){sceIoRemove(BG4_REQUEST);status="Launch failed. Send launcher.txt.";}else{wait=now+30000000ULL;status="Starting service...";}}
   }
  }
  vita2d_start_drawing();vita2d_clear_screen();
  vita2d_pgf_draw_text(font,30,55,0xffffffff,1.2f,"VitaParty - Fluxer Voice Lab 1");
  vita2d_pgf_draw_text(font,30,115,0xffffffff,0.95f,"START: Opus playback | SELECT: playback + local mic test");
  vita2d_pgf_draw_text(font,30,165,0xffffffff,0.95f,"X: WebRTC resources + playback | Triangle: same + mic test");
  vita2d_pgf_draw_text(font,30,215,0xffffffff,0.95f,"No remote call, account, saved voice or external server.");
  vita2d_pgf_draw_text(font,30,265,0xffffffff,0.95f,"Square: stop | Circle: stop and exit | Max 3 min");
  vita2d_pgf_draw_text(font,30,320,0xffffffff,0.9f,status);
  vita2d_pgf_draw_text(font,30,380,0xffffffff,0.85f,BG4_DIR);
  vita2d_end_drawing();vita2d_swap_buffers();sceKernelDelayThread(16000);
 }
 vita2d_free_pgf(font);vita2d_fini();sceKernelExitProcess(0);return 0;
}
