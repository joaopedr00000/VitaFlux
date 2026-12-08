#include "native_video.h"
#include "call_grid.h"
#include "call_control_style.h"
#include "voice/voice.h"
#include "voice/voice_audio.h"
#include "ui/phosphor.h"
#include "native_voice.h"
#include "media/sounds.h"
#include "video_rtp.h"
#include "video_vp8.h"
#include "video_vp9.h"
#include "video_reorder.h"
#include "video_yuv.h"
#include "video_nv12_vita.h"
#include "cap_cpu.h"
#include <vpx/vpx_decoder.h>
#include <vpx/vp8dx.h>
#include "video_360.h"
#include "rtc_signal.h"
#include "console.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "model/settings.h"
#include "model/store.h"
#include <rtc/rtc.h>
#include <vita2d.h>
#include <psp2/camera.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/display.h>
#include <psp2/videodec.h>
#include "video_avc_hd.h"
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
static int watching,wanted,active,device,session,cam_stop,cam_track=-1,mesh_mode,avc_open_error;
static unsigned epoch,rx_frames,rx_drops,tx_frames,rx_identity,rx_last_output_ms,rx_last_publish_ms,rx_decoded,rx_presented,rx_decode_errors,rx_mailbox_replaced;
static int modal_visible,grid_visible;
static unsigned quality=240,manual_until_ms,avc_fps_limit=30,hd_source,vp9_base_temporal;static unsigned vp9_filtered;static uint64_t view_started;
static int cap_core3;
void vf_video_cap_init(void){cap_core3=vf_cap_probe();console_logf("[cap] cpu3 available=%d",cap_core3);}
static int rx_codec;
static int stream_gain=100;
static int stream_previous_gain=100;
unsigned vf_video_quality(void){unsigned q=L(&quality);int c=L(&rx_codec);return c!=VF_CODEC_H264&&c!=VF_CODEC_NONE&&q>360?360:q;}
unsigned vf_video_fps(void){return vf_video_target_fps(vf_video_quality(),L(&hd_source),L(&avc_fps_limit));}
int vf_video_stream_gain(void){return L(&stream_gain);}
static vf_video_list roster;
static SceUID mux=-1,cam_thread=-1;
/* Parameter sets may arrive in separate RTP access units before the IDR.
 * Keep only the last bounded SPS and PPS for the selected generation. */
typedef struct {unsigned char sps[2052],pps[2052];size_t sn,pn;} vf_avc_params;
static void avc_params_take(vf_avc_params *ps,const unsigned char *au,size_t n){
 size_t pre=0,i=vf_annex_start(au,n,0,&pre);
 while(i<n){size_t off=i+pre,nextpre=0,j=vf_annex_start(au,n,off,&nextpre);
  if(off<j&&j-off<=2048){unsigned type=au[off]&31;
   if(type==7||type==8){unsigned char *dst=type==7?ps->sps:ps->pps;size_t *len=type==7?&ps->sn:&ps->pn;
    dst[0]=dst[1]=dst[2]=0;dst[3]=1;memcpy(dst+4,au+off,j-off);*len=j-off+4;}
  }i=j;pre=nextpre;
 }
}
static size_t avc_params_prepend(const vf_avc_params *ps,unsigned char *au,size_t n){
 if(!ps->sn||!ps->pn||n>VF_AU_MAX-ps->sn-ps->pn)return 0;
 memmove(au+ps->sn+ps->pn,au,n);memcpy(au,ps->sps,ps->sn);memcpy(au+ps->sn,ps->pps,ps->pn);
 return n+ps->sn+ps->pn;
}

