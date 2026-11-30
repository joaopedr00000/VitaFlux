/* Local diagnostics; only explicitly allowlisted formats are recorded. */
#include "model/settings.h"
#include "ui/imagecache.h"
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char path[]="ux0:data/VitaFlux/log.txt";
static const char prev[]="ux0:data/VitaFlux/log_prev.txt";
static int ready;
static unsigned written;
void vf_log_init(void){
 sceIoMkdir("ux0:data/VitaFlux",0777);
 SceIoStat st;
 if(sceIoGetstat(path,&st)>=0){sceIoRemove(prev);sceIoRename(path,prev);}
 FILE *f=fopen(path,"w");if(f){fputs("VitaFlux 01.13 Voice Lab 2 diagnostics (no credentials or messages)\n",f);fclose(f);ready=1;}
}
static void emit(const char *fmt,va_list ap){
 if(!ready||written>=262144)return;
 static const char *const safe[]={
 "[voice-codec] Opus selftest=%d","[voice-lab] result=%d (1=livekit join+offer+leave,2=cancel,3=timeout,4=disconnect,5=invalid grant,6=livekit failure)","[voice-lab] requested (muted, deafened, no ringing)","[voice-lab] grant received secure_livekit=%d key_present=%d p2p=%d","[voice-lab] join sent","[voice-lab] targeted leave sent","[livekit] JoinResponse received","[livekit] subscriber offer received","[livekit] signaling result=%d join=%d offer=%d (no media)",
 "[https] resolving host","[https] DNS failed","[https] connect failed","[https] socket failed","[https] credential host rejected",
 "[https] handshake rc=-0x%04x","[https] HTTP %ld bytes=%d complete=%d","[tls] CA unavailable; refusing connection",
 "[tls] certificate verification failed","[tls] verify flags=0x%08x","[tls] handshake OK","[tls] PSA init failed",
 "[api] request started auth=%d","[api] transport=%d HTTP=%ld bytes=%d","[net] Wi-Fi not connected","[net] init=%d",
 "[discovery] api.fluxer.app","[discovery] invalid document or endpoint","[discovery] validated endpoints","[ui] startup","[ui] exit","[auth] retry HTTP=%ld","[sync] new messages=%d","[sync] session rejected","[gateway] ready","[gateway] closed code=%d","[ws] upgrade HTTP %d","[audio-player] PCM config len=%d rate=%d mode=%d","[audio-player] WAV rate=%u channels=%u frames=%u","[audio-player] PCM frames=%u elapsed_ms=%u effective_hz=%u","[record] PCM samples=%d blocks=%u elapsed_ms=%u effective_hz=%u peak=%u clipped=%u","[record] requested","[record] cancelled or capture failed","[record] captured bytes=%d","[record] mic port=%d","[record] input error=%d","[record] attachment upload HTTP=%d","[media] request blocked","[media] file upload HTTP=%ld transport=%d","[upload] invalid arguments","[upload] allocation failed bytes=%u","[upload] file read failed rc=%d offset=%d","[upload] begin source=%d bytes=%d","[upload] api error code=%d","[upload] invalid path","[upload] invalid channel","[upload] path rejected class=%d length=%u","[upload] path accepted class=%d","[upload] seek failed","[upload] file ready bytes=%d","[photo] apputil init rc=%d","[photo] mount rc=%d","[picker] directory open rc=%d","[picker] mode=%d files=%d scanned=%d","[picker] send selected=%d count=%d busy=%d","[picker] action=%d","[upload] stat failed rc=%d","[upload] not regular file","[upload] size limit exceeded","[upload] open failed rc=%d","[upload] TLS write incomplete sent=%d total=%d","[photo] picker cancelled or failed","[photo] init 0x%08X","[photo] result 0x%08X n=%u","[cam] work alloc 0x%08X","[cam] out alloc 0x%08X","[cam] init 0x%08X","[media] mapped image=%d video=%d audio=%d file=%d","[media] upload HTTP=%ld transport=%d","[mic-test] ports mic=%d out=%d","[mic-test] input failed=%d","[audio-test] port=%d","[audio-test] output failed=%d","[img] decode result=%d bytes=%d","[audio-player] download rc=%d HTTP=%ld bytes=%d","[audio-player] unsupported container bytes=%d","[audio-player] MAIN open failed 0x%08x; trying BGM","[audio-player] BGM open failed 0x%08x","[audio-player] output failed 0x%08x","[audio-player] stopped state=%d pos_ms=%d","[img] fetch failed http=%ld","[vid] fetch fail rc=%d http=%ld","[vid] demux fail","[media] image cache started","[media] image cache account ready",
 "[vault] restoring session","[vault] session accepted","[vault] session rejected HTTP 401","[vault] restore deferred HTTP=%ld","[vault] save result=%d","[vault] open result=%d","[vault] explicit logout","[vault] storage open failed 0x%08x","[vault] session removal failed",
 "[gpu] init failed","[gpu] pool=16 MiB MSAA=2x","[gpu] browser ready=%d","[gpu] frame=%u begin","[gpu] frame=%u drawn","[gpu] frame=%u swapped",
 "[port] bootstrap finished","[port] history begin older=%d","[port] history HTTP=%d","[port] history loaded=%d"
 };
 int allow=0;for(unsigned i=0;i<sizeof safe/sizeof safe[0];i++)if(!strcmp(fmt,safe[i])){allow=1;break;}
 char line[256];
 if(!strcmp(fmt,"[tls] CA bundle parsed once: %s"))snprintf(line,sizeof line,"[tls] CA bundle loaded");
 else if(!strcmp(fmt,"[tls] CA bundle FAILED to load (%s); TLS connections will be refused"))snprintf(line,sizeof line,"[tls] CA bundle load failed");
 else if(allow)vsnprintf(line,sizeof line,fmt,ap);
 else return;
 FILE *f=fopen(path,"a");if(f){int n=fprintf(f,"%llu %s\n",sceKernelGetProcessTimeWide()/1000ull,line);if(n>0)written+=(unsigned)n;fclose(f);}
}
void console_logf(const char *fmt,...){va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);}
void console_dbgf(const char *fmt,...){va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);}
