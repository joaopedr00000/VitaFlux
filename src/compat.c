/* Local, opt-in export; only known safe diagnostic formats reach storage. */
#include "model/settings.h"
#include "ui/imagecache.h"
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/rng.h>
#include <psp2/rtc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#ifndef VF_APP_VERSION
#define VF_APP_VERSION "dev"
#endif
#ifndef VF_BUILD_ID
#define VF_BUILD_ID "unknown"
#endif
#define LIMIT (512u*1024u)
#ifdef VF_BG_SERVICE
static const char primary[]="ux0:data/VitaFlux-bg-v3/logs";
static const char fallback[]="ux0:data/VitaFlux-bg-v3-diagnostics";
static const char alias[]="ux0:data/VitaFlux-bg-v3/log.txt";
static const char prev[]="ux0:data/VitaFlux-bg-v3/log_prev.txt";
#else
static const char primary[]="ux0:data/VitaFlux/logs";
static const char fallback[]="ux0:data/VitaFlux-diagnostics";
static const char alias[]="ux0:data/VitaFlux/log.txt";
static const char prev[]="ux0:data/VitaFlux/log_prev.txt";
#endif
static SceUID log_mux=-1;
static char active[160],report[160],session[64];
static unsigned written,seq,dropped;
static int health=-1,mirror,op_status,verbose,perf;
static int io_error;
static int lock(void){return log_mux>=0&&sceKernelLockMutex(log_mux,1,NULL)>=0;}
static void unlock(void){sceKernelUnlockMutex(log_mux,1);}
static int write_all(SceUID fd,const char *data,unsigned n){
 while(n){int r=sceIoWrite(fd,data,n);if(r<=0){io_error=r<0?r:(int)0x80010005u;return 0;}data+=r;n-=(unsigned)r;}return 1;
}
static int put(const char *path,const char *data,unsigned n,int flags){
 SceUID fd=sceIoOpen(path,SCE_O_WRONLY|flags,0666);if(fd<0){io_error=fd;return 0;}
 int ok=write_all(fd,data,n);int cl=sceIoClose(fd);if(cl<0){io_error=cl;ok=0;}return ok;
}
static int own_log(const char *n){
 if(strlen(n)!=37||strncmp(n,"session-",8)||n[24]!='-'||strcmp(n+33,".txt"))return 0;
 for(unsigned i=8;i<33;i++){if(i==24)continue;char c=n[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 0;}return 1;
}
/* Only delete our exact diagnostic filename pattern; preserve eight sessions. */
static void prune(const char *dir){
 for(unsigned pass=0;pass<32;pass++){
  SceUID d=sceIoDopen(dir);if(d<0)return;
  SceIoDirent e;char oldest[64]="";unsigned count=0;int r;
  while(1){memset(&e,0,sizeof e);r=sceIoDread(d,&e);if(r<=0)break;
   if(!own_log(e.d_name)||!SCE_S_ISREG(e.d_stat.st_mode))continue;
   count++;if(strcmp(e.d_name,session)&&(!*oldest||strcmp(e.d_name,oldest)<0))snprintf(oldest,sizeof oldest,"%s",e.d_name);
  }
  sceIoDclose(d);if(count<=8||!*oldest||r<0)return;
  char p[160];snprintf(p,sizeof p,"%s/%s",dir,oldest);if(sceIoRemove(p)<0)return;
 }
}
static int make_session(const char *dir){
 SceRtcTick tick={0};sceRtcGetCurrentTick(&tick);
 unsigned rnd=0;if(sceKernelGetRandomNumber(&rnd,sizeof rnd)<0)rnd=(unsigned)sceKernelGetProcessTimeWide();
 SceIoStat ds={0};int dr=sceIoGetstat(dir,&ds);if(dr<0){dr=sceIoMkdir(dir,0777);if(dr<0&&sceIoGetstat(dir,&ds)<0){io_error=dr;return 0;}}
 dr=sceIoGetstat(dir,&ds);if(dr<0||!SCE_S_ISDIR(ds.st_mode)){io_error=dr<0?dr:(int)0x80010014u;return 0;}
 for(unsigned attempt=0;attempt<32;attempt++){
  snprintf(session,sizeof session,"session-%016llx-%08x.txt",(unsigned long long)tick.tick,rnd+attempt);
  snprintf(active,sizeof active,"%s/%s",dir,session);
  char head[256];int n=snprintf(head,sizeof head,"VitaFluxer %s build=%s session=%s\nLocal diagnostics; no credentials or messages.\n",VF_APP_VERSION,VF_BUILD_ID,session);
  if(n<0||n>=(int)sizeof head)break;
  SceIoStat existing={0};int exists=sceIoGetstat(active,&existing);
  if(exists>=0)continue;
  if((unsigned)exists!=0x80010002u){io_error=exists;break;}
  SceUID fd=sceIoOpen(active,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
  if(fd<0){io_error=fd;continue;}
  int ok=write_all(fd,head,(unsigned)n);if(sceIoClose(fd)<0)ok=0;
  if(!ok){sceIoRemove(active);break;}
  written=(unsigned)n;seq=dropped=0;prune(dir);
  snprintf(report,sizeof report,"%s/diagnostics.txt",dir);
  /* Compatibility copy is optional; the unique session is authoritative. */
  mirror=0;if(!strcmp(dir,primary)){
   sceIoRemove(prev);sceIoRename(alias,prev);
   mirror=put(alias,head,(unsigned)n,SCE_O_CREAT|SCE_O_TRUNC);
  }
  __atomic_store_n(&health,mirror||strcmp(dir,primary)?1:2,__ATOMIC_RELEASE);return 1;
 }
 active[0]=report[0]=0;return 0;
}
void vf_log_init(void){
 log_mux=sceKernelCreateMutex("vf_log",0,0,NULL);
 if(log_mux<0){io_error=log_mux;return;}
 sceIoMkdir("ux0:data",0777);sceIoMkdir("ux0:data/VitaFlux",0777);
#ifdef VF_BG_SERVICE
 sceIoMkdir("ux0:data/VitaFlux-bg-v3",0777);
#endif
 if(!make_session(primary)&&!make_session(fallback))__atomic_store_n(&health,-1,__ATOMIC_RELEASE);
}
int vf_log_error(void){return io_error;}
void vf_log_retry(void){if(__atomic_load_n(&health,__ATOMIC_ACQUIRE)>=0)return;if(log_mux<0){vf_log_init();return;}if(lock()){if(health<0){sceIoMkdir("ux0:data",0777);sceIoMkdir("ux0:data/VitaFlux",0777);if(!make_session(primary))make_session(fallback);}unlock();}}
int vf_log_health(void){return __atomic_load_n(&health,__ATOMIC_ACQUIRE);}
const char *vf_log_build(void){return "VitaFluxer " VF_APP_VERSION " / " VF_BUILD_ID;}
const char *vf_log_display(void){
 static char text[192];if(!lock())return "Logger unavailable";
 if(vf_log_health()<0)snprintf(text,sizeof text,"Write failed: %s",*active?active:"no writable log directory");
 else snprintf(text,sizeof text,"%s",active);
 unlock();return text;
}
static void append_locked(const char *line,unsigned n){
 if(vf_log_health()<0||!*active)return;
 if(written+n>LIMIT-128){
  if(make_session(primary)||make_session(fallback)){if(n<LIMIT-128&&put(active,line,n,SCE_O_APPEND)){written+=n;if(mirror&&!put(alias,line,n,SCE_O_APPEND))mirror=0;return;}}
  dropped++;if(dropped==1){const char end[]="[log] session size limit reached; export or start a new log\n";if(put(active,end,sizeof end-1,SCE_O_APPEND)){written+=sizeof end-1;if(mirror&&!put(alias,end,sizeof end-1,SCE_O_APPEND))mirror=0;}}
  __atomic_store_n(&health,3,__ATOMIC_RELEASE);return;
 }
 if(!put(active,line,n,SCE_O_APPEND)){
  if(make_session(fallback)&&put(active,line,n,SCE_O_APPEND)){written+=n;return;}
  __atomic_store_n(&health,-1,__ATOMIC_RELEASE);return;
 }
 written+=n;
 if(mirror&&!put(alias,line,n,SCE_O_APPEND)){mirror=0;__atomic_store_n(&health,2,__ATOMIC_RELEASE);}
}
static void emit(const char *fmt,va_list ap){
 if(vf_log_health()<0)return;
 static const char *const safe[]={
 "[bg] panel opened","[bg] panel status busy=%d mic_test=%d","[bg] chord released","[bg] panel action=0x%08x","[bg] recovery lookup self=0x%08x service=0x%08x","[bg] reservation recovery complete","[bg] foreground blocked by busy marker","[bg] launch blocked by busy marker","[bg] stop requested","[bg] launch requested mic=%d","[bg] launch step=%d rc=0x%08x","[bg] preflight step=%d rc=%d","[bg] thread rc=%d stack=%u budget_rc=%d free=%u","[bg] budget rc=%d total=%u free=%u heap=%u","[bg] state=%u rc=%d","[bg] tick rx=%u mic=%d","[bg] gateway op=%d","[bg] worker result=%d",
 "[p2p] audio latency trim stream=%u packets=%u","[video] VP9 adaptive height=%u mean_us=%u",
 "[rtc] audio receiver capacity reached",
 "[p2p] remote microphone subscription=%d","[p2p] media advertisement refresh=%u",
 "[rtc] audio receiver rebound","[rtc] audio receive stalled; resubscribe",
 "[rtc] media startup timeout pub=%d sub=%d track=%d","[p2p] rejoin attempt=%u",
 "[rtc] speaker reconfig rc=%d len=%d rate=%d","[p2p] waiting for same peer rejoin",
 "[p2p] failure stage=%d rc=%d","[p2p] speaker attempt=%d type=%d rc=%d","[p2p] speaker config type=%d len=%d rate=%d","[p2p] audio workers started","[p2p] exit detail stage=%d overflow=%d workers=%d rx_ready=%d tx_ready=%d media=%d",
 "[icons] raster or atlas unavailable; fallback active",
 "[video] HD window height=%u fps=%u mean_us=%u samples=%u","[video] HD adaptive fps=10 mean_us=%u","[video] HD adaptive fps=24 mean_us=%u","[video] HD adaptive fps=15 mean_us=%u","[video] HD YUV fallback rc=%d","[video] HD YUV stages decode_us=%u scale_us=%u output=%ux%u",
 "[video] HD AVC stage=%d rc=%d bytes=%u","[video] HD AVC ready %ux%u refs=%u","[video] HD AVC setup failed rc=%d","[video] HD local fallback height=%u us=%u",
 "[video] AVC alloc fallback bytes=%u phy_rc=%d cdram_rc=%d","[video] AVC open stage=%d rc=%d bytes=%u","[p2p] video feedback height=%u fps=%u bps=%u remb=%d pli=%d",
 "[p2p] video track=%d codec=%d ready=%d","[p2p] remote video camera=%d share=%d audio=%d",
 "[p2p] local SDP layout=%d bytes=%u","[p2p] remote offer layout=%d","[p2p] remote answer layout=%d","[p2p] remote SDP applied=%d","[p2p] session ended reason=%d state=%d roster=%d","[p2p] signal ignored reason=%d","[p2p] server revoked direct grant","[p2p] gateway call deleted","[p2p] gateway removed own membership",
 "[video] AVC NV12 decode fallback rc=%d","[video] AVC NV12 unsupported output","[video] AVC NV12 stages decode_us=%u copy_us=%u source=%ux%u","[video] AVC NV12 texture fallback","[video] AVC NV12 GPU active %ux%u",
 "[video] AVC stages decode_us=%u scale_us=%u output=%ux%u","[video] AVC adaptive fps=15 total_us=%u","[p2p] SDP retry role=%d attempt=%d","[p2p] gateway signal send rc=%d",
 "[video] AVC inputs=%u no_output=%u opens=%u","[p2p] signal tx type=%d ok=%d","[p2p] role offerer=%d stun_count=%u","[p2p] signal rx type=%d","[p2p] candidate apply rc=%d","[p2p] newer offer generation media=%d","[p2p] ICE generation mismatch newer=%d","[p2p] selected ICE pair present=1","[p2p] negotiation remote_sdp=%d ice_tx=%u ice_rx=%u selected_pair=%d",
 "[p2p] refusal consent=%d unavailable=%d","[p2p] incoming consent choice restored","[video] AVC recovery bad_rtp=%u overflow=%u waiting_key=%u missing_params=%u","[video] camera affinity=%u",
 "[video] VP9 row_mt=%d loop_filter_opt=%d","[video] REMB requested_bps=%u rc=%d",
 "[video] pipeline decoded=%u presented=%u errors=%u replaced=%u","[video] track summary packets=%u access_units=%u drops=%u bad_rtp=%u queue_overflow=%u waiting_key=%u reorder_loss=%u rtx=%u","[video] VP9 recovery bad_rtp=%u overflow=%u waiting_key=%u","[video] reorder loss=%u epoch=%u","[video] async decoder worker started","[video] AVC worker frames=%u us=%u","[video] async guard reject codec=%d bytes=%u epoch=%u","[video] async decoder ready codec=%d %ux%u threads=%u epoch=%u","[video] VP9 SIMD conversion NEON=%d libvpx=%s","[video] async decode error=%d","[video] async decoded=%u mean_us=%u slow=%u source=%ux%u epoch=%u","[video] large VP9 source %ux%u; requesting 144p5","[video] async NV12 active %ux%u","[video] async NV12 allocation failed; RGBA fallback","[video] first picture presented codec=%d %ux%u nv12=%d epoch=%u","[video] NV12 preference=%d","[video] manual quality=%u fps=%u","[p2p] requested=%d outgoing=%d","[p2p] rejected reason=%d","[p2p] peer consent confirmed","[p2p] worker result=%d","[p2p] grant requested=%d granted=%d ice=%d","[p2p] grant rejected reason=%d","[p2p] join requested=%d","[p2p] DTLS/SRTP audio ready","[p2p] state=%d tx=%u rx=%u capture=%u want=%d","[p2p] result=%d cleanup=%d tx=%u rx=%u",
 "[rtc] participant own=%d state=%d tracks=%d audio=%d video=%d unmuted=%d subscribe=%d","[rtc] SDP media target=%d audio=%d application=%d video=%d","[rtc] remote SDP apply target=%d rc=%d","[rtc] server leave reason=%d action=%d retry=%d","[rtc] temporary disconnect","[rtc] connection recovered","[video] remote track H264=%u VP8=%u VP9=%u sid=%d rtcp=%d callback=%d","[video] binding track=%d H264=%d VP8=%d VP9=%d","[video] requested height=%u fps=%u","[video] software decoder codec=%d ready %ux%u","[video] software decode error codec=%d","[video] VP9 decode frames=%u mean_us=%u slow=%u","[cap] cpu3 available=%d","[cap] VP9 CPU3 worker=%d","[video] negotiated codec=%u pt=%d","[video] advertised remote tracks=%u","[video] remote track H264=%u VP8=%u sid=%d rtcp=%d callback=%d","[video] selected track bound=%d keyframe rc=%d","[video] binding track=%d H264=%d VP8=%d","[video] RTP packets=%u pt=%u codec=%d","[video] viewer end frames=%u drops=%u errors=%u packets=%u access_units=%u","[video] requested height=%u fps=30","[video] VP8 decoder ready %ux%u","[video] VP8 decode error","[video] waiting for AVC parameter sets","[video] unsupported codec VP8","[video] unsupported codec VP9","[video] unsupported codec H265","[video] unsupported codec AV1","[video] thumbnail HTTP=%ld bytes=%d","[video] selected track unavailable or allocation failed","[video] grid decode error codec=%d","[video] gateway viewer intent=%d","[gateway] receive failed rc=%d","[gateway] heartbeat ack ms=%u","[gateway] heartbeat timeout ms=%u","[gateway] heartbeat send failed","[gateway] server reconnect op=%d","[gateway] drain delayed ms=%u","[gateway] drain failed rc=%d","[voice] outgoing invite answered","[voice] incoming ignored locally",
 "[rtc] cleanup timeout; restart required","[rtc] cleanup unconfirmed; restart required","[rtc] quarantined; restart required","[rtc] pthread init=%d","[rtc] signaling thread rc=%d","[rtc] runtime selftest=%d","[rtc] internal stage=%d code=%d","[rtc] inbound track opus=%d pt=%d","[rtc] audio controls mute=%d deaf=%d ptt=%d mic=%d","[rtc] participant state=%d tracks=%d audio=%d unmuted=%d","[rtc] participant own=%d state=%d tracks=%d audio=%d unmuted=%d subscribe=%d","[rtc] subscribe audio tracks=%u sent=%d","[rtc] SDP media target=%d audio=%d application=%d","[rtc] subscription event field=%u code=%d","[rtc] microphone capture rc=%d","[rtc] audio capture=%u inbound=%u rejected=%u","[rtc] first RTP size=%d version=%d pt=%d opus=%d red=%d","[rtc] negotiated audio opus=%d red=%d","[rtc] rejects header=%u type=%u red=%u size=%u opus=%u decode=%u red_ok=%u","[voice] roster gateway=%u livekit=%u","[rtc] mute control value=%d ready=%d","[rtc] ice target=%d state=%d","[rtc] gathering target=%d state=%d","[rtc] local candidate target=%d sent=%d","[rtc] local description target=%d candidates=%d sent=%d","[rtc] remote SDP target=%d candidates=%d","[rtc] remote candidate target=%d present=%d rc=%d","[rtc] join parsed participant=%d ice=%d parse=%d","[rtc] preload rc=%d","[rtc] peer create begin target=%d","[rtc] peer create target=%d rc=%d","[rtc] signaling entered","[rtc] ws receive failed rc=%d","[rtc] ws first signal bytes=%d binary=%d","[rtc] signal field=%u bytes=%u","[rtc] exit before cleanup result=%d started=%d","[rtc] cleanup rc=%d","[rtc] pthread create rc=%d stack=%u","[rtc] peer=%d state=%d","[rtc] audio track received","[video] remote track pt=%d","[video] subscribed tracks=%u","[video] unsubscribed selected track","[video] requested height=%d fps=30","[video] publisher acknowledged","[video] publish failed rc=%d","[video] camera device=%d rc=%d","[video] encode rc=%d","[video] camera end frames=%u","[video] decoder init failed","[video] unsupported source SPS","[video] source width=%u height=%u","[video] decode rc=%d","[video] AVC recovery requested IDR","[video] VP8 rejected dimensions=%ux%u count=%u","[video] viewer end frames=%u drops=%u errors=%u","[rtc] speaker open=%d","[rtc] adaptive DSP ready=%d","[rtc] DSP frames echo=%u noise=%u max_us=%u","[video] elapsed_ms=%u temporal_filtered_packets=%u","[video] VP9 dedicated CPU3=%d","[video] SDP H264 preference sections=%d","[rtc] playout stream=%u packets=%u late=%u full=%u plc=%u refill=%u","[rtc] mic open=%d","[rtc] join ice_servers=%d","[rtc] publisher track acknowledged","[rtc] remote description target=%d","[rtc] secure media ready","[rtc] packets tx=%u rx=%u","[rtc] transport result=%d tx=%u rx=%u","[voice] flags mute=%d deaf=%d","[voice] ring already ended",
 "[update] version/recovery preflight refused","[update] release signature rejected","[update] SHA256 mismatch","[log] new session requested","[voice] reconnect queued attempt=%u","[perf] fps10=%u ram=%d vram=%d battery=%d signal=%d","[voice] start request outgoing=%d","[voice] start rejected reason=%d","[voice] start queued","[voice] switch queued outgoing=%d","[voice] switch starting outgoing=%d","[voice] switch blocked by cleanup","[voice] leave requested","[voice] gateway reset",
 "[https] resolving host","[https] DNS failed","[https] connect failed","[https] socket failed","[https] credential host rejected",
 "[https] handshake rc=-0x%04x","[https] HTTP %ld bytes=%d complete=%d","[tls] CA unavailable; refusing connection",
 "[tls] certificate verification failed","[tls] verify flags=0x%08x","[tls] handshake OK","[tls] PSA init failed",
 "[api] request started auth=%d","[api] transport=%d HTTP=%ld bytes=%d","[net] Wi-Fi not connected","[net] init=%d",
 "[discovery] api.fluxer.app","[discovery] invalid document or endpoint","[discovery] validated endpoints","[ui] startup","[touch] long press opened ms=%u","[touch] release hold ms=%u opened=%d","[touch] hold cancelled by drag ms=%u","[touch] message context opened","[touch] hold dispatch result=%d","[touch] home sampling start rc=%d","[touch] first sample contacts=%u","[touch] sample rc=%d","[touch] samples=%u contact=%u fresh=%u","[touch] contact begin","[saved] list HTTP=%d rows=%d","[saved] list HTTP=%d rows=-1","[saved] raw rows=%d","[saved] change save=1 HTTP=%d","[touch] contact end ms=%u opened=%d","[touch] contact cancelled multi_or_changed","[touch] contact became drag ms=%u","[ui] exit","[auth] retry HTTP=%ld","[sync] new messages=%d","[sync] session rejected","[gateway] ready","[voice] gateway refusal class=%d","[voice] livekit signal result=%d","[voice] incoming ring","[voice] membership confirmed","[voice] grant p2p=%d encrypted=%d","[voice] grant endpoint rejected or worker failed","[voice] lab timeout","[voice] decline HTTP=%d","[voice] ring HTTP=%d","[voice] join command","[voice] leave command rc=%d","[voice] stop ring HTTP=%d","[gateway] closed code=%d","[ws] upgrade HTTP %d","[audio-player] PCM config len=%d rate=%d mode=%d","[audio-player] WAV rate=%u channels=%u frames=%u","[audio-player] PCM frames=%u elapsed_ms=%u effective_hz=%u","[record] PCM samples=%d blocks=%u elapsed_ms=%u effective_hz=%u peak=%u clipped=%u","[record] requested","[record] cancelled or capture failed","[record] captured bytes=%d","[record] mic port=%d","[record] input error=%d","[record] attachment upload HTTP=%d","[media] request blocked","[media] file upload HTTP=%ld transport=%d","[upload] invalid arguments","[upload] allocation failed bytes=%u","[upload] file read failed rc=%d offset=%d","[upload] begin source=%d bytes=%d","[upload] api error code=%d","[upload] invalid path","[upload] invalid channel","[upload] path rejected class=%d length=%u","[upload] path accepted class=%d","[upload] seek failed","[upload] file ready bytes=%d","[photo] apputil init rc=%d","[photo] mount rc=%d","[picker] directory open rc=%d","[picker] mode=%d files=%d scanned=%d","[picker] send selected=%d count=%d busy=%d","[picker] action=%d","[upload] stat failed rc=%d","[upload] not regular file","[upload] size limit exceeded","[upload] open failed rc=%d","[upload] TLS write incomplete sent=%d total=%d","[photo] picker cancelled or failed","[photo] init 0x%08X","[photo] result 0x%08X n=%u","[cam] work alloc 0x%08X","[cam] out alloc 0x%08X","[cam] init 0x%08X","[media] mapped image=%d video=%d audio=%d file=%d","[media] upload HTTP=%ld transport=%d","[mic-test] ports mic=%d out=%d","[mic-test] input failed=%d","[audio-test] port=%d","[audio-test] output failed=%d","[img] decode result=%d bytes=%d","[audio-player] download rc=%d HTTP=%ld bytes=%d","[audio-player] unsupported container bytes=%d","[audio-player] MAIN open failed 0x%08x; trying BGM","[audio-player] BGM open failed 0x%08x","[audio-player] output failed 0x%08x","[audio-player] stopped state=%d pos_ms=%d","[img] fetch failed http=%ld","[vid] fetch fail rc=%d http=%ld","[vid] demux fail","[vid] playback started","[vid] audio: none (has=%d nsamp=%d asc=%d)","[vid] audio: AUDIOCODEC module load fail","[vid] audio: initLibrary fail 0x%08X","[vid] DMA rejected rc=%d; CPU fallback","[vid] initLibrary fail 0x%08X (%dx%d aligned)","[vid] queryMemSize fail","[vid] frameBuf alloc fail","[vid] createDecoder fail","[vid] outBuf alloc fail","[vid] scratch/tex alloc fail","[vid] screen=960x544 target_hz=60 output_bpp=%d source=%dx%d","[vid] composition offsets=%d/%d","[vid] perf dec=%d present=%d skip=%d err=%d dma=%d avg_decode_us=%llu avg_copy_us=%llu avg_wait_us=%llu avg_draw_us=%llu late_ms=%llu","[vid] summary dec=%d present=%d skip=%d err=%d dma=%d avg_copy_us=%llu avg_wait_us=%llu late_ms=%llu","[vid] native=960x544 max_present_hz=60 bpp=%d cap_skip=%d","[vid] display gaps 0=%u 1=%u 2=%u 3=%u 4=%u 5=%u 6=%u 7plus=%u missed=%d outputs=%d inputs=%d","[vid] audio port failed rc=%d","[vid] audio output ended frames=%d","[vid] unsupported dimensions or stream","[vid] %dx%d samples=%d timescale=%u bytes=%d","[vid] audio thread start failed","[vid] audio %dch %dHz frames=%d","[vid] duration_ms=%lld nominal_fps_x100=%lld","[vid] perf dec=%d present=%d skip=%d err=%d avg_decode_us=%llu avg_upload_us=%llu avg_draw_us=%llu max_decode_us=%llu late_ms=%llu","[vid] summary dec=%d present=%d skip=%d err=%d late_ms=%llu","[vid] finished result=%d","[media] open kind=%d refresh=%d","[attachment] metadata HTTP=%ld","[attachment] history lookup HTTP=%ld","[download] saved bytes=%d","[download] response HTTP=%ld expected=%d length=%ld chunked=%d encoding_ok=%d","[download] transfer received=%d expected=%d rc=%d","[download] failed rc=%d http=%ld sync=%d","[download] signed URL refresh retry HTTP=%ld","[media] image cache started","[media] image cache account ready",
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

 if(!lock())return;
 char row[384];int n=snprintf(row,sizeof row,"%08u %llu %s\n",++seq,sceKernelGetProcessTimeWide()/1000ull,line);
 if(n>0&&n<(int)sizeof row)append_locked(row,(unsigned)n);
 unlock();
}
void console_logf(const char *fmt,...){va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);}
void console_dbgf(const char *fmt,...){va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);}
int console_verbose(void){return __atomic_load_n(&verbose,__ATOMIC_RELAXED);}
void console_set_verbose(int on){__atomic_store_n(&verbose,!!on,__ATOMIC_RELAXED);}
int console_perf_logging(void){return __atomic_load_n(&perf,__ATOMIC_RELAXED);}
void console_set_perf_logging(int on){__atomic_store_n(&perf,!!on,__ATOMIC_RELAXED);}
int console_request_status(void){return __atomic_load_n(&op_status,__ATOMIC_ACQUIRE);}
int console_request_export(void){
 if(!lock())return 0;
 int ok=0;char tmp[180];snprintf(tmp,sizeof tmp,"%s.tmp",report);
 if(*active&&*report){
  SceUID in=sceIoOpen(active,SCE_O_RDONLY,0);
  if(in>=0){
   SceUID out=sceIoOpen(tmp,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
   if(out>=0){char b[4096];int n;ok=1;while((n=sceIoRead(in,b,sizeof b))>0)if(!write_all(out,b,(unsigned)n)){ok=0;break;}if(n<0)ok=0;if(sceIoClose(out)<0)ok=0;}
   sceIoClose(in);
   if(ok){sceIoRemove(report);ok=sceIoRename(tmp,report)>=0;}if(!ok)sceIoRemove(tmp);
  }
 }
 __atomic_store_n(&op_status,ok?2:-1,__ATOMIC_RELEASE);unlock();return ok;
}
int console_request_clear(void){
 if(!lock())return 0;
 int ok=make_session(primary)||make_session(fallback);
 if(!ok)__atomic_store_n(&health,-1,__ATOMIC_RELEASE);
 __atomic_store_n(&op_status,ok?2:-1,__ATOMIC_RELEASE);unlock();
 if(ok)console_logf("[log] new session requested");return ok;
}
const char *vf_log_report(void){static char text[160];if(!lock())return "";snprintf(text,sizeof text,"%s",report);unlock();return text;}

int vf_log_tail(char *out,unsigned cap){
 if(!out||cap<2||!lock())return 0;out[0]=0;
 SceUID fd=sceIoOpen(active,SCE_O_RDONLY,0);int n=0;
 if(fd>=0){SceOff size=sceIoLseek(fd,0,SCE_SEEK_END);if(size>=0&&sceIoLseek(fd,size>cap-1?size-cap+1:0,SCE_SEEK_SET)>=0){n=sceIoRead(fd,out,cap-1);if(n<0)n=0;out[n]=0;}sceIoClose(fd);}
 unlock();return n;
}