static vf_avc_params rx_avc_params;
static int rx_track=-1,rx_need_key=1;
#define VF_VIDEO_QUEUE 8u
#define VF_VPX_QUEUE 8u
static unsigned pending_head;
static size_t pending_sizes[VF_VIDEO_QUEUE];
static int pending_codecs[VF_VIDEO_QUEUE];
static unsigned vp9_queue_overflow,vp9_wait_key,vp9_bad_rtp,avc_overflow,avc_wait_key,avc_bad_rtp,avc_param_missing,vp8_rejected_size;
static unsigned avc_inputs,avc_no_output,avc_opens;
static int prefer_nv12=1,avc_nv12_disabled;
static vf_reorder vp9_reorder;
static uint32_t vp9_ssrc;
static unsigned vp9_reordered_loss,vp9_rtx;
static vf_video_pts rx_pts;
static unsigned rx_packets;
static vf_h264_au *assembler;
static unsigned char *pending;
static size_t pending_n;
typedef struct {unsigned char *data;unsigned w,h,gen,id;int codec,bt709,full,packed_nv12;} soft_frame;
static soft_frame mailbox;
static SceUID soft_thread=-1;
static int soft_worker(SceSize n,void *arg);
static int soft_start_locked(void){
 if(soft_thread>=0)return 1;
 soft_thread=sceKernelCreateThread("vf_video_rx",soft_worker,0x90,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1|SCE_KERNEL_CPU_MASK_USER_2,NULL);
 if(soft_thread<0)return 0;
 if(sceKernelStartThread(soft_thread,0,NULL)<0){sceKernelDeleteThread(soft_thread);soft_thread=-1;return 0;}
 return 1;
}
/* Only a single low-resolution YUV snapshot, allocated when the local preview is actually visible. */
#define PW 160u
#define PH 120u
#define PY (PW*PH)
#define PREVIEW_BYTES (PY+PY/2)
static unsigned char *preview;
static unsigned preview_serial;
static int lock_video(void){return mux>=0&&sceKernelLockMutex(mux,1,NULL)>=0;}
static void unlock_video(void){sceKernelUnlockMutex(mux,1);}
int vf_video_watching(void){return L(&watching);}
int vf_video_needs_keyframe(void){
 int needed=1;if(lock_video()){unsigned last=L(&rx_last_publish_ms),now=(unsigned)(sceKernelGetProcessTimeWide()/1000);needed=!last||now-last>=3000||rx_need_key;unlock_video();}return needed;
}
static void stop_rx_locked(void){
 if(L(&watching))console_logf("[video] AVC inputs=%u no_output=%u opens=%u",L(&avc_inputs),L(&avc_no_output),L(&avc_opens));
 if(L(&watching))console_logf("[video] AVC recovery bad_rtp=%u overflow=%u waiting_key=%u missing_params=%u",avc_bad_rtp,avc_overflow,avc_wait_key,avc_param_missing);
 if(L(&watching)){console_logf("[video] pipeline decoded=%u presented=%u errors=%u replaced=%u",L(&rx_decoded),L(&rx_presented),L(&rx_decode_errors),L(&rx_mailbox_replaced));console_logf("[video] elapsed_ms=%u temporal_filtered_packets=%u",(unsigned)((sceKernelGetProcessTimeWide()-view_started)/1000),L(&vp9_filtered));}
 if(L(&watching))console_logf("[video] track summary packets=%u access_units=%u drops=%u bad_rtp=%u queue_overflow=%u waiting_key=%u reorder_loss=%u rtx=%u",L(&rx_packets),L(&rx_frames),L(&rx_drops),vp9_bad_rtp,vp9_queue_overflow,vp9_wait_key,vp9_reordered_loss,vp9_rtx);
 memset(&rx_avc_params,0,sizeof rx_avc_params);S(&watching,0);__atomic_add_fetch(&rx_identity,1,__ATOMIC_RELEASE);S(&rx_last_output_ms,0);S(&rx_last_publish_ms,0);free(mailbox.data);memset(&mailbox,0,sizeof mailbox);roster.selected[0]=0;rx_track=-1;vf_reorder_reset(&vp9_reorder);vp9_ssrc=0;memset(&rx_pts,0,sizeof rx_pts);S(&rx_codec,VF_CODEC_NONE);rx_need_key=1;pending_n=0;pending_head=0;
 free(assembler);assembler=NULL;free(pending);pending=NULL;
 __atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);
}
static void drop_preview_locked(void){free(preview);preview=NULL;preview_serial++;}
void vf_video_roster(const vf_video_item *items,unsigned n){
 if(!lock_video())return;
 vf_video_list_update(&roster,items,n);
 if(!roster.selected[0]&&L(&watching))stop_rx_locked();
 if(roster.count&&preview&&!L(&grid_visible))drop_preview_locked();
 unlock_video();
}
void vf_video_selected(char sid[128]){
 sid[0]=0;if(lock_video()){if(L(&watching))memcpy(sid,roster.selected,128);unlock_video();}
}
void vf_video_stream_audio_user(char uid[24]){
 uid[0]=0;if(lock_video()){int i=vf_video_find(&roster,roster.selected);if(L(&watching)&&i>=0&&roster.items[i].source==3)snprintf(uid,24,"%s",roster.items[i].uid);unlock_video();}
}
int vf_video_user_on(const char *uid){
 int found=0;if(lock_video()){found=vf_video_find_user(&roster,uid)>=0;unlock_video();}return found;
}
void vf_video_snapshot(vf_video_list *out){
 memset(out,0,sizeof *out);if(lock_video()){*out=roster;unlock_video();}
}
static int select_video(const char *sid){
 int ok=0;if(!lock_video())return 0;
 stop_rx_locked();
 if(sid&&L(&session)&&vf_video_list_select(&roster,sid)){
  assembler=calloc(1,sizeof *assembler);pending=malloc((size_t)VF_AU_MAX*VF_VIDEO_QUEUE);
  if(assembler&&pending&&soft_start_locked()){S(&manual_until_ms,0);S(&avc_fps_limit,30);S(&avc_nv12_disabled,0);S(&avc_open_error,0);S(&hd_source,0);S(&rx_decoded,0);S(&rx_presented,0);S(&rx_decode_errors,0);S(&rx_mailbox_replaced,0);S(&rx_packets,0);S(&rx_frames,0);S(&rx_drops,0);vp9_queue_overflow=vp9_wait_key=vp9_bad_rtp=vp9_reordered_loss=vp9_rtx=0;avc_overflow=avc_wait_key=avc_bad_rtp=avc_param_missing=vp8_rejected_size=0;S(&avc_inputs,0);S(&avc_no_output,0);S(&avc_opens,0);S(&quality,240);S(&vp9_base_temporal,0);S(&vp9_filtered,0);view_started=sceKernelGetProcessTimeWide();S(&watching,1);ok=1;if(preview&&!L(&grid_visible))drop_preview_locked();}
  else stop_rx_locked();
 }
 unlock_video();return ok;
}
int vf_video_camera_wanted(void){return L(&wanted);}
void vf_video_camera_toggle(void){if(!L(&session)||!vf_native_voice_ready())return;S(&wanted,!L(&wanted));if(!L(&wanted)&&lock_video()){drop_preview_locked();unlock_video();}}
int vf_video_camera_active(void){return L(&active);}
void vf_video_track(const char *sid,int tr,const vf_video_pts *pts){
 if(!lock_video())return;
 if(sid&&strcmp(sid,roster.selected)){unlock_video();return;}
 vf_video_pts next={0};
 if(!L(&watching)||!assembler||!pending)tr=-1;
 if(tr>=0&&pts)next=*pts;
 if(tr!=rx_track||memcmp(&next,&rx_pts,sizeof next)){
  if(tr==rx_track&&!memcmp(next.h264,rx_pts.h264,sizeof next.h264)&&!memcmp(next.vp8,rx_pts.vp8,sizeof next.vp8)&&!memcmp(next.vp9,rx_pts.vp9,sizeof next.vp9)){rx_pts=next;unlock_video();return;}
  rx_track=tr;rx_pts=next;memset(&rx_avc_params,0,sizeof rx_avc_params);vf_reorder_reset(&vp9_reorder);vp9_ssrc=0;S(&rx_codec,!vf_pt_any(next.h264)&&!vf_pt_any(next.vp8)&&vf_pt_any(next.vp9)?VF_CODEC_VP9:!vf_pt_any(next.h264)&&vf_pt_any(next.vp8)&&!vf_pt_any(next.vp9)?VF_CODEC_VP8:VF_CODEC_NONE);
  rx_need_key=1;pending_n=0;pending_head=0;if(assembler)vf_au_reset(assembler);__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);
  console_logf("[video] binding track=%d H264=%d VP8=%d VP9=%d",tr>=0,vf_pt_any(next.h264),vf_pt_any(next.vp8),vf_pt_any(next.vp9));
 }
 unlock_video();
}
void vf_video_mesh_mode(int on){S(&mesh_mode,!!on);}
void vf_video_begin(void){
 S(&mesh_mode,0);S(&avc_open_error,0);S(&hd_source,0);
 if(mux<0)mux=sceKernelCreateMutex("vf_video",0,0,NULL);
 S(&quality,240);S(&stream_gain,100);S(&stream_previous_gain,100);S(&wanted,0);S(&active,0);S(&device,!!g_settings.camera_device);S(&modal_visible,0);S(&rx_frames,0);S(&rx_drops,0);S(&rx_packets,0);S(&tx_frames,0);
 if(lock_video()){stop_rx_locked();drop_preview_locked();memset(&roster,0,sizeof roster);unlock_video();}S(&session,1);
}
static void receive_au_locked(int codec,const uint8_t *payload,size_t len,uint16_t seq,uint32_t ts,int marker){
   int keyframe=0,lost=0,filtered=0;int rc=codec==VF_CODEC_VP9?vf_vp9_push_policy(assembler,payload,len,seq,ts,marker,L(&vp9_base_temporal),&lost,&filtered):codec==VF_CODEC_VP8?vf_vp8_push(assembler,payload,len,seq,ts,marker):vf_h264_push(assembler,payload,len,seq,ts,marker);
   if(filtered)__atomic_add_fetch(&vp9_filtered,1,__ATOMIC_RELAXED);
   if(lost){
    vp9_bad_rtp++;__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);
    if(!rx_need_key||pending_n)__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);
    rx_need_key=1;pending_n=0;pending_head=0;
    if(vp9_bad_rtp==1||vp9_bad_rtp%60==0)console_logf("[video] VP9 recovery bad_rtp=%u overflow=%u waiting_key=%u",vp9_bad_rtp,vp9_queue_overflow,vp9_wait_key);
   }
   if(codec==VF_CODEC_VP9&&rc>0){int key=vf_vp9_key(assembler->data,assembler->n);if(key<0)rc=-1;else if(rx_need_key&&!key){vp9_wait_key++;rc=0;}else if(key){rx_need_key=0;keyframe=1;}}
   if(codec==VF_CODEC_VP8&&rc>0){
    unsigned w=0,h=0;int key=vf_vp8_key_size(assembler->data,assembler->n,&w,&h);
    if(key<0){if(w&&h&&(++vp8_rejected_size==1||vp8_rejected_size%30==0))console_logf("[video] VP8 rejected dimensions=%ux%u count=%u",w,h,vp8_rejected_size);rc=-1;}
    else if(rx_need_key&&key==0)rc=0;
    else if(key>0){rx_need_key=0;keyframe=1;}
   }
   if(codec==VF_CODEC_H264){
    if(rc<0){avc_bad_rtp++;rx_need_key=1;__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);return;}
    if(rc>0){
     vf_sps_size sz={0};int sp=vf_au_sps(assembler->data,assembler->n,&sz);
     if(sp<0||(sp>0&&(sz.w<16||sz.h<16)))return;
     avc_params_take(&rx_avc_params,assembler->data,assembler->n);
     keyframe=vf_au_has_idr(assembler->data,assembler->n);
     /* Drain already queued intact frames. Do not destroy a hardware decoder
      * simply because its input queue is temporarily full. Resume at IDR. */
     if(pending_n==VF_VIDEO_QUEUE){avc_overflow++;rx_need_key=1;__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);return;}
     if(rx_need_key&&!keyframe){avc_wait_key++;return;}
     if(rx_need_key&&keyframe){
      size_t bytes=sp>0&&vf_au_has_nal(assembler->data,assembler->n,8)?assembler->n:avc_params_prepend(&rx_avc_params,assembler->data,assembler->n);
      if(!bytes){avc_param_missing++;return;}
      assembler->n=bytes;rx_need_key=0;
     }
    }
   }
   unsigned limit=codec==VF_CODEC_H264?VF_VIDEO_QUEUE:VF_VPX_QUEUE;
   /* Fresh independent software frame supersedes stale compressed backlog. */
   if(rc>0&&codec!=VF_CODEC_H264&&keyframe&&pending_n>=limit){pending_n=0;pending_head=0;vp9_queue_overflow++;__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);}
   if(rc>0&&pending_n<limit){unsigned slot=(pending_head+pending_n)%VF_VIDEO_QUEUE;pending_sizes[slot]=assembler->n;pending_codecs[slot]=codec;memcpy(pending+(size_t)slot*VF_AU_MAX,assembler->data,assembler->n);pending_n++;__atomic_add_fetch(&rx_frames,1,__ATOMIC_RELAXED);}
   else if(rc>0&&pending_n>=limit&&codec!=VF_CODEC_H264){
    /* Keep the contiguous reference prefix; skip the rest until a keyframe. */
    vp9_queue_overflow++;rx_need_key=1;__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);
   }else if(rc<0||(rc>0&&pending_n>=limit)){
     if(codec==VF_CODEC_VP9){if(rc<0)vp9_bad_rtp++;else vp9_queue_overflow++;if((vp9_bad_rtp+vp9_queue_overflow)%60==1)console_logf("[video] VP9 recovery bad_rtp=%u overflow=%u waiting_key=%u",vp9_bad_rtp,vp9_queue_overflow,vp9_wait_key);}
    __atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);
    if(codec==VF_CODEC_VP8||codec==VF_CODEC_VP9){if(!rx_need_key||pending_n)__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);rx_need_key=1;pending_n=0;pending_head=0;}
   }
}
void vf_video_packet(int tr,const char *p,int n,void *arg){
 (void)arg;if(n<12||!L(&session)||!L(&watching)||!lock_video())return;
 if(tr==rx_track&&L(&watching)&&assembler&&pending){
  vf_span b;uint16_t seq;uint32_t ts;const unsigned char *raw=(const unsigned char*)p;
  unsigned pt=raw[1]&127;int codec=vf_pt_has(rx_pts.h264,pt)?VF_CODEC_H264:vf_pt_has(rx_pts.vp8,pt)?VF_CODEC_VP8:vf_pt_has(rx_pts.vp9,pt)?VF_CODEC_VP9:VF_CODEC_NONE;
  int is_rtx=0;if(!codec&&rx_pts.rtx_apt[pt]){
    unsigned apt=rx_pts.rtx_apt[pt]-1;codec=vf_pt_has(rx_pts.h264,apt)?VF_CODEC_H264:vf_pt_has(rx_pts.vp8,apt)?VF_CODEC_VP8:vf_pt_has(rx_pts.vp9,apt)?VF_CODEC_VP9:VF_CODEC_NONE;is_rtx=codec!=VF_CODEC_NONE;
  }
   unsigned packets=__atomic_add_fetch(&rx_packets,1,__ATOMIC_RELAXED);
  if(packets==1||packets%300==0)console_logf("[video] RTP packets=%u pt=%u codec=%d",packets,pt,codec);
  if(codec&&vf_rtp_payload(raw,(size_t)n,(unsigned)pt,&b,&seq)){
   if(is_rtx&&L(&rx_codec)!=codec)goto packet_done;
    if(codec!=L(&rx_codec)){memset(&rx_avc_params,0,sizeof rx_avc_params);vf_reorder_reset(&vp9_reorder);vp9_ssrc=0;S(&rx_codec,codec);rx_need_key=1;pending_n=0;pending_head=0;vf_au_reset(assembler);__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);}
   ts=((uint32_t)raw[4]<<24)|((uint32_t)raw[5]<<16)|((uint32_t)raw[6]<<8)|raw[7];
   uint32_t ssrc=((uint32_t)raw[8]<<24)|((uint32_t)raw[9]<<16)|((uint32_t)raw[10]<<8)|raw[11];
   if(codec==VF_CODEC_VP9||codec==VF_CODEC_H264||codec==VF_CODEC_VP8){
    if(is_rtx){
     if(!vp9_ssrc||rx_pts.primary_ssrc!=vp9_ssrc||ssrc!=rx_pts.rtx_ssrc||b.n<3)goto packet_done;
     seq=((uint16_t)b.p[0]<<8)|b.p[1];b.p+=2;b.n-=2;vp9_rtx++;
    }else if(vp9_ssrc!=ssrc){
     if(vp9_ssrc){memset(&rx_avc_params,0,sizeof rx_avc_params);vf_reorder_reset(&vp9_reorder);vf_au_reset(assembler);rx_need_key=1;pending_n=0;pending_head=0;__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);}
     vp9_ssrc=ssrc;
    }
    int rr=vf_reorder_offer(&vp9_reorder,b.p,b.n,seq,ts,!!(raw[1]&128),sceKernelGetProcessTimeWide());
    if(rr<0){vp9_reordered_loss++;vf_au_reset(assembler);if(codec==VF_CODEC_H264){avc_bad_rtp++;rx_need_key=1;}else{if(!rx_need_key||pending_n)__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);rx_need_key=1;pending_n=0;pending_head=0;}__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);if(vp9_reordered_loss==1||vp9_reordered_loss%60==0)console_logf("[video] reorder loss=%u epoch=%u",vp9_reordered_loss,L(&epoch));}
    vf_reorder_packet q;while(vf_reorder_pop(&vp9_reorder,&q))receive_au_locked(codec,q.data,q.n,q.seq,q.ts,q.marker);
   }else receive_au_locked(codec,b.p,b.n,seq,ts,!!(raw[1]&128));
  }
 }
 packet_done:unlock_video();
}
static size_t take_au(unsigned char *dst,unsigned *generation,int *codec,int software,unsigned *id){
 size_t n=0;(void)software;if(lock_video()){*generation=L(&epoch);*id=L(&rx_identity);if(pending&&pending_n){n=pending_sizes[pending_head];memcpy(dst,pending+(size_t)pending_head*VF_AU_MAX,n);*codec=pending_codecs[pending_head];pending_head=(pending_head+1)%VF_VIDEO_QUEUE;pending_n--;}unlock_video();}return n;
}
#define CW 320
#define CH 240
#define CY (CW*CH)
/* Copy only while the preview is wanted. UI performs conversion, not the encoder thread. */
static void preview_capture(const unsigned char *raw){
 if((!L(&modal_visible)&&!L(&grid_visible))||!lock_video())return;
 if((L(&grid_visible)&&L(&wanted))||vf_video_preview_allowed(&roster,L(&modal_visible),L(&wanted))){
  if(!preview)preview=malloc(PREVIEW_BYTES);
  if(preview){for(unsigned y=0;y<PH;y++)for(unsigned x=0;x<PW;x++)preview[y*PW+x]=raw[(y*2)*CW+x*2];
   for(unsigned k=0;k<2;k++)for(unsigned y=0;y<PH/2;y++)for(unsigned x=0;x<PW/2;x++)preview[PY+k*PY/4+y*(PW/2)+x]=raw[CY+k*CY/4+y*CW+x*2];
   preview_serial++;}
 }else if(preview)drop_preview_locked();
 unlock_video();
}
static int camera_worker(SceSize argc,void *arg){
 (void)argc;(void)arg;
 int tr=L(&cam_track),dev=-1,opened=0,started=0,ep=0,sp=0,force_key=1,announced=0;
 SceUID mem=sceKernelAllocMemBlock("vf_cam",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,2*1024*1024,NULL);
 void *raw=NULL;H264E_persist_t *enc=NULL;H264E_scratch_t *scratch=NULL;
 H264E_create_param_t cfg={0};cfg.width=CW;cfg.height=CH;cfg.gop=15;cfg.const_input_flag=1;cfg.enableNEON=1;cfg.vbv_size_bytes=30000;
 if(mem<0||sceKernelGetMemBlockBase(mem,&raw)<0||!raw||H264E_sizeof(&cfg,&ep,&sp)||ep<=0||sp<=0)goto done;
 enc=malloc((size_t)ep);scratch=malloc((size_t)sp);if(!enc||!scratch||H264E_init(enc,&cfg))goto done;
 H264E_io_yuv_t yuv={{raw,(unsigned char*)raw+CY,(unsigned char*)raw+CY+CY/4},{CW,CW/2,CW/2}};
 uint64_t last_frame=~0ull,next=0,last_preview=0,base=sceKernelGetProcessTimeWide();uint32_t start_ts=(uint32_t)base;
 while(!L(&cam_stop)&&L(&wanted)&&L(&session)&&vf_native_voice_ready()){
  int target=L(&device)?SCE_CAMERA_DEVICE_BACK:SCE_CAMERA_DEVICE_FRONT;
  if(target!=dev){
   S(&active,0);if(started)sceCameraStop(dev);if(opened)sceCameraClose(dev);started=opened=0;dev=target;
   SceCameraInfo info={0};info.size=sizeof info;info.priority=SCE_CAMERA_PRIORITY_SHARE;info.format=SCE_CAMERA_FORMAT_YUV420_PLANE;info.resolution=SCE_CAMERA_RESOLUTION_320_240;info.framerate=SCE_CAMERA_FRAMERATE_15_FPS;info.width=CW;info.height=CH;info.range=1;
   info.sizeIBase=CY;info.sizeUBase=info.sizeVBase=CY/4;info.pIBase=yuv.yuv[0];info.pUBase=yuv.yuv[1];info.pVBase=yuv.yuv[2];
   int rc=sceCameraOpen(dev,&info);if(rc>=0){opened=1;rc=sceCameraStart(dev);started=rc>=0;}console_logf("[video] camera device=%d rc=%d",dev,rc);
   if(!started)break;force_key=1;last_frame=~0ull;
  }
  uint64_t now=sceKernelGetProcessTimeWide();if(now<next){sceKernelDelayThread(5000);continue;}next=now+(L(&watching)?100000:66667);
  SceCameraRead rd={0};rd.size=sizeof rd;rd.mode=1;
  if(sceCameraRead(dev,&rd)<0||rd.frame==last_frame)continue;last_frame=rd.frame;
  if(now-last_preview>=100000ull){last_preview=now;preview_capture(raw);}
  if(!rtcIsOpen(tr))continue;
  H264E_run_param_t run={0};run.encode_speed=H264E_SPEED_FASTEST;run.desired_frame_bytes=1800;run.qp_min=22;run.qp_max=48;run.frame_type=force_key?H264E_FRAME_TYPE_KEY:H264E_FRAME_TYPE_DEFAULT;
  unsigned char *coded=NULL;int len=0;
  int rc=H264E_encode(enc,scratch,&run,&yuv,&coded,&len);
  if(rc||len<=0||len>256*1024){console_logf("[video] encode rc=%d",rc);break;}
  if(L(&cam_stop)||!L(&wanted)||!L(&session))break;
  uint32_t ts=start_ts+(uint32_t)((now-base)*90/1000);
  if(rtcSetTrackRtpTimestamp(tr,ts)>=0&&rtcSendMessage(tr,(const char*)coded,len)>=0){S(&active,1);if(!announced){announced=1;sounds_play(SOUND_CAMERA_ON);}__atomic_add_fetch(&tx_frames,1,__ATOMIC_RELAXED);force_key=0;}else force_key=1;
 }
 done:S(&active,0);if(!L(&cam_stop))S(&wanted,0);if(announced)sounds_play(SOUND_CAMERA_OFF);if(lock_video()){drop_preview_locked();unlock_video();}if(started)sceCameraStop(dev);if(opened)sceCameraClose(dev);free(enc);free(scratch);if(mem>=0)sceKernelFreeMemBlock(mem);
 console_logf("[video] camera end frames=%u",L(&tx_frames));return 0;
}
void vf_video_camera_start(int tr){
 if(cam_thread>=0||tr<0||!L(&wanted)||!L(&session))return;
 S(&cam_stop,0);S(&cam_track,tr);
 unsigned mask=cap_core3?VF_CAP_CORE3:SCE_KERNEL_CPU_MASK_USER_1;
 cam_thread=sceKernelCreateThread("vf_cam_tx",camera_worker,0x90,0x40000,0,mask,NULL);
 if(cam_thread<0&&cap_core3){mask=SCE_KERNEL_CPU_MASK_USER_1;cam_thread=sceKernelCreateThread("vf_cam_tx",camera_worker,0x90,0x40000,0,mask,NULL);}
 console_logf("[video] camera affinity=%u",mask);
 if(cam_thread<0||sceKernelStartThread(cam_thread,0,NULL)<0){if(cam_thread>=0)sceKernelDeleteThread(cam_thread);cam_thread=-1;S(&wanted,0);}
}
void vf_video_camera_stop(void){
 S(&cam_stop,1);if(cam_thread>=0){sceKernelWaitThreadEnd(cam_thread,NULL,NULL);sceKernelDeleteThread(cam_thread);cam_thread=-1;}S(&active,0);
}
void vf_video_end(void){S(&session,0);S(&wanted,0);S(&modal_visible,0);S(&grid_visible,0);vf_video_camera_stop();if(lock_video()){stop_rx_locked();drop_preview_locked();memset(&roster,0,sizeof roster);unlock_video();}}
static void *phys(unsigned size,SceUID *id){
 if(!size||size>64u*1024u*1024u)return NULL;
 unsigned aligned=(size+0xfffffu)&~0xfffffu;
 *id=sceKernelAllocMemBlock("vf_avc",SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,aligned,NULL);
 void *p=NULL;
 if(*id>=0&&sceKernelGetMemBlockBase(*id,&p)>=0)return p;
 if(*id>=0)sceKernelFreeMemBlock(*id);
 int rc=*id;aligned=(size+0x3ffffu)&~0x3ffffu;
 *id=sceKernelAllocMemBlock("vf_avc_cdram",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,aligned,NULL);
 console_logf("[video] AVC alloc fallback bytes=%u phy_rc=%d cdram_rc=%d",size,rc,*id<0?*id:0);
 if(*id>=0&&sceKernelGetMemBlockBase(*id,&p)>=0)return p;
 if(*id>=0)sceKernelFreeMemBlock(*id);*id=-1;return NULL;
}
typedef struct {SceAvcdecCtrl ctrl;SceUID fb,ob;void *out;int lib,dec,hd;SceUID hd_mem,hd_map;SceUIntVAddr hd_va;SceInt32 hd_pic;vita2d_texture *tex;int w,h,nv12,bt709,nv12_failed;vf_sps_size source;unsigned long long last_show;vf_video_pacer pace;unsigned avc_slow_copy,avc_copy_count,hd_yuv_empty,hd_window_count,hd_window_q,hd_window_fps;uint64_t hd_window_at,hd_window_us;vpx_codec_ctx_t vp;int vp_open;vf_vp9_refs vp9_refs;unsigned vp9_frames,vp9_slow;uint64_t vp9_total;vf_cap_worker cap;} decoder;
static void decoder_free_tex(decoder *d){if(d->tex){if(d->nv12)vf_nv12_free(d->tex);else vita2d_free_texture(d->tex);}d->tex=NULL;d->nv12=0;}
static void decoder_draw(decoder *d,float x,float y,float scale){if(d->nv12)vf_nv12_draw(d->tex,d->w,d->h,d->bt709,x,y,scale);else vita2d_draw_texture_scale(d->tex,x,y,scale,scale);}
static void avc_release(decoder *d){
 if(d->dec)sceAvcdecDeleteDecoder(&d->ctrl);if(d->lib)sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
 if(d->hd){if(d->hd_va)sceCodecEngineFreeMemoryFromUnmapMemBlock(d->hd_map,d->hd_va);if(d->hd_map>0)sceCodecEngineCloseUnmapMemBlock(d->hd_map);if(d->hd_mem>=0)sceKernelFreeMemBlock(d->hd_mem);sceAvcdecSetDecodeMode(SCE_VIDEODEC_TYPE_HW_AVCDEC,0);sceVideodecSetConfigInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC,0);}
 if(d->fb>=0)sceKernelFreeMemBlock(d->fb);if(d->ob>=0)sceKernelFreeMemBlock(d->ob);
 memset(d,0,sizeof *d);d->fb=d->ob=-1;
}
static void decoder_close(decoder *d){
 vf_cap_worker_stop(&d->cap);
 if(d->vp_open)vpx_codec_destroy(&d->vp);
 if(d->dec)sceAvcdecDeleteDecoder(&d->ctrl);if(d->lib)sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
 vita2d_wait_rendering_done();decoder_free_tex(d);if(d->fb>=0)sceKernelFreeMemBlock(d->fb);if(d->ob>=0)sceKernelFreeMemBlock(d->ob);memset(d,0,sizeof *d);d->fb=d->ob=-1;
}
/* Keep the source's true dimensions. The internal decoder needs a separate
 * mapped context for HD. All partial allocations are owned by avc_release. */
