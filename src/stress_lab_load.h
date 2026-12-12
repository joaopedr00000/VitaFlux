/* Offline concurrent load drivers for the independent Video Lab.
 * Synthetic transport and notification model; NOT production gateway or real camera. */
#pragma once
#include <jansson.h>
#include <opus/opus.h>
#include "voice_dsp.h"
#define MINIH264_IMPLEMENTATION
#define H264E_SVC_API 0
#define H264E_MAX_THREADS 0
#include "minih264e.h"
enum { SL_CAMERA=1, SL_VOICE=2, SL_MESSAGES=4, SL_NOTICES=8, SL_ALL=15 };
typedef struct {
 unsigned mask;
 uint64_t started_at;
 volatile int stop;
 SceUID tid[4];
 unsigned work[4], errors[4], late[4];
 uint64_t busy[4], max[4];
 uint64_t cpu_busy[3],cpu_span[3];
 unsigned samples;
 int user_min,cdram_min,user_start,cdram_start;
} sl_state;
static sl_state sl;
static int sl_stop(void){return __atomic_load_n(&sl.stop,__ATOMIC_ACQUIRE);}
static void sl_record(unsigned i,uint64_t a,unsigned budget,int ok){
 uint64_t dt=tick()-a;sl.work[i]++;sl.busy[i]+=dt;
 if(dt>sl.max[i])sl.max[i]=dt;
 if(dt>budget)sl.late[i]++;
 if(!ok)sl.errors[i]++;
}
static void sl_wait(uint64_t *due,unsigned period){
 *due+=period;uint64_t now=tick();
 if(*due>now)sceKernelDelayThread((unsigned)(*due-now));
 else if(now-*due>period)*due=now;
}
static int sl_camera(SceSize argc,void *arg){
 (void)argc;(void)arg;
 enum{W=320,H=240,Y=W*H};int ep=0,sp=0;
 unsigned char *raw=malloc(Y+Y/2);H264E_persist_t *enc=NULL;H264E_scratch_t *scratch=NULL;
 H264E_create_param_t cfg={0};cfg.width=W;cfg.height=H;cfg.gop=15;cfg.const_input_flag=1;cfg.enableNEON=1;cfg.vbv_size_bytes=30000;
 if(!raw||H264E_sizeof(&cfg,&ep,&sp)||ep<=0||sp<=0)goto fail;
 enc=malloc((size_t)ep);scratch=malloc((size_t)sp);if(!enc||!scratch||H264E_init(enc,&cfg))goto fail;
 H264E_io_yuv_t yuv={{raw,raw+Y,raw+Y+Y/4},{W,W/2,W/2}};
 uint64_t due=tick();unsigned f=0;
 while(!sl_stop()){
  uint64_t a=tick();
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)
   raw[y*W+x]=(unsigned char)(16+((x*3+y*5+((x+f*7)^(y+f*3)))%220));
  memset(raw+Y,96+(f%64),Y/4);memset(raw+Y+Y/4,160-(f%64),Y/4);
  H264E_run_param_t run={0};run.encode_speed=H264E_SPEED_FASTEST;run.desired_frame_bytes=1800;run.qp_min=22;run.qp_max=48;
  unsigned char *coded=NULL;int n=0;int rc=H264E_encode(enc,scratch,&run,&yuv,&coded,&n);
  sl_record(0,a,66667,!rc&&coded&&n>0&&n<=256*1024);f++;
  sl_wait(&due,66667);
 }
 goto done;
