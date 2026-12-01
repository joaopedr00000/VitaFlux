#include "native_video.h"
#include "native_voice.h"
#include "video_rtp.h"
#include "video_360.h"
#include "rtc_signal.h"
#include "console.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "model/settings.h"
#include <rtc/rtc.h>
#include <vita2d.h>
#include <psp2/camera.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/display.h>
#include <psp2/videodec.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define MINIH264_IMPLEMENTATION
#define H264E_SVC_API 0
#define H264E_MAX_THREADS 0
#include "minih264e.h"
#define L(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define S(p,v) __atomic_store_n((p),(v),__ATOMIC_RELEASE)
static int watching,wanted,active,device,session,cam_stop,cam_track=-1;
static unsigned choice,available,epoch,rx_frames,rx_drops,tx_frames;
static SceUID mux=-1,cam_thread=-1;
static int rx_track=-1,rx_pt=-1;
static vf_h264_au assembler;
static unsigned char pending[VF_AU_MAX];
static size_t pending_n;
static int lock_video(void){return mux>=0&&sceKernelLockMutex(mux,1,NULL)>=0;}
static void unlock_video(void){sceKernelUnlockMutex(mux,1);}
int vf_video_watching(void){return L(&watching);}
unsigned vf_video_choice(void){return L(&choice);}
void vf_video_count(unsigned n){S(&available,n);}
int vf_video_camera_wanted(void){return L(&wanted);}
int vf_video_camera_active(void){return L(&active);}
void vf_video_track(int tr,int pt){
 if(!lock_video())return;
 if(tr!=rx_track||pt!=rx_pt){rx_track=tr;rx_pt=pt;pending_n=0;vf_au_reset(&assembler);__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);}
 unlock_video();
}
void vf_video_begin(void){
 if(mux<0)mux=sceKernelCreateMutex("vf_video",0,0,NULL);
 S(&watching,0);S(&wanted,0);S(&active,0);S(&device,0);S(&choice,0);S(&available,0);S(&rx_frames,0);S(&rx_drops,0);S(&tx_frames,0);
 vf_video_track(-1,-1);S(&session,1);
}
void vf_video_packet(int tr,const char *p,int n,void *arg){
 (void)arg;if(n<12||!L(&session)||!L(&watching)||!lock_video())return;
 if(tr==rx_track&&rx_pt>=0){
  vf_span b;uint16_t seq;uint32_t ts;const unsigned char *raw=(const unsigned char*)p;
  if(vf_rtp_payload(raw,(size_t)n,(unsigned)rx_pt,&b,&seq)){
   ts=((uint32_t)raw[4]<<24)|((uint32_t)raw[5]<<16)|((uint32_t)raw[6]<<8)|raw[7];
   int rc=vf_h264_push(&assembler,b.p,b.n,seq,ts,!!(raw[1]&128));
   if(rc>0){if(!pending_n){pending_n=assembler.n;memcpy(pending,assembler.data,pending_n);__atomic_add_fetch(&rx_frames,1,__ATOMIC_RELAXED);}else __atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);}
   else if(rc<0)__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);
  }
 }
 unlock_video();
}
static size_t take_au(unsigned char *dst,unsigned *generation){
 size_t n=0;if(lock_video()){*generation=L(&epoch);n=pending_n;if(n)memcpy(dst,pending,n);pending_n=0;unlock_video();}return n;
}
#define CW 320
#define CH 240
#define CY (CW*CH)
static int camera_worker(SceSize argc,void *arg){
 (void)argc;(void)arg;
 int tr=L(&cam_track),dev=-1,opened=0,started=0,ep=0,sp=0,force_key=1;
 SceUID mem=sceKernelAllocMemBlock("vf_cam",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,2*1024*1024,NULL);
 void *raw=NULL;H264E_persist_t *enc=NULL;H264E_scratch_t *scratch=NULL;
 H264E_create_param_t cfg={0};cfg.width=CW;cfg.height=CH;cfg.gop=15;cfg.const_input_flag=1;cfg.enableNEON=1;cfg.vbv_size_bytes=30000;
 if(mem<0||sceKernelGetMemBlockBase(mem,&raw)<0||!raw||H264E_sizeof(&cfg,&ep,&sp)||ep<=0||sp<=0)goto done;
 enc=malloc((size_t)ep);scratch=malloc((size_t)sp);if(!enc||!scratch||H264E_init(enc,&cfg))goto done;
 H264E_io_yuv_t yuv={{raw,(unsigned char*)raw+CY,(unsigned char*)raw+CY+CY/4},{CW,CW/2,CW/2}};
 uint64_t last_frame=~0ull,next=0,base=sceKernelGetProcessTimeWide();uint32_t start_ts=(uint32_t)base;
 while(!L(&cam_stop)&&L(&wanted)&&L(&session)&&vf_native_voice_ready()){
  int target=L(&device)?SCE_CAMERA_DEVICE_BACK:SCE_CAMERA_DEVICE_FRONT;
  if(target!=dev){
   S(&active,0);if(started)sceCameraStop(dev);if(opened)sceCameraClose(dev);started=opened=0;dev=target;
   SceCameraInfo info={0};info.size=sizeof info;info.priority=SCE_CAMERA_PRIORITY_SHARE;info.format=SCE_CAMERA_FORMAT_YUV420_PLANE;info.resolution=SCE_CAMERA_RESOLUTION_320_240;info.framerate=SCE_CAMERA_FRAMERATE_15_FPS;info.width=CW;info.height=CH;info.range=1;
   info.sizeIBase=CY;info.sizeUBase=info.sizeVBase=CY/4;info.pIBase=yuv.yuv[0];info.pUBase=yuv.yuv[1];info.pVBase=yuv.yuv[2];
   int rc=sceCameraOpen(dev,&info);if(rc>=0){opened=1;rc=sceCameraStart(dev);started=rc>=0;}console_logf("[video] camera device=%d rc=%d",dev,rc);
   if(!started)break;force_key=1;last_frame=~0ull;
  }
  uint64_t now=sceKernelGetProcessTimeWide();if(now<next){sceKernelDelayThread(5000);continue;}next=now+66667;
  SceCameraRead rd={0};rd.size=sizeof rd;rd.mode=1;
  if(sceCameraRead(dev,&rd)<0||rd.frame==last_frame)continue;last_frame=rd.frame;
  if(!rtcIsOpen(tr))continue;
  H264E_run_param_t run={0};run.encode_speed=H264E_SPEED_FASTEST;run.desired_frame_bytes=1800;run.qp_min=22;run.qp_max=48;run.frame_type=force_key?H264E_FRAME_TYPE_KEY:H264E_FRAME_TYPE_DEFAULT;
  unsigned char *coded=NULL;int len=0;
  int rc=H264E_encode(enc,scratch,&run,&yuv,&coded,&len);
  if(rc||len<=0||len>256*1024){console_logf("[video] encode rc=%d",rc);break;}
  if(L(&cam_stop)||!L(&wanted)||!L(&session))break;
  uint32_t ts=start_ts+(uint32_t)((now-base)*90/1000);
  if(rtcSetTrackRtpTimestamp(tr,ts)>=0&&rtcSendMessage(tr,(const char*)coded,len)>=0){S(&active,1);__atomic_add_fetch(&tx_frames,1,__ATOMIC_RELAXED);force_key=0;}else force_key=1;
 }
 done:S(&active,0);S(&wanted,0);if(started)sceCameraStop(dev);if(opened)sceCameraClose(dev);free(enc);free(scratch);if(mem>=0)sceKernelFreeMemBlock(mem);
 console_logf("[video] camera end frames=%u",L(&tx_frames));return 0;
}
void vf_video_camera_start(int tr){
 if(cam_thread>=0||tr<0||!L(&wanted)||!L(&session))return;
 S(&cam_stop,0);S(&cam_track,tr);cam_thread=sceKernelCreateThread("vf_cam_tx",camera_worker,0x80,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(cam_thread<0||sceKernelStartThread(cam_thread,0,NULL)<0){if(cam_thread>=0)sceKernelDeleteThread(cam_thread);cam_thread=-1;S(&wanted,0);}
}
void vf_video_camera_stop(void){
 S(&cam_stop,1);if(cam_thread>=0){sceKernelWaitThreadEnd(cam_thread,NULL,NULL);sceKernelDeleteThread(cam_thread);cam_thread=-1;}S(&active,0);
}
void vf_video_end(void){S(&session,0);S(&wanted,0);S(&watching,0);vf_video_camera_stop();vf_video_track(-1,-1);vf_video_count(0);}
static void *phys(unsigned size,SceUID *id){
 if(!size||size>64u*1024u*1024u)return NULL;
 size=(size+0xfffffu)&~0xfffffu;*id=sceKernelAllocMemBlock("vf_avc",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,size,NULL);void *p=NULL;if(*id>=0&&sceKernelGetMemBlockBase(*id,&p)>=0)return p;return NULL;
}
typedef struct {SceAvcdecCtrl ctrl;SceUID fb,ob;void *out;int lib,dec;vita2d_texture *tex;int w,h;vf_sps_size source;unsigned long long last_show;} decoder;
static void decoder_close(decoder *d){
 if(d->dec)sceAvcdecDeleteDecoder(&d->ctrl);if(d->lib)sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
 vita2d_wait_rendering_done();if(d->tex)vita2d_free_texture(d->tex);if(d->fb>=0)sceKernelFreeMemBlock(d->fb);if(d->ob>=0)sceKernelFreeMemBlock(d->ob);memset(d,0,sizeof *d);d->fb=d->ob=-1;
}
static int decoder_open(decoder *d,const vf_sps_size *s){
 d->source=*s;
 sceSysmoduleLoadModule(SCE_SYSMODULE_AVCDEC);SceVideodecQueryInitInfoHwAvcdec init={0};init.size=sizeof init;init.horizontal=s->coded_w;init.vertical=s->coded_h;init.numOfRefFrames=s->refs<3?3:s->refs;init.numOfStreams=1;
 if(sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC,&init)<0)return 0;d->lib=1;
 SceAvcdecQueryDecoderInfo q={0};q.horizontal=s->coded_w;q.vertical=s->coded_h;q.numOfRefFrames=init.numOfRefFrames;SceAvcdecDecoderInfo di={0};
 if(sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC,&q,&di)<0||!di.frameMemSize)return 0;
 d->ctrl.frameBuf.pBuf=phys(di.frameMemSize,&d->fb);d->ctrl.frameBuf.size=di.frameMemSize;if(!d->ctrl.frameBuf.pBuf)return 0;
 if(sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC,&d->ctrl,&q)<0)return 0;d->dec=1;d->out=phys(s->coded_w*s->coded_h*4,&d->ob);return d->out!=NULL;
}
static int decode(decoder *d,unsigned char *au,size_t n){
 SceAvcdecAu a={0};a.es.pBuf=au;a.es.size=n;a.pts.upper=a.pts.lower=a.dts.upper=a.dts.lower=0xffffffffu;
 SceAvcdecPicture pic={0};pic.size=sizeof pic;pic.frame.pixelType=SCE_AVCDEC_PIXELFORMAT_RGBA8888;pic.frame.framePitch=d->source.coded_w;pic.frame.frameWidth=d->source.coded_w;pic.frame.frameHeight=d->source.coded_h;pic.frame.opt.rgba.alpha=255;pic.frame.pPicture[0]=d->out;
 SceAvcdecPicture *pp=&pic;SceAvcdecArrayPicture arr={0};arr.numOfElm=1;arr.pPicture=&pp;
 int rc=sceAvcdecDecode(&d->ctrl,&a,&arr);if(rc<0||!arr.numOfOutput)return rc<0?rc:0;
 unsigned sw=d->source.w,sh=d->source.h,pitch=pic.frame.framePitch;
 unsigned w,h;if(!vf_video_fit(sw,sh,&w,&h)||pitch!=d->source.coded_w||d->source.left+sw>pitch||d->source.top+sh>d->source.coded_h)return -1;
 unsigned long long now=sceKernelGetProcessTimeWide();
 /* Decode all reference frames; throttle presentation rather than dropping
    compressed P-frames merely to limit the display frame rate. */
 if(d->last_show&&now-d->last_show<33333ull)return 0;
 if(!d->tex||d->w!=(int)w||d->h!=(int)h){vita2d_wait_rendering_done();if(d->tex)vita2d_free_texture(d->tex);d->tex=vita2d_create_empty_texture(w,h);d->w=w;d->h=h;}
 if(!d->tex)return -1;vita2d_wait_rendering_done();
 unsigned char *dst=vita2d_texture_get_datap(d->tex);unsigned stride=vita2d_texture_get_stride(d->tex);
 const unsigned char *src=(const unsigned char*)d->out+((size_t)d->source.top*pitch+d->source.left)*4;
 vf_rgba_fit(dst,stride,w,h,src,pitch*4,sw,sh);d->last_show=now;
 return 1;
}
void vf_video_modal(void){
 if(!vf_native_voice_ready()||!L(&session))return;
 unsigned char *au=malloc(VF_AU_MAX);if(!au)return;
 decoder d={.fb=-1,.ob=-1};unsigned gen=~0u,shown=0,errors=0,last_shown=0,fps=0;uint64_t sample=sceKernelGetProcessTimeWide();int blocked=0;vf_sps_size source={0};
 S(&watching,1);S(&choice,0);SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned prev=pad.buttons;int prev_touch=1;
 while(L(&session)&&vf_native_voice_ready()){
  SceCtrlData cur={0};sceCtrlPeekBufferPositive(0,&cur,1);unsigned press=cur.buttons&~prev;prev=cur.buttons;
  SceTouchData td;int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&td,1)>0&&td.reportNum>0;
  if(touch&&!prev_touch){int x=td.report[0].x/2,y=td.report[0].y/2;if(y>=474){if(x<240)press|=SCE_CTRL_SQUARE;else if(x<480)press|=SCE_CTRL_TRIANGLE;else if(x<720)press|=SCE_CTRL_CROSS;else press|=SCE_CTRL_CIRCLE;}}prev_touch=touch;
  if(press&SCE_CTRL_CIRCLE)break;
  if(press&SCE_CTRL_SQUARE)S(&wanted,!L(&wanted));
  if(press&SCE_CTRL_TRIANGLE)S(&device,!L(&device));
  if(press&SCE_CTRL_CROSS)__atomic_add_fetch(&choice,1,__ATOMIC_RELEASE);
  unsigned g=gen;size_t n=take_au(au,&g);
  if(g!=gen){decoder_close(&d);gen=g;blocked=0;memset(&source,0,sizeof source);fps=0;last_shown=shown;sample=sceKernelGetProcessTimeWide();}
  if(n){
   vf_sps_size incoming={0};int sp=vf_au_sps(au,n,&incoming);
   if(sp<0){if(!blocked){errors++;console_logf("[video] unsupported source SPS");}decoder_close(&d);blocked=1;memset(&source,0,sizeof source);}
   else if(sp>0){
    if(memcmp(&incoming,&source,sizeof source)||blocked){decoder_close(&d);source=incoming;blocked=0;console_logf("[video] source width=%u height=%u",source.w,source.h);}
   }
   if(!blocked&&!d.dec&&source.w&&sp>0&&vf_au_has_idr(au,n)){
    if(!decoder_open(&d,&source)){decoder_close(&d);blocked=1;errors++;console_logf("[video] decoder init failed");}
   }
  }
  if(n&&d.dec&&d.out){int rc=decode(&d,au,n);if(rc>0)shown++;else if(rc<0){errors++;if(errors==1||errors%60==0)console_logf("[video] decode rc=%d",rc);}}
  vita2d_start_drawing();vita2d_clear_screen();ui_rect(0,0,960,544,COL_CHAT);
  ui_text_bold(16,10,FS_TITLE,COL_TEXT_BRIGHT,TR("Live video (experimental)","Vídeo ao vivo (experimental)"));
  if(d.tex){float scale=940.0f/d.w;if(390.0f/d.h<scale)scale=390.0f/d.h;vita2d_draw_texture_scale(d.tex,(960-d.w*scale)/2,45+(390-d.h*scale)/2,scale,scale);}
  else ui_text_clip(24,220,FS_BODY,COL_TEXT_MUTED,blocked?TR("Unsupported source - select H.264 360p on PC","Fonte incompatível - selecione H.264 360p no PC"):L(&available)?TR("Waiting for H.264 video","Aguardando vídeo H.264"):TR("No compatible video tracks","Sem transmissões compatíveis"),910);
  uint64_t t=sceKernelGetProcessTimeWide();if(t-sample>=1000000){fps=(unsigned)((shown-last_shown)*1000000ull/(t-sample));last_shown=shown;sample=t;}
  char info[160];snprintf(info,sizeof info,"360p30 | IN %ux%u | OUT %dx%d %u fps | %u tracks | CAM %s",source.w,source.h,d.w,d.h,fps,L(&available),L(&active)?(L(&device)?"REAR":"FRONT"):L(&wanted)?"STARTING":"OFF");
  ui_text_clip(16,444,FS_TINY,COL_TEXT_MUTED,info,930);
  const char *labels[]={TR("Square: Camera","Quadrado: Câmera"),TR("Triangle: Switch","Triângulo: Trocar"),TR("X: Next stream","X: Próximo vídeo"),TR("O: Close","O: Fechar")};
  for(int i=0;i<4;i++){ui_rounded_rect(i*240+4,474,232,60,8,COL_ELEVATED);ui_text_clip(i*240+12,494,FS_SMALL,COL_TEXT_BRIGHT,labels[i],216);}
  vita2d_end_drawing();vita2d_swap_buffers();sceDisplayWaitVblankStart();
 }
 S(&wanted,0);S(&watching,0);decoder_close(&d);free(au);console_logf("[video] viewer end frames=%u drops=%u errors=%u",shown,L(&rx_drops),errors);
}