static void *hd_block(unsigned bytes,int kind,SceUID *uid){
 if(!bytes||bytes>64u*1024u*1024u)return NULL;
 unsigned align=kind==SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW?262144u:4096u;
 *uid=sceKernelAllocMemBlock("vf_hd",kind,(bytes+align-1)&~(align-1),NULL);
 void *base=NULL;if(*uid>=0&&sceKernelGetMemBlockBase(*uid,&base)>=0&&base)return base;
 if(*uid>=0)sceKernelFreeMemBlock(*uid);*uid=-1;return NULL;
}
static int hd_open(decoder *d,const vf_sps_size *s){
 const SceVideodecType type=SCE_VIDEODEC_TYPE_HW_AVCDEC;
 unsigned mb=(s->coded_w/16)*(s->coded_h/16),refs=4;
 if(!mb||mb>8160||s->refs>refs||32768u/mb<refs)return 0;
 d->hd=1;d->hd_mem=d->hd_map=-1;d->hd_va=0;
 int rc=sceVideodecSetConfigInternal(type,2);if(rc<0)goto fail;
 rc=sceAvcdecSetDecodeMode(type,0x80);if(rc<0)goto fail;
 SceVideodecQueryInitInfo q={0};q.hwAvc.size=sizeof q.hwAvc;q.hwAvc.horizontal=s->coded_w;q.hwAvc.vertical=s->coded_h;q.hwAvc.numOfRefFrames=refs;q.hwAvc.numOfStreams=1;
 SceUInt32 bytes=0;rc=sceVideodecQueryMemSizeInternal(type,&q,&bytes);console_logf("[video] HD AVC stage=%d rc=%d bytes=%u",1,rc,bytes);
 if(rc<0||!bytes||bytes>16u*1024u*1024u)goto fail;
 SceAvcdecQueryDecoderInfo dq={0};dq.horizontal=s->coded_w;dq.vertical=s->coded_h;dq.numOfRefFrames=refs;
 SceAvcdecDecoderInfo di={0};rc=sceAvcdecQueryDecoderMemSizeInternal(type,&dq,&di);console_logf("[video] HD AVC stage=%d rc=%d bytes=%u",2,rc,(unsigned)di.frameMemSize);
 if(rc<0||!di.frameMemSize||di.frameMemSize>64u*1024u*1024u)goto fail;
 unsigned cm=(bytes+1048575u)&~1048575u;SceKernelAllocMemBlockOpt opt={0};opt.size=sizeof opt;opt.attr=SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;opt.alignment=1048576;
 d->hd_mem=sceKernelAllocMemBlock("vf_hd_context",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,cm,&opt);void *base=NULL;
 if(d->hd_mem<0||sceKernelGetMemBlockBase(d->hd_mem,&base)<0||!base)goto fail;
 d->hd_map=sceCodecEngineOpenUnmapMemBlock(base,cm);if(d->hd_map<=0)goto fail;
 d->hd_va=sceCodecEngineAllocMemoryFromUnmapMemBlock(d->hd_map,bytes,262144);if(!d->hd_va)goto fail;
 vf_hd_ctrl vc={0};vc.vaContext=d->hd_va;vc.contextSize=bytes;
 rc=sceVideodecInitLibraryWithUnmapMemInternal(type,&vc,&q);console_logf("[video] HD AVC stage=%d rc=%d bytes=%u",3,rc,bytes);if(rc<0)goto fail;d->lib=1;
 int kinds[]={SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,SCE_KERNEL_MEMBLOCK_TYPE_USER_RW};
 for(unsigned i=0;i<2;i++){void *fb=hd_block(di.frameMemSize,kinds[i],&d->fb);if(!fb)continue;
  unsigned align=i?4096u:262144u;memset(&d->ctrl,0,sizeof d->ctrl);d->ctrl.frameBuf.pBuf=fb;d->ctrl.frameBuf.size=(di.frameMemSize+align-1)&~(align-1);
  rc=sceAvcdecCreateDecoderInternal(type,&d->ctrl,&dq);console_logf("[video] HD AVC stage=%d rc=%d bytes=%u",4,rc,(unsigned)d->ctrl.frameBuf.size);
  if(rc>=0){d->dec=1;break;}sceKernelFreeMemBlock(d->fb);d->fb=-1;
 }
 if(!d->dec)goto fail;
 unsigned outbytes=s->coded_w*s->coded_h*4;
 d->out=hd_block(outbytes,SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,&d->ob);
 if(!d->out)d->out=hd_block(outbytes,SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,&d->ob);
 if(!d->out)d->out=hd_block(outbytes,SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,&d->ob);
 if(!d->out)goto fail;
 console_logf("[video] HD AVC ready %ux%u refs=%u",s->coded_w,s->coded_h,refs);return 1;
 fail:console_logf("[video] HD AVC setup failed rc=%d",rc);return 0;
}
static int hd_decode(decoder *d,SceAvcdecAu *a,SceAvcdecArrayPicture *arr){
 SceAvcdecPicture wp={0},*pp=&wp;SceAvcdecArrayPicture work={0};work.pPicture=&pp;
 int rc=sceAvcdecDecodeAuInternal(&d->ctrl,a,&d->hd_pic);
 if((unsigned)rc==0x8062000au){
  SceAvcdecAu empty=*a;empty.es.pBuf=NULL;empty.es.size=0;
  sceAvcdecDecodeAuInternal(&d->ctrl,&empty,&d->hd_pic);
  int r=sceAvcdecDecodeGetPictureWithWorkPictureInternal(&d->ctrl,arr,&work,&d->hd_pic);if(r<0)return r;
  rc=sceAvcdecDecodeAuInternal(&d->ctrl,a,&d->hd_pic);
  /* If it still cannot accept the unit, report loss rather than silently
   * pretending a reference frame entered the decoder. */
  return rc<0&&(unsigned)rc!=0x8062000du?rc:0;
 }
 if(rc<0&&(unsigned)rc!=0x8062000du)return rc;
 return sceAvcdecDecodeGetPictureWithWorkPictureInternal(&d->ctrl,arr,&work,&d->hd_pic);
}