fail: sl.errors[0]++;
done: free(raw);free(enc);free(scratch);return 0;
}
static int sl_voice(SceSize argc,void *arg){
 (void)argc;(void)arg;int err=0;OpusEncoder *enc=opus_encoder_create(16000,1,OPUS_APPLICATION_VOIP,&err);
 OpusDecoder *dec[3]={NULL,NULL,NULL};vf_dsp dsp={0};int dsp_ok=0;
 if(!enc||err!=OPUS_OK)goto fail;
 opus_encoder_ctl(enc,OPUS_SET_BITRATE(24000));
 for(unsigned i=0;i<3;i++){dec[i]=opus_decoder_create(16000,1,&err);if(!dec[i]||err!=OPUS_OK)goto fail;}
 dsp_ok=vf_dsp_open(&dsp);if(!dsp_ok)goto fail;
 int16_t pcm[320],far[320]={0},out[320];unsigned char packet[512];uint32_t rng=1;uint64_t due=tick();
 while(!sl_stop()){
  uint64_t a=tick();int ok=1;
  for(unsigned i=0;i<320;i++){rng=rng*1664525u+1013904223u;pcm[i]=(int16_t)((int)(rng>>20)-2048+far[i]/4);}
  vf_dsp_process(&dsp,pcm,far,1,1);
  int n=opus_encode(enc,pcm,320,packet,sizeof packet);memset(far,0,sizeof far);
  if(n<=0)ok=0;else for(unsigned j=0;j<3;j++){
   int samples=opus_decode(dec[j],packet,n,out,320,0);if(samples!=320){ok=0;continue;}
   for(unsigned i=0;i<320;i++)far[i]+=(int16_t)(out[i]/3);
  }
  sl_record(1,a,20000,ok);sl_wait(&due,20000);
 }
 goto done;
fail: sl.errors[1]++;
done: if(dsp_ok)vf_dsp_close(&dsp);for(unsigned i=0;i<3;i++)if(dec[i])opus_decoder_destroy(dec[i]);if(enc)opus_encoder_destroy(enc);return 0;
}
/* Same synthetic event rate for every profile; this models bounded cache work,
 * NOT store_push_message, real unread semantics or Gateway parsing/dispatch. */
