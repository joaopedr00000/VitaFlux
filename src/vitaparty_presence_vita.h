/* Shared VitaParty ABI: ThePurpleChat 5e1b9c5f9b3c8930fd3f53f0b113b1c773a47705.
 * Only anonymous foreground memory telemetry. No token or channel ID. */
#pragma once
#include "vitaparty_presence.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
static inline int vf_party_presence_publish(unsigned state){
 if(!state){sceIoRemove(VP_FLUX_TEMP);sceIoRemove(VP_FLUX_PRESENCE);return 1;}
 sceIoMkdir("ux0:data",0777);sceIoMkdir(VP_DIR,0777);
 SceKernelFreeMemorySizeInfo m={0};m.size=sizeof m;
 int rc=sceKernelGetFreeMemorySize(&m);
 vp_presence p={.time=sceKernelGetSystemTimeWide(),.magic=VP_MAGIC,.state=state,.rc=rc,.user=rc>=0?m.size_user:-1,.cdram=rc>=0?m.size_cdram:-1,.phycont=rc>=0?m.size_phycont:-1};
 SceUID fd=sceIoOpen(VP_FLUX_TEMP,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0600);
 if(fd<0)return 0;
 int n=sceIoWrite(fd,&p,sizeof p),close_rc=sceIoClose(fd);
 if(n!=sizeof p||close_rc<0){sceIoRemove(VP_FLUX_TEMP);return 0;}
 /* A same-directory rename publishes only a complete snapshot. On file
  * systems which reject overwrite, a brief missing marker is safe. */
 if(sceIoRename(VP_FLUX_TEMP,VP_FLUX_PRESENCE)<0){
  sceIoRemove(VP_FLUX_PRESENCE);
  if(sceIoRename(VP_FLUX_TEMP,VP_FLUX_PRESENCE)<0){sceIoRemove(VP_FLUX_TEMP);return 0;}
 }
 return 1;
}