static int decoder_open(decoder *d,const vf_sps_size *s){
 d->source=*s;
 sceSysmoduleLoadModule(SCE_SYSMODULE_AVCDEC);if((s->coded_w/16)*(s->coded_h/16)>3600u)return hd_open(d,s);SceVideodecQueryInitInfoHwAvcdec init={0};init.size=sizeof init;init.horizontal=s->coded_w;init.vertical=s->coded_h;init.numOfRefFrames=s->refs<3?3:s->refs;init.numOfStreams=1;
 int rc=sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC,&init);if(rc<0){console_logf("[video] AVC open stage=%d rc=%d bytes=%u",1,rc,0u);return 0;}d->lib=1;
 SceAvcdecQueryDecoderInfo q={0};q.horizontal=s->coded_w;q.vertical=s->coded_h;q.numOfRefFrames=init.numOfRefFrames;SceAvcdecDecoderInfo di={0};
 rc=sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC,&q,&di);console_logf("[video] AVC open stage=%d rc=%d bytes=%u",2,rc,(unsigned)di.frameMemSize);if(rc<0||!di.frameMemSize)return 0;
 d->ctrl.frameBuf.pBuf=phys(di.frameMemSize,&d->fb);d->ctrl.frameBuf.size=di.frameMemSize;if(!d->ctrl.frameBuf.pBuf){console_logf("[video] AVC open stage=%d rc=%d bytes=%u",3,-1,(unsigned)di.frameMemSize);return 0;}
 rc=sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC,&d->ctrl,&q);if(rc<0){console_logf("[video] AVC open stage=%d rc=%d bytes=%u",4,rc,0u);return 0;}d->dec=1;d->out=phys(s->coded_w*s->coded_h*4,&d->ob);if(!d->out)console_logf("[video] AVC open stage=%d rc=%d bytes=%u",5,-1,s->coded_w*s->coded_h*4);return d->out!=NULL;
}

static int mailbox_put(unsigned char *p,unsigned w,unsigned h,unsigned g,unsigned id,int codec,int bt709,int full,int packed_nv12){
 int accepted=0;if(lock_video()){if(L(&watching)&&id==L(&rx_identity)&&g==L(&epoch)){
  if(mailbox.data)__atomic_add_fetch(&rx_mailbox_replaced,1,__ATOMIC_RELAXED);
  free(mailbox.data);mailbox=(soft_frame){p,w,h,g,id,codec,bt709,full,packed_nv12};p=NULL;accepted=1;S(&rx_last_publish_ms,(unsigned)(sceKernelGetProcessTimeWide()/1000));
 }unlock_video();}free(p);return accepted;
}
/* Keep the selected resolution unless sustained overload persists at 10fps.
 * The old three-sample 60ms trigger downgraded 540p almost immediately. */