typedef struct {char id[24],body[512];} sl_msg;
static int sl_events(SceSize argc,void *arg){
 (void)argc;(void)arg;sl_msg *history=NULL;unsigned f=0;uint64_t due=tick();
 if(sl.mask&SL_MESSAGES){history=calloc(256,sizeof *history);if(!history){sl.errors[2]++;return 0;}}
 volatile unsigned notice_digest=0;
 while(!sl_stop()){
  for(unsigned j=0;j<5&&!sl_stop();j++,f++){
   char wire[1024];unsigned dm=f%3==0;unsigned ch=dm?20+f%8:100+f%64;
   int n=snprintf(wire,sizeof wire,"{\"op\":0,\"t\":\"MESSAGE_CREATE\",\"s\":%u,\"d\":{\"id\":\"%u\",\"channel_id\":\"%u\",\"author\":{\"id\":\"%u\",\"username\":\"lab\"},\"content\":\"Offline synthetic message with repeated text, emoji and notification load %u\",\"mentions\":[],\"attachments\":[]}}",f,100000+f,ch,1000+f%30,f);
   if(history){
    uint64_t a=tick();int ok=0;
    json_t *root=n>0&&(size_t)n<sizeof wire?json_loadb(wire,(size_t)n,JSON_REJECT_DUPLICATES,NULL):NULL;
    if(root){json_t *d=json_object_get(root,"d");const char *id=json_string_value(json_object_get(d,"id")),*body=json_string_value(json_object_get(d,"content"));
     if(id&&body){sl_msg *m=&history[f%256];snprintf(m->id,sizeof m->id,"%s",id);snprintf(m->body,sizeof m->body,"%s",body);ok=1;}json_decref(root);}
    sl_record(2,a,20000,ok);
   }
   if((sl.mask&SL_NOTICES)&&dm){
    uint64_t a=tick();char banner[128];snprintf(banner,sizeof banner,"DM %u: synthetic notification %u",ch,f);
    for(unsigned k=0;banner[k];k++)notice_digest=notice_digest*33u+(unsigned char)banner[k];
    sl_record(3,a,20000,1);
   }
  }
  sl_wait(&due,100000);
 }
 (void)notice_digest;free(history);return 0;
}
static void sl_memory(void){
 SceKernelFreeMemorySizeInfo m={0};m.size=sizeof m;
 if(sceKernelGetFreeMemorySize(&m)>=0){if(sl.user_min<0||m.size_user<sl.user_min)sl.user_min=m.size_user;if(sl.cdram_min<0||m.size_cdram<sl.cdram_min)sl.cdram_min=m.size_cdram;}
}
static int sl_monitor(SceSize argc,void *arg){
 (void)argc;(void)arg;uint64_t prev=0,old[3]={0};
 while(!sl_stop()){
  uint64_t now=sceKernelGetSystemTimeWide();SceKernelSystemInfo s={0};s.size=sizeof s;
  if(sceKernelGetSystemInfo(&s)>=0){
   for(unsigned i=0;i<3;i++){uint64_t idle=0;memcpy(&idle,&s.cpuInfo[i].idleClock,sizeof idle);
    if(prev&&idle>=old[i]&&idle-old[i]<=now-prev){sl.cpu_span[i]+=now-prev;sl.cpu_busy[i]+=now-prev-(idle-old[i]);}old[i]=idle;}
   prev=now;
  }else prev=0;
  sl_memory();sl.samples++;sceKernelDelayThread(250000);
 }
 return 0;
}
static int sl_start(unsigned mask){
 memset(&sl,0,sizeof sl);sl.mask=mask;sl.user_min=sl.cdram_min=-1;
 for(unsigned i=0;i<4;i++)sl.tid[i]=-1;
 sl_memory();sl.user_start=sl.user_min;sl.cdram_start=sl.cdram_min;sl.started_at=tick();
 int (*fn[])(SceSize,void *)={sl_camera,sl_voice,sl_events,sl_monitor};
 const char *names[]={"sl_camera","sl_voice","sl_events","sl_monitor"};
 unsigned enabled[]={mask&SL_CAMERA,mask&SL_VOICE,1,1};
 for(unsigned i=0;i<4;i++)if(enabled[i]){
  SceUID t=sceKernelCreateThread(names[i],fn[i],i==1?0x80:0x90,i==0?0x40000:0x20000,0,SCE_KERNEL_CPU_MASK_USER_0|SCE_KERNEL_CPU_MASK_USER_1|SCE_KERNEL_CPU_MASK_USER_2,NULL);
  if(t<0)return 0;
  if(sceKernelStartThread(t,0,NULL)<0){sceKernelDeleteThread(t);return 0;}
  sl.tid[i]=t;
 }
 return 1;
}
static int sl_end(int valid){
 uint64_t elapsed=tick()-sl.started_at;
 __atomic_store_n(&sl.stop,1,__ATOMIC_RELEASE);
 for(unsigned i=0;i<4;i++)if(sl.tid[i]>=0){sceKernelWaitThreadEnd(sl.tid[i],NULL,NULL);sceKernelDeleteThread(sl.tid[i]);}
 for(unsigned i=0;i<4;i++)if((sl.mask&(1u<<i))&&(!sl.work[i]||sl.errors[i]))valid=0;
 fprintf(lab_log,"stress_end mask=%u valid=%d samples=%u elapsed_us=%llu free_user_start=%d free_user_min=%d free_cdram_start=%d free_cdram_min=%d",sl.mask,valid,sl.samples,(unsigned long long)elapsed,sl.user_start,sl.user_min,sl.cdram_start,sl.cdram_min);
 for(unsigned i=0;i<3;i++)fprintf(lab_log," cpu%u_pct=%.2f",i,sl.cpu_span[i]?100.0*sl.cpu_busy[i]/sl.cpu_span[i]:-1.0);
 fputc('\n',lab_log);
 const char *names[]={"camera","voice","message_model","notice_model"};
 for(unsigned i=0;i<4;i++)fprintf(lab_log,"stress_worker name=%s ops=%u errors=%u late=%u mean_us=%llu max_us=%llu\n",names[i],sl.work[i],sl.errors[i],sl.late[i],(unsigned long long)(sl.work[i]?sl.busy[i]/sl.work[i]:0),(unsigned long long)sl.max[i]);
 return valid;
}