static void hd_adapt(decoder *d,unsigned id,unsigned us){
 if(id!=L(&rx_identity))return;
 unsigned q=vf_video_quality(),fps=vf_video_fps();uint64_t now=sceKernelGetProcessTimeWide();
 if(d->hd_window_q!=q||d->hd_window_fps!=fps||!d->hd_window_at){d->hd_window_q=q;d->hd_window_fps=fps;d->hd_window_at=now;d->hd_window_count=0;d->hd_window_us=0;}
 d->hd_window_count++;d->hd_window_us+=us;
 if(now-d->hd_window_at<3000000ull||d->hd_window_count<12)return;
 unsigned mean=(unsigned)(d->hd_window_us/d->hd_window_count);
 console_logf("[video] HD window height=%u fps=%u mean_us=%u samples=%u",q,fps,mean,d->hd_window_count);
 d->hd_window_at=now;d->hd_window_us=0;d->hd_window_count=0;
 if((int32_t)((unsigned)(now/1000)-L(&manual_until_ms))<0)return;
 if(fps==24&&mean>38000u){S(&avc_fps_limit,15);console_logf("[video] HD adaptive fps=15 mean_us=%u",mean);}
 else if(fps==15&&q>=360&&mean<27000u){S(&avc_fps_limit,24);console_logf("[video] HD adaptive fps=24 mean_us=%u",mean);}
 else if(fps==15&&mean>66667u){S(&avc_fps_limit,10);console_logf("[video] HD adaptive fps=10 mean_us=%u",mean);}
 else if(fps==10&&q>=360&&mean<45000u){S(&avc_fps_limit,15);console_logf("[video] HD adaptive fps=15 mean_us=%u",mean);}
 else if(fps==10&&q>240&&mean>100000u){S(&quality,q>480?480:q>360?360:240);console_logf("[video] HD local fallback height=%u us=%u",vf_video_quality(),mean);}
}
static int avc_frame(decoder *d,unsigned char *au,size_t n,unsigned g,unsigned id){
 SceAvcdecAu a={0};a.es.pBuf=au;a.es.size=n;a.pts.upper=a.pts.lower=a.dts.upper=a.dts.lower=0xffffffffu;
 /* Packed raster is NV12 (FFmpeg-vita libavcodec/vitadec_video.c).
  * Use only bounded, even crop geometry with our existing GXM texture path.
  * Keep the proven RGBA decoder output for lower profiles and fallback. */
 int packed=!d->hd&&vf_video_quality()>=480&&L(&prefer_nv12)&&!L(&avc_nv12_disabled)&&d->source.w<=1280&&d->source.h<=1280&&!( (d->source.w|d->source.h|d->source.left|d->source.top)&1u);
 int planar=d->hd&&L(&prefer_nv12)&&!L(&avc_nv12_disabled)&&d->source.coded_w%32==0;
 SceAvcdecPicture pic={0};pic.size=sizeof pic;pic.frame.pixelType=planar?SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER:packed?SCE_AVCDEC_PIXELFORMAT_YUV420_PACKED_RASTER:SCE_AVCDEC_PIXELFORMAT_RGBA8888;pic.frame.framePitch=d->source.coded_w;pic.frame.frameWidth=d->source.coded_w;pic.frame.frameHeight=d->source.coded_h;pic.frame.opt.rgba.alpha=255;pic.frame.pPicture[0]=d->out;
 if(planar)pic.frame.pPicture[1]=(uint8_t*)d->out+(size_t)d->source.coded_w*d->source.coded_h;
 SceAvcdecPicture *pp=&pic;SceAvcdecArrayPicture arr={0};arr.numOfElm=1;arr.pPicture=&pp;
 if(id==L(&rx_identity))__atomic_add_fetch(&avc_inputs,1,__ATOMIC_RELAXED);
 uint64_t decode_begin=sceKernelGetProcessTimeWide();
 int rc=d->hd?hd_decode(d,&a,&arr):sceAvcdecDecode(&d->ctrl,&a,&arr);if(rc<0){
  if(planar&&id==L(&rx_identity)){S(&avc_nv12_disabled,1);console_logf("[video] HD YUV fallback rc=%d",rc);}
  if(packed&&id==L(&rx_identity)){S(&avc_nv12_disabled,1);console_logf("[video] AVC NV12 decode fallback rc=%d",rc);}
  return rc;
 }if(!arr.numOfOutput){if(id==L(&rx_identity)){__atomic_add_fetch(&avc_no_output,1,__ATOMIC_RELAXED);if(planar&&++d->hd_yuv_empty>=16){S(&avc_nv12_disabled,1);console_logf("[video] HD YUV fallback rc=%d",-16);}}return 0;}d->hd_yuv_empty=0;
 __atomic_add_fetch(&rx_decoded,1,__ATOMIC_RELAXED);
 unsigned sw=d->source.w,sh=d->source.h,pitch=pic.frame.framePitch,w,h;
 if(!vf_video_fit_at(sw,sh,vf_video_quality(),&w,&h)||pitch!=d->source.coded_w||d->source.left+sw>pitch||d->source.top+sh>d->source.coded_h)return -1;
 uint64_t now=sceKernelGetProcessTimeWide();
 if(!vf_video_pace(&d->pace,now,vf_video_fps()))return 0;
 if(planar){
  /* VitaIPTV's internal AVC backend uses planar Y,U,V after the returned
   * coded picture height, not the nominal allocation height. */
  unsigned ph=pic.frame.verticalSize;
  if(pic.info.videoFullRangeFlag||ph<d->source.top+sh||ph>d->source.coded_h||(ph&1)||pic.frame.pixelType!=SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER){
   if(id==L(&rx_identity))S(&avc_nv12_disabled,1);console_logf("[video] HD YUV fallback rc=%d",-17);return 0;
  }
  w&=~1u;h&=~1u;if(!w||!h)return 0;
  uint64_t copy_begin=sceKernelGetProcessTimeWide();
  unsigned char *p=malloc((size_t)w*h*3/2);if(!p){if(id==L(&rx_identity))S(&avc_nv12_disabled,1);return 0;}
  const uint8_t *base=d->out,*yp=base+(size_t)d->source.top*pitch+d->source.left;
  const uint8_t *up=base+(size_t)pitch*ph+(size_t)(d->source.top/2)*(pitch/2)+d->source.left/2;
  const uint8_t *vp=up+(size_t)pitch*ph/4;
  vf_i420_scale_nv12(p,w,h,yp,up,vp,pitch,sw,sh);
  unsigned total_us=(unsigned)(sceKernelGetProcessTimeWide()-decode_begin);
  if(++d->avc_copy_count==1||d->avc_copy_count%60==0)console_logf("[video] HD YUV stages decode_us=%u scale_us=%u output=%ux%u",(unsigned)(copy_begin-decode_begin),(unsigned)(sceKernelGetProcessTimeWide()-copy_begin),w,h);
  hd_adapt(d,id,total_us);d->last_show=now;
  return mailbox_put(p,w,h,g,id,VF_CODEC_H264,pic.info.matrixCoefficients==1||(pic.info.matrixCoefficients==2&&sh>=720),0,1);
 }
 if(packed){
  if(pic.info.videoFullRangeFlag||pic.frame.frameHeight!=d->source.coded_h||pic.frame.pixelType!=SCE_AVCDEC_PIXELFORMAT_YUV420_PACKED_RASTER){
   if(id==L(&rx_identity))S(&avc_nv12_disabled,1);console_logf("[video] AVC NV12 unsupported output");return 0;
  }
  uint64_t copy_begin=sceKernelGetProcessTimeWide();
  size_t ybytes=(size_t)sw*sh;unsigned char *p=malloc(ybytes+ybytes/2);if(!p){if(id==L(&rx_identity))S(&avc_nv12_disabled,1);return 0;}
  const uint8_t *base=d->out,*y=base+(size_t)d->source.top*pitch+d->source.left;
  const uint8_t *uv=base+(size_t)pitch*d->source.coded_h+(size_t)(d->source.top/2)*pitch+d->source.left;
  for(unsigned row=0;row<sh;row++)memcpy(p+(size_t)row*sw,y+(size_t)row*pitch,sw);
  for(unsigned row=0;row<sh/2;row++)memcpy(p+ybytes+(size_t)row*sw,uv+(size_t)row*pitch,sw);
  unsigned total_us=(unsigned)(sceKernelGetProcessTimeWide()-decode_begin);
  if(++d->avc_copy_count==1||d->avc_copy_count%30==0)console_logf("[video] AVC NV12 stages decode_us=%u copy_us=%u source=%ux%u",(unsigned)(copy_begin-decode_begin),(unsigned)(sceKernelGetProcessTimeWide()-copy_begin),sw,sh);
  if(id==L(&rx_identity)&&vf_video_fps()>15){if(total_us>1000000u/vf_video_fps())d->avc_slow_copy++;else d->avc_slow_copy=0;if(d->avc_slow_copy>=3){S(&avc_fps_limit,15);console_logf("[video] AVC adaptive fps=15 total_us=%u",total_us);}}
  d->last_show=now;
  return mailbox_put(p,sw,sh,g,id,VF_CODEC_H264,pic.info.matrixCoefficients==1||(pic.info.matrixCoefficients==2&&sh>=720),0,1);
 }
 unsigned char *p=malloc((size_t)w*h*4);if(!p)return 0;
 const unsigned char *src=(const unsigned char*)d->out+((size_t)d->source.top*pitch+d->source.left)*4;
 uint64_t copy_begin=sceKernelGetProcessTimeWide();
 uint8_t scratch[VF_SOURCE_W*4];
 vf_rgba_fit_cached(p,w*4,w,h,src,pitch*4,sw,sh,scratch,sizeof scratch);
 unsigned copy_us=(unsigned)(sceKernelGetProcessTimeWide()-copy_begin),total_us=(unsigned)(sceKernelGetProcessTimeWide()-decode_begin);
 d->avc_copy_count++;
 if(d->avc_copy_count==1||d->avc_copy_count%60==0)console_logf("[video] AVC stages decode_us=%u scale_us=%u output=%ux%u",(unsigned)(copy_begin-decode_begin),copy_us,w,h);
 if(d->hd){hd_adapt(d,id,total_us);}else if(id==L(&rx_identity)&&vf_video_quality()>=360&&vf_video_fps()>15){
  if(total_us>1000000u/vf_video_fps())d->avc_slow_copy++;else d->avc_slow_copy=0;
  if(d->avc_slow_copy>=3){S(&avc_fps_limit,15);console_logf("[video] AVC adaptive fps=15 total_us=%u",total_us);}
 }else d->avc_slow_copy=0;
 d->last_show=now;
 return mailbox_put(p,w,h,g,id,VF_CODEC_H264,0,0,0);
}
/* Worker owns codec state; render thread owns textures. */
static void soft_reset(vpx_codec_ctx_t *ctx,int *opened,vf_vp9_refs *refs){
 if(*opened)vpx_codec_destroy(ctx);
 memset(ctx,0,sizeof *ctx);memset(refs,0,sizeof *refs);*opened=0;
}
static void soft_publish(const vpx_image_t *im,int codec,unsigned g,unsigned id){
 unsigned w=im->d_w,h=im->d_h,cw=(w+1)/2,ch=(h+1)/2;size_t ybytes=(size_t)w*h,cbytes=(size_t)cw*ch;
 unsigned char *p=malloc(ybytes+2*cbytes);if(!p)return;
 for(unsigned y=0;y<h;y++)memcpy(p+(size_t)y*w,im->planes[0]+(size_t)y*im->stride[0],w);
 for(unsigned y=0;y<ch;y++){memcpy(p+ybytes+(size_t)y*cw,im->planes[1]+(size_t)y*im->stride[1],cw);memcpy(p+ybytes+cbytes+(size_t)y*cw,im->planes[2]+(size_t)y*im->stride[2],cw);}
 mailbox_put(p,w,h,g,id,codec,im->cs==VPX_CS_BT_709,im->range==VPX_CR_FULL_RANGE,0);
}
static int soft_worker(SceSize n,void *arg){
 (void)n;(void)arg;unsigned char *au=NULL;unsigned gen=~0u,frames=0,slow=0,vp9_window_n=0;uint64_t total=0,hd_retry=0,vp9_window_us=0;vf_video_pacer soft_pace={0};vf_cap_worker cap={0};int cap_tried=0;
 vpx_codec_ctx_t ctx={0};vf_vp9_refs refs={0};int opened=0,active_codec=0;decoder avc={.fb=-1,.ob=-1};vf_avc_params ps={0};vf_sps_size src={0};
 console_logf("[video] async decoder worker started");
 for(;;){
  if(!L(&watching)){if(cap.started)vf_cap_worker_stop(&cap);cap_tried=0;if(opened)soft_reset(&ctx,&opened,&refs);if(avc.lib||avc.dec||avc.fb>=0||avc.ob>=0)avc_release(&avc);free(au);au=NULL;gen=~0u;sceKernelDelayThread(10000);continue;}
  if(!au){au=malloc(VF_AU_MAX);if(!au){sceKernelDelayThread(50000);continue;}}
  unsigned g=gen,id=0;int codec=0;size_t len=take_au(au,&g,&codec,1,&id);
  if(g!=gen){soft_reset(&ctx,&opened,&refs);avc_release(&avc);memset(&ps,0,sizeof ps);memset(&src,0,sizeof src);gen=g;active_codec=0;frames=slow=vp9_window_n=0;total=hd_retry=vp9_window_us=0;memset(&soft_pace,0,sizeof soft_pace);}
  if(!len){sceKernelDelayThread(2000);continue;}
  if(g!=L(&epoch)||id!=L(&rx_identity))continue;
  if(codec==VF_CODEC_H264){
   vf_sps_size incoming={0};int sp=vf_au_sps(au,len,&incoming);
   if(sp<0){avc_release(&avc);memset(&ps,0,sizeof ps);memset(&src,0,sizeof src);continue;}
   if(sp>0&&(incoming.w<16||incoming.h<16))continue;
   avc_params_take(&ps,au,len);
   if(sp>0&&memcmp(&incoming,&src,sizeof src)){avc_release(&avc);src=incoming;hd_retry=0;unsigned big=(src.coded_w/16)*(src.coded_h/16)>3600u;S(&hd_source,big);if(big&&L(&mesh_mode))S(&quality,540);console_logf("[video] source width=%u height=%u",src.w,src.h);}
   if(!avc.dec&&src.w&&vf_au_has_idr(au,len)){if(hd_retry&&sceKernelGetProcessTimeWide()<hd_retry)continue;if(!ps.sn||!ps.pn){console_logf("[video] waiting for AVC parameter sets");continue;}if(sp<=0){len=avc_params_prepend(&ps,au,len);if(!len)continue;}if(!decoder_open(&avc,&src)){S(&avc_open_error,1);if(L(&hd_source))hd_retry=sceKernelGetProcessTimeWide()+8000000ull;avc_release(&avc);__atomic_add_fetch(&rx_decode_errors,1,__ATOMIC_RELAXED);console_logf("[video] decoder init failed");continue;}if(id==L(&rx_identity)){S(&avc_open_error,0);__atomic_add_fetch(&avc_opens,1,__ATOMIC_RELAXED);}}
   if(avc.dec&&avc.out){uint64_t t=sceKernelGetProcessTimeWide();int rc=avc_frame(&avc,au,len,g,id);unsigned us=(unsigned)(sceKernelGetProcessTimeWide()-t);frames++;if(rc<0){__atomic_add_fetch(&rx_decode_errors,1,__ATOMIC_RELAXED);console_logf("[video] decode rc=%d",rc);
    /* A rejected compressed picture can invalidate references. Reopen only at
     * a complete IDR with parameter sets, never feed the broken GOP repeatedly. */
    avc_release(&avc);if(lock_video()){if(g==L(&epoch)&&id==L(&rx_identity)&&L(&watching)){rx_need_key=1;pending_n=0;pending_head=0;if(assembler)vf_au_reset(assembler);free(mailbox.data);memset(&mailbox,0,sizeof mailbox);__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);console_logf("[video] AVC recovery requested IDR");}unlock_video();}}
    if(frames==1||frames%60==0)console_logf("[video] AVC worker frames=%u us=%u",frames,us);}
   continue;
  }
  int is9=codec==VF_CODEC_VP9;unsigned w=0,h=0;uint64_t begin=sceKernelGetProcessTimeWide();
  if(active_codec!=codec){soft_reset(&ctx,&opened,&refs);active_codec=codec;}
  vf_vp9_refs next=refs;int key=is9?vf_vp9_guard(au,len,&next,&w,&h):vf_vp8_key_size(au,len,&w,&h);
  if(key<0){console_logf("[video] async guard reject codec=%d bytes=%u epoch=%u",codec,(unsigned)len,g);goto recover;}
  if(!opened){
   if(!key)continue;
   if(is9&&!L(&mesh_mode)&&cap_core3&&!cap_tried){cap_tried=1;int ok=vf_cap_worker_start(&cap);console_logf("[video] VP9 dedicated CPU3=%d",ok);}
   vpx_codec_dec_cfg_t cfg={.threads=is9&&!cap.started?2:1,.w=w,.h=h};
   if(vpx_codec_dec_init(&ctx,is9?vpx_codec_vp9_dx():vpx_codec_vp8_dx(),&cfg,0)!=VPX_CODEC_OK){
    memset(&ctx,0,sizeof ctx);cfg.threads=1;
    if(vpx_codec_dec_init(&ctx,is9?vpx_codec_vp9_dx():vpx_codec_vp8_dx(),&cfg,0)!=VPX_CODEC_OK)goto recover;
   }
   if(is9){
#ifdef VPX_CTRL_VP9_DECODE_SET_ROW_MT
    int row=vpx_codec_control(&ctx,VP9D_SET_ROW_MT,1);
#else
    int row=-1;
#endif
#ifdef VPX_CTRL_VP9_SET_LOOP_FILTER_OPT
    int lf=vpx_codec_control(&ctx,VP9D_SET_LOOP_FILTER_OPT,1);
#else
    int lf=-1;
#endif
    console_logf("[video] VP9 row_mt=%d loop_filter_opt=%d",row,lf);
   }
   opened=1;console_logf("[video] async decoder ready codec=%d %ux%u threads=%u epoch=%u",codec,w,h,cfg.threads,g);
    if(is9)console_logf("[video] VP9 SIMD conversion NEON=%d libvpx=%s",VF_YUV_NEON,vpx_codec_version_str());
  }
  {int rc=is9?vf_cap_decode(&cap,&ctx,au,(unsigned)len):vpx_codec_decode(&ctx,au,(unsigned)len,NULL,0);if(rc!=VPX_CODEC_OK){console_logf("[video] async decode error=%d",rc);goto recover;}}
  __atomic_add_fetch(&rx_decoded,1,__ATOMIC_RELAXED);
  refs=next;
  {unsigned us=(unsigned)(sceKernelGetProcessTimeWide()-begin);frames++;total+=us;slow+=us>66667;
   if(frames==1||frames%60==0)console_logf("[video] async decoded=%u mean_us=%u slow=%u source=%ux%u epoch=%u",frames,(unsigned)(total/frames),slow,w,h,g);}
  if(is9&&w*h>640u*360u&&!L(&mesh_mode))S(&vp9_base_temporal,1);
  if(is9){
   vp9_window_us+=sceKernelGetProcessTimeWide()-begin;
   if(++vp9_window_n>=30){
    unsigned mean=(unsigned)(vp9_window_us/vp9_window_n),q=vf_video_quality(),fps=vf_video_fps();
    if(id==L(&rx_identity)&&g==L(&epoch)&&fps&&mean>1000000u/fps&&(int32_t)((unsigned)(sceKernelGetProcessTimeWide()/1000)-L(&manual_until_ms))>=0){
     if(q>240)S(&quality,240);else if(q>144)S(&quality,144);
     console_logf("[video] VP9 adaptive height=%u mean_us=%u",vf_video_quality(),mean);
    }
    vp9_window_us=0;vp9_window_n=0;
   }
  }
  {vpx_codec_iter_t iter=NULL;vpx_image_t *im;
   while((im=vpx_codec_get_frame(&ctx,&iter))){
    if(im->fmt!=VPX_IMG_FMT_I420||!(is9?vf_vp9_size_ok(im->d_w,im->d_h):vf_vp8_size_ok(im->d_w,im->d_h))||!im->planes[0]||!im->planes[1]||!im->planes[2]||im->stride[0]<(int)im->d_w||im->stride[1]<(int)((im->d_w+1)/2)||im->stride[2]<(int)((im->d_w+1)/2))goto recover;
    if(id!=L(&rx_identity)||!L(&watching))break;
    uint64_t t=sceKernelGetProcessTimeWide();
    if(!vf_video_pace(&soft_pace,t,vf_video_fps()))continue;
    soft_publish(im,codec,g,id);
   }
  }
  continue;
 recover:
  __atomic_add_fetch(&rx_decode_errors,1,__ATOMIC_RELAXED);
  soft_reset(&ctx,&opened,&refs);
  if(lock_video()){if(g==L(&epoch)&&id==L(&rx_identity)&&L(&watching)){rx_need_key=1;pending_n=0;pending_head=0;__atomic_add_fetch(&rx_drops,1,__ATOMIC_RELAXED);__atomic_add_fetch(&epoch,1,__ATOMIC_RELEASE);}unlock_video();}
 }
 return 0;
}
static int soft_present(decoder *d,vf_sps_size *source,unsigned id){
 soft_frame f={0};
 if(lock_video()){if(mailbox.data&&mailbox.id==id&&id==L(&rx_identity)&&L(&watching)){f=mailbox;memset(&mailbox,0,sizeof mailbox);}unlock_video();}
 if(!f.data)return 0;
 unsigned sw=f.w,sh=f.h,cw=(sw+1)/2,ch=(sh+1)/2;unsigned w=sw,h=sh;size_t ybytes=(size_t)sw*sh,cbytes=(size_t)cw*ch;
 const uint8_t *yp=f.data,*up=yp+ybytes,*vp=up+cbytes;
 int use_nv12=f.codec==VF_CODEC_VP9&&L(&prefer_nv12)&&!d->nv12_failed&&!f.full&&!(sw&1)&&!(sh&1);
 vita2d_wait_rendering_done();
 if(f.codec==VF_CODEC_H264&&f.packed_nv12){
  if(!d->tex||!d->nv12||d->w!=(int)sw||d->h!=(int)sh||d->bt709!=f.bt709){
   vita2d_texture *next=vf_nv12_create(sw,sh,f.bt709);
   if(!next){if(id==L(&rx_identity))S(&avc_nv12_disabled,1);console_logf("[video] AVC NV12 texture fallback");free(f.data);return 0;}
   decoder_free_tex(d);d->tex=next;d->nv12=1;d->w=sw;d->h=sh;d->bt709=f.bt709;console_logf("[video] AVC NV12 GPU active %ux%u",sw,sh);
  }
  uint8_t *dst=vita2d_texture_get_datap(d->tex);unsigned pitch=(sw+15)&~15u;
  for(unsigned row=0;row<sh;row++)memcpy(dst+(size_t)row*pitch,f.data+(size_t)row*sw,sw);
  for(unsigned row=0;row<sh/2;row++)memcpy(dst+(size_t)pitch*sh+(size_t)row*pitch,f.data+ybytes+(size_t)row*sw,sw);
  goto presented;
 }
 if(f.codec==VF_CODEC_H264){
  if(!d->tex||d->nv12||d->w!=(int)w||d->h!=(int)h){vita2d_texture *next=vita2d_create_empty_texture(w,h);if(!next){free(f.data);return 0;}decoder_free_tex(d);d->tex=next;d->w=w;d->h=h;}
  uint8_t *dst=vita2d_texture_get_datap(d->tex);unsigned stride=vita2d_texture_get_stride(d->tex);
  for(unsigned y=0;y<h;y++)memcpy(dst+(size_t)y*stride,f.data+(size_t)y*w*4,w*4);
  goto presented;
 }
 if(use_nv12){
  if(!d->tex||!d->nv12||d->w!=(int)sw||d->h!=(int)sh||d->bt709!=f.bt709){
   vita2d_texture *next=vf_nv12_create(sw,sh,f.bt709);
   if(next){decoder_free_tex(d);d->tex=next;d->nv12=1;d->w=sw;d->h=sh;d->bt709=f.bt709;console_logf("[video] async NV12 active %ux%u",sw,sh);}
   else {d->nv12_failed=1;use_nv12=0;console_logf("[video] async NV12 allocation failed; RGBA fallback");}
  }
  if(use_nv12&&d->tex){vf_yuv_nv12(vita2d_texture_get_datap(d->tex),(sw+15)&~15u,yp,sw,up,cw,vp,cw,sw,sh);goto presented;}
 }
 {unsigned q=vf_video_quality();if(q>360)q=360;
  if(!vf_video_fit_at(sw,sh,q,&w,&h)){free(f.data);return 0;}
  if(!d->tex||d->nv12||d->w!=(int)w||d->h!=(int)h){vita2d_texture *next=vita2d_create_empty_texture(w,h);if(!next){free(f.data);return 0;}decoder_free_tex(d);d->tex=next;d->w=w;d->h=h;}
  uint8_t *dst=vita2d_texture_get_datap(d->tex);unsigned stride=vita2d_texture_get_stride(d->tex);
  if(w==sw&&h==sh)vf_yuv_rgba_neon(dst,stride,yp,sw,up,cw,vp,cw,w,h);
  else for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){unsigned sy=y*sh/h,sx=x*sw/w;int u=up[(sy/2)*cw+sx/2]-128,v=vp[(sy/2)*cw+sx/2]-128;vf_yuv_pixel(dst+y*stride+x*4,yp[sy*sw+sx],409*v,-100*u-208*v,516*u);}
 }
 presented:__atomic_add_fetch(&rx_presented,1,__ATOMIC_RELAXED);if(!d->last_show)console_logf("[video] first picture presented codec=%d %ux%u nv12=%d epoch=%u",f.codec,sw,sh,d->nv12,f.gen);source->w=sw;source->h=sh;d->last_show=sceKernelGetProcessTimeWide();if(id==L(&rx_identity))S(&rx_last_output_ms,(unsigned)(d->last_show/1000));free(f.data);return 1;
}
/* Render-thread-owned grid decoder and one 160x120 local preview. The modal
 * always releases these first, so hardware AVC is never opened twice. */
static decoder grid_dec={.fb=-1,.ob=-1};
static vf_sps_size grid_source;
static unsigned grid_serial=~0u,grid_identity=~0u;
static char grid_sid[128];
static vita2d_texture *grid_local;
static unsigned char grid_yuv[PREVIEW_BYTES];
static uint64_t grid_retry,grid_quality_at;
static unsigned grid_drop_sample;
static void grid_reset_decoder(void){
 decoder_close(&grid_dec);grid_identity=~0u;grid_quality_at=0;grid_drop_sample=0;memset(&grid_source,0,sizeof grid_source);
}
void vf_video_grid_prepare(const char *sid,int visible){
 visible=visible&&L(&session)&&vf_native_voice_ready()&&!L(&modal_visible);
 if(!visible){
  int was=L(&grid_visible);S(&grid_visible,0);
  if(was||grid_sid[0]||grid_local){
   if(was)select_video(NULL);
   grid_sid[0]=0;grid_reset_decoder();if(grid_local){vita2d_wait_rendering_done();vita2d_free_texture(grid_local);grid_local=NULL;}grid_serial=~0u;grid_retry=0;
   if(lock_video()){drop_preview_locked();unlock_video();}
  }return;
 }
 S(&grid_visible,1);
 if(!sid)sid="";
 char current[128];vf_video_selected(current);
 uint64_t t=sceKernelGetProcessTimeWide();
 if(strcmp(grid_sid,sid)||strcmp(current,sid)){
  if(strcmp(grid_sid,sid)||t>=grid_retry){
   snprintf(grid_sid,sizeof grid_sid,"%s",sid);grid_reset_decoder();grid_retry=t+2000000ull;
   if(*sid){S(&quality,360);if(!select_video(sid))grid_sid[0]=0;}
   else select_video(NULL);
  }
 }
 if(grid_sid[0]&&L(&watching)){
   if(!grid_quality_at)grid_quality_at=t;
   if(t-grid_quality_at>=5000000ull){unsigned drops=L(&rx_drops);if(drops>=grid_drop_sample&&drops-grid_drop_sample>=12&&L(&rx_codec)==VF_CODEC_VP9)S(&quality,144);grid_drop_sample=drops;grid_quality_at=t;}
  unsigned id=L(&rx_identity);if(id!=grid_identity){decoder_close(&grid_dec);grid_identity=id;memset(&grid_source,0,sizeof grid_source);}
  soft_present(&grid_dec,&grid_source,grid_identity);
 }
 if(!L(&active)){if(grid_local){vita2d_wait_rendering_done();vita2d_free_texture(grid_local);grid_local=NULL;}grid_serial=~0u;return;}
 int changed=0;if(lock_video()){if(preview&&preview_serial!=grid_serial){memcpy(grid_yuv,preview,PREVIEW_BYTES);grid_serial=preview_serial;changed=1;}unlock_video();}
 if(changed){
  if(!grid_local)grid_local=vita2d_create_empty_texture(PW,PH);
  if(grid_local){vita2d_wait_rendering_done();unsigned char *dst=vita2d_texture_get_datap(grid_local);unsigned stride=vita2d_texture_get_stride(grid_local);
   for(unsigned y=0;y<PH;y++)for(unsigned x=0;x<PW;x++){
    unsigned sx=(L(&device)||!g_settings.camera_mirror)?x:PW-1-x;int c=(int)grid_yuv[y*PW+sx]-16,u=(int)grid_yuv[PY+(y/2)*(PW/2)+sx/2]-128,v=(int)grid_yuv[PY+PY/4+(y/2)*(PW/2)+sx/2]-128;if(c<0)c=0;
    int rgb[3]={(298*c+409*v+128)>>8,(298*c-100*u-208*v+128)>>8,(298*c+516*u+128)>>8};unsigned char *p=dst+y*stride+x*4;for(int k=0;k<3;k++)p[k]=(unsigned char)(rgb[k]<0?0:rgb[k]>255?255:rgb[k]);p[3]=255;
   }
  }
 }
}
int vf_video_grid_draw(int self,const char *sid,int x,int y,int w,int h){
 if(!L(&grid_visible)||!L(&session))return 0;
 vita2d_texture *tex=self?(L(&active)?grid_local:NULL):(sid&&*sid&&!strcmp(sid,grid_sid)&&grid_identity==L(&rx_identity)&&L(&watching)?grid_dec.tex:NULL);
 if(!tex)return 0;float tw=self?vita2d_texture_get_width(tex):grid_dec.w,th=self?vita2d_texture_get_height(tex):grid_dec.h;if(tw<=0||th<=0)return 0;
 float sc=w/tw;if(h/th<sc)sc=h/th;if(self)vita2d_draw_texture_scale(tex,x+(w-tw*sc)/2,y+(h-th*sc)/2,sc,sc);else decoder_draw(&grid_dec,x+(w-tw*sc)/2,y+(h-th*sc)/2,sc);return 1;
}

static void video_modal(const char *initial_uid,const char *initial_sid){
 vf_video_grid_prepare(NULL,0);S(&quality,360);
 if(!vf_native_voice_ready()||!L(&session))return;
 unsigned char *local=NULL;vita2d_texture *self_tex=NULL;
 decoder d={.fb=-1,.ob=-1};unsigned identity=~0u,shown=0,errors=0,last_shown=0,fps=0,local_serial=~0u;uint64_t sample=sceKernelGetProcessTimeWide();int blocked=0,sel=0,offset=0;vf_sps_size source={0};
 vf_video_list list;char focus_sid[128]="",name[80]="",av[40]="";unsigned drop_sample=L(&rx_drops);unsigned long long quality_at=sceKernelGetProcessTimeWide();
 S(&modal_visible,1);select_video(NULL);vf_video_snapshot(&list);
 int first=initial_sid?vf_video_find(&list,initial_sid):vf_video_find_user(&list,initial_uid);
 if(initial_sid&&first<0){S(&modal_visible,0);return;}
 uint64_t controls_at=sceKernelGetProcessTimeWide();int options=0,exit_view=0;
 if(first>=0&&select_video(list.items[first].sid)){snprintf(focus_sid,sizeof focus_sid,"%s",list.items[first].sid);sel=first;}
 else if(initial_sid){S(&modal_visible,0);console_logf("[video] selected track unavailable or allocation failed");return;}
 SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned prev=pad.buttons;int prev_touch=1;
 while(!exit_view&&L(&session)&&vf_native_voice_ready()){
  vf_video_snapshot(&list);int focused=focus_sid[0]&&L(&watching)&&!strcmp(focus_sid,list.selected);
  if(!focused&&focus_sid[0]){if(initial_sid)break;focus_sid[0]=0;decoder_close(&d);blocked=0;memset(&source,0,sizeof source);}
  if(sel>=(int)list.count)sel=list.count?(int)list.count-1:0;
  if(sel<0)sel=0;if(offset>sel)offset=sel;if(sel>=offset+6)offset=sel-5;
  SceCtrlData cur={0};sceCtrlPeekBufferPositive(0,&cur,1);unsigned press=cur.buttons&~prev;prev=cur.buttons;
  SceTouchData td={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&td,1)>0&&td.reportNum>0;
  uint64_t input_now=sceKernelGetProcessTimeWide();
  if(press)controls_at=input_now;
  if(touch&&!prev_touch){int x=td.report[0].x/2,y=td.report[0].y/2;
   int visible=vf_controls_visible(controls_at,input_now,options);controls_at=input_now;
   if(focused){
    if(visible&&options&&y>=410&&y<456&&x>=270&&x<690){
     if(x<410)press|=SCE_CTRL_DOWN;else if(x<550){int g=L(&stream_gain);if(g){S(&stream_previous_gain,g);S(&stream_gain,0);}else S(&stream_gain,L(&stream_previous_gain));}else press|=SCE_CTRL_UP;
    }else if(visible&&options&&y>=352&&y<410&&x>=270&&x<690){
     if(x>=270&&x<410)press|=SCE_CTRL_LTRIGGER;
     else if(x>=410&&x<550)press|=SCE_CTRL_RTRIGGER;
     else if(x>=550&&x<690)press|=SCE_CTRL_TRIANGLE;
    }else if(visible&&y>=468&&y<536&&x>=300&&x<660){
     int i=(x-300)/72;
     if(i==0)voice_set_muted(!vf_native_voice_muted());
     else if(i==1)voice_set_deafened(!vf_native_voice_deafened());
     else if(i==2)vf_video_camera_toggle();
     else if(i==3)options=!options;
     else if(i==4){voice_leave();exit_view=1;}
    }else if(visible&&x<78&&y<65)press|=SCE_CTRL_CIRCLE;
    else if(visible){options=0;controls_at=0;}
   }else if(y>=474){if(x<240)press|=SCE_CTRL_SQUARE;else if(x<480)press|=SCE_CTRL_TRIANGLE;else if(x<720)press|=focused?SCE_CTRL_CIRCLE:SCE_CTRL_CROSS;else press|=SCE_CTRL_CIRCLE;}
   else if(!focused&&y>=76&&y<442&&x>=24&&x<936){int row=(y-76)/61;if(row<6&&offset+row<(int)list.count){sel=offset+row;press|=SCE_CTRL_CROSS;}}
  }prev_touch=touch;
  if(focused&&(press&SCE_CTRL_START))options=!options;
  if(focused&&(press&SCE_CTRL_SELECT)){S(&prefer_nv12,!L(&prefer_nv12));d.nv12_failed=0;console_logf("[video] NV12 preference=%d",L(&prefer_nv12));}
  if(press&SCE_CTRL_CIRCLE){
   if(options){options=0;continue;}
   if(!focused||initial_sid)break;
   select_video(NULL);focus_sid[0]=0;focused=0;decoder_close(&d);blocked=0;memset(&source,0,sizeof source);
  }
  if(focused){
   if(press&SCE_CTRL_LTRIGGER){S(&avc_fps_limit,30);S(&quality,L(&quality)>480?480:L(&quality)>360?360:L(&quality)>240?240:144);quality_at=sceKernelGetProcessTimeWide();S(&manual_until_ms,(unsigned)(quality_at/1000)+15000);console_logf("[video] manual quality=%u fps=%u",vf_video_quality(),vf_video_fps());drop_sample=L(&rx_drops);}
   if(press&SCE_CTRL_RTRIGGER){unsigned q=vf_video_quality();S(&avc_fps_limit,30);S(&quality,q<240?240:q<360?360:L(&rx_codec)==VF_CODEC_H264?(q<480?480:540):360);quality_at=sceKernelGetProcessTimeWide();S(&manual_until_ms,(unsigned)(quality_at/1000)+15000);console_logf("[video] manual quality=%u fps=%u",vf_video_quality(),vf_video_fps());drop_sample=L(&rx_drops);}
   if(press&SCE_CTRL_UP){int v=L(&stream_gain);S(&stream_gain,v<190?v+10:200);S(&stream_previous_gain,L(&stream_gain));}
   if(press&SCE_CTRL_DOWN){int v=L(&stream_gain);if(v>0)S(&stream_previous_gain,v);S(&stream_gain,v>10?v-10:0);}
   if(sceKernelGetProcessTimeWide()-quality_at>=5000000ull&&(int32_t)((unsigned)(sceKernelGetProcessTimeWide()/1000)-L(&manual_until_ms))>=0){unsigned drops=L(&rx_drops);if(!L(&hd_source)&&drops>=drop_sample&&drops-drop_sample>=12){unsigned q=L(&quality);S(&quality,q>480?480:q>360?360:q>240?240:144);}drop_sample=drops;quality_at=sceKernelGetProcessTimeWide();}
  }
  if(press&SCE_CTRL_SQUARE)vf_video_camera_toggle();
  if(press&SCE_CTRL_TRIANGLE){S(&device,!L(&device));if(lock_video()){drop_preview_locked();unlock_video();}}
  if(!focused){
   if((press&SCE_CTRL_UP)&&sel>0)sel--;
   if((press&SCE_CTRL_DOWN)&&sel+1<(int)list.count)sel++;
   if(sel<offset)offset=sel;if(sel>=offset+6)offset=sel-5;
   if((press&SCE_CTRL_CROSS)&&list.count&&select_video(list.items[sel].sid)){snprintf(focus_sid,sizeof focus_sid,"%s",list.items[sel].sid);focused=1;blocked=0;}
  }
  if(focused){
   unsigned id=L(&rx_identity);if(id!=identity){decoder_close(&d);identity=id;memset(&source,0,sizeof source);}
   if(soft_present(&d,&source,identity))shown++;
  }
  /* Never retain a local texture when any remote camera/stream is advertised.
     Keep the physical camera and its encoder running independently. */
  int show_self=!focused&&vf_video_preview_allowed(&list,1,L(&wanted));
  if(!show_self){if(self_tex){vita2d_wait_rendering_done();vita2d_free_texture(self_tex);self_tex=NULL;}free(local);local=NULL;local_serial=~0u;}
  else{
   if(!local)local=malloc(PREVIEW_BYTES);
   int changed=0;
   if(local&&lock_video()){
    if(preview&&local_serial!=preview_serial){memcpy(local,preview,PREVIEW_BYTES);local_serial=preview_serial;changed=1;}
    unlock_video();
   }
   if(changed){
    if(!self_tex)self_tex=vita2d_create_empty_texture(PW,PH);
    if(self_tex){
     vita2d_wait_rendering_done();unsigned char *dst=vita2d_texture_get_datap(self_tex);unsigned stride=vita2d_texture_get_stride(self_tex);
     for(unsigned y=0;y<PH;y++)for(unsigned x=0;x<PW;x++){
      unsigned sx=(L(&device)||!g_settings.camera_mirror)?x:PW-1-x;int c=(int)local[y*PW+sx]-16,u=(int)local[PY+(y/2)*(PW/2)+sx/2]-128,v=(int)local[PY+PY/4+(y/2)*(PW/2)+sx/2]-128;if(c<0)c=0;
      int rgb[3]={(298*c+409*v+128)>>8,(298*c-100*u-208*v+128)>>8,(298*c+516*u+128)>>8};
      unsigned char *p=dst+y*stride+x*4;for(int k=0;k<3;k++)p[k]=(unsigned char)(rgb[k]<0?0:rgb[k]>255?255:rgb[k]);p[3]=255;
     }
    }
   }
  }
  vita2d_start_drawing();vita2d_clear_screen();ui_rect(0,0,960,544,COL_CHAT);
  if(focused&&L(&avc_open_error)&&!d.tex)ui_text_wrapped(40,235,FS_BODY,COL_WHITE,TR("Could not decode this source. Vita keeps audio active.","Não foi possível decodificar esta fonte. O Vita mantém o áudio ativo."),880,26);
  char title[96];snprintf(title,sizeof title,"%s | %up%u",TR("Live video","Vídeo ao vivo"),vf_video_quality(),vf_video_fps());
  if(!focused)ui_text_bold(16,10,FS_TITLE,COL_TEXT_BRIGHT,TR("Cameras and streams","Câmeras e transmissões"));
  if(focused){
   if(d.tex&&identity==L(&rx_identity)&&L(&watching)){float scale=960.0f/d.w;if(544.0f/d.h<scale)scale=544.0f/d.h;decoder_draw(&d,(960-d.w*scale)/2,(544-d.h*scale)/2,scale);}
   else ui_text_clip(24,220,FS_BODY,COL_TEXT_MUTED,blocked?TR("Unsupported video source","Fonte de vídeo incompatível"):TR("Waiting for selected video","Aguardando vídeo selecionado"),910);
  }else if(list.count){
   ui_text_clip(24,46,FS_SMALL,COL_TEXT_MUTED,TR("Select a screen share or camera. One video at a time.","Selecione uma transmissão ou câmera. Um vídeo por vez."),912);
   for(int i=offset;i<(int)list.count&&i<offset+6;i++){
    int y=76+(i-offset)*61;vf_video_item *it=&list.items[i];name[0]=av[0]=0;
    if(it->uid[0]){store_lock();store_user_identity(it->uid,name,av);store_unlock();}
    if(!name[0])snprintf(name,sizeof name,"%s %d",TR("Participant","Participante"),i+1);
    ui_rounded_rect(24,y,912,55,9,i==sel?COL_BLURPLE:COL_ELEVATED);
    ui_rounded_rect(36,y+10,58,35,7,COL_CHAT);ui_text_bold_clip(46,y+17,FS_TINY,COL_GREEN,it->source==3?"LIVE":"CAM",45);
    ui_text_bold_clip(112,y+8,FS_BODY,COL_TEXT_BRIGHT,name,620);
    ui_text_clip(112,y+30,FS_TINY,COL_TEXT_MUTED,it->source==3?TR("Screen share active","Transmissão ativa"):TR("Camera on","Câmera ligada"),620);
    ui_text_clip(786,y+18,FS_SMALL,COL_TEXT_BRIGHT,(it->source==3?TR("Watch stream >","Assistir live >"):TR("Watch >","Assistir >")),138);
   }
  }else if(self_tex){
   vita2d_draw_texture_scale(self_tex,240,68,3.0f,3.0f);
   ui_text_clip(24,438,FS_SMALL,COL_TEXT_MUTED,TR("Your local preview only","Somente sua prévia local"),912);
  }else{
   ui_text_clip(24,220,FS_BODY,COL_TEXT_MUTED,L(&wanted)?TR("Starting camera...","Iniciando câmera..."):TR("No remote cameras. Square: turn your camera on.","Nenhuma câmera remota. Quadrado: ligue sua câmera."),912);
  }
  uint64_t t=sceKernelGetProcessTimeWide();if(t-sample>=1000000){fps=(unsigned)((shown-last_shown)*1000000ull/(t-sample));last_shown=shown;sample=t;}
  char info[192];snprintf(info,sizeof info,"%s %up%u | %ux%u > %dx%d %u fps | L/R: quality | Up/Down: %d%%",L(&rx_codec)==VF_CODEC_VP9?"VP9":L(&rx_codec)==VF_CODEC_VP8?"VP8":L(&rx_codec)==VF_CODEC_H264?"H264":"?",vf_video_quality(),vf_video_fps(),source.w,source.h,d.w,d.h,fps,vf_video_stream_gain());
  if(!focused)ui_text_clip(16,454,FS_TINY,COL_TEXT_MUTED,info,930);
  const char *labels[]={L(&wanted)?TR("Square: Camera off","Quadrado: Desligar"):TR("Square: Camera on","Quadrado: Ligar"),TR("Triangle: Switch","Triângulo: Trocar"),focused?TR("Back to list","Voltar à lista"):TR("X: Watch","X: Assistir"),TR("O: Back","O: Voltar")};
  if(!focused){for(int i=0;i<4;i++){ui_rounded_rect(i*240+4,474,232,60,8,COL_ELEVATED);ui_text_clip(i*240+12,494,FS_SMALL,COL_TEXT_BRIGHT,labels[i],216);}}
  else if(vf_controls_visible(controls_at,t,options)){
   ui_rounded_rect(14,12,58,42,8,RGBA8(15,15,18,220));pi_draw(PI_CARET_LEFT,43,33,22,COL_WHITE);
   ui_rounded_rect(82,12,360,42,8,RGBA8(15,15,18,220));char head[128];snprintf(head,sizeof head,"%s | %u FPS | %s %d%%",title,fps,TR("Stream","Live"),vf_video_stream_gain());ui_text_clip(94,23,FS_SMALL,COL_WHITE,head,336);
   ui_rounded_rect(292,463,376,76,15,VF_CALL_PANEL);
   const phosphor_icon icons[]={vf_native_voice_muted()?PI_MICROPHONE_SLASH:PI_MICROPHONE,vf_native_voice_deafened()?PI_SPEAKER_SLASH:PI_SPEAKER_HIGH,PI_CAMERA,PI_LIST,PI_PHONE_DISCONNECT};
   for(int i=0;i<5;i++){int x=300+i*72,muted=(i==0&&vf_native_voice_muted())||(i==1&&vf_native_voice_deafened());unsigned fg=vf_call_button_fg(i==4,muted);ui_rounded_rect(x+4,474,64,52,10,vf_call_button_bg(i==4,muted));if(i==3){for(int j=0;j<3;j++)vita2d_draw_fill_circle(x+24+j*12,500,3,fg);}else pi_draw(icons[i],x+36,500,25,fg);if(i==2&&!L(&wanted)){vita2d_draw_line(x+24,488,x+48,512,VF_CALL_NORMAL_BG);vita2d_draw_line(x+23,489,x+47,513,fg);}}
   if(options){ui_rounded_rect(260,328,440,128,10,RGBA8(15,15,18,235));ui_text_clip(273,338,FS_SMALL,COL_WHITE,info,415);
    const char *opts[]={TR("Quality -","Qualidade -"),TR("Quality +","Qualidade +"),TR("Switch camera","Trocar câmera")};
    for(int i=0;i<3;i++){int x=270+i*140;ui_rounded_rect(x,360,132,44,8,COL_ELEVATED);ui_text_clip(x+9,373,FS_SMALL,COL_WHITE,opts[i],114);}
    char volume[64];snprintf(volume,sizeof volume,L(&stream_gain)?TR("Mute (%d%%)","Mutar (%d%%)"):TR("Unmute","Desmutar"),L(&stream_gain));
    const char *audio_opts[]={TR("Stream -","Volume -"),volume,TR("Stream +","Volume +")};
    for(int i=0;i<3;i++){int x=270+i*140;ui_rounded_rect(x,410,132,40,8,i==1&&!L(&stream_gain)?COL_RED:COL_ELEVATED);ui_text_clip(x+9,421,FS_SMALL,COL_WHITE,audio_opts[i],114);}}
  }
  vita2d_end_drawing();vita2d_swap_buffers();sceDisplayWaitVblankStart();
 }
 S(&modal_visible,0);select_video(NULL);if(lock_video()){drop_preview_locked();unlock_video();}
 decoder_close(&d);vita2d_wait_rendering_done();if(self_tex)vita2d_free_texture(self_tex);free(local);
 console_logf("[video] viewer end frames=%u drops=%u errors=%u packets=%u access_units=%u",shown,L(&rx_drops),errors+L(&rx_decode_errors),L(&rx_packets),L(&rx_frames));
}
void vf_video_modal(void){video_modal(NULL,NULL);}
void vf_video_modal_user(const char *uid){char copy[24]={0};if(uid)snprintf(copy,sizeof copy,"%s",uid);video_modal(copy,NULL);}
void vf_video_modal_sid(const char *sid){char copy[128]={0};if(sid)snprintf(copy,sizeof copy,"%s",sid);video_modal(NULL,copy);}
