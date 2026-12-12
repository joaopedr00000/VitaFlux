/* Independent offline benchmark; no account, network, microphone or updater. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <vita2d.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vp8dx.h>
#include "video_yuv.h"
#include "video_nv12_vita.h"
#include "video_vp9.h"
#include "cap_cpu.h"
#ifndef VF_BUILD_ID
#define VF_BUILD_ID "unknown"
#endif
#ifdef VF_STRESS_LAB
#define LAB "VitaFluxer Full Stress Lab 0.1"
#define LAB_DIR "VFSTRESS-01"
#define LAB_FILE "stress-01"
#else
#define LAB "VitaFluxer Video Lab 1.1"
#define LAB_DIR "VFVIDEO-11"
#define LAB_FILE "video-11"
#endif
#define N 120
#define MAX_AU (2u*1024u*1024u)
static FILE *lab_log;
#include "video_lab_avc.h"
static vita2d_pgf *font;
static char path[128];
static uint64_t tick(void){return sceKernelGetProcessTimeWide();}
#ifdef VF_STRESS_LAB
#include "stress_lab_load.h"
#endif
static unsigned buttons(void){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return p.buttons;}
static int stopped(void){return !!(buttons()&SCE_CTRL_CIRCLE);}
static int sync_log(void){return fflush(lab_log)==0&&!ferror(lab_log)&&sceIoSync("ux0:",0)>=0;}
static int reserve(void){
 sceIoMkdir("ux0:data",0777);sceIoMkdir("ux0:data/" LAB_DIR,0777);
 for(unsigned i=1;i<10000;i++){char dir[80];SceIoStat st={0};snprintf(dir,sizeof dir,"ux0:data/" LAB_DIR "/run-%04u",i);
  if(sceIoMkdir(dir,0777)>=0){snprintf(path,sizeof path,"%s/" LAB_FILE "-%04u.txt",dir,i);return 1;}if(sceIoGetstat(dir,&st)<0)return 0;}
 return 0;
}
static int verify(const char *footer){FILE *f=fopen(path,"r");if(!f)return 0;char line[1024];int ok=fgets(line,sizeof line,f)&&strstr(line,LAB " build=" VF_BUILD_ID),found=!footer;while(fgets(line,sizeof line,f))if(footer&&!strcmp(line,footer))found=1;ok=ok&&found&&!ferror(f);if(fclose(f))ok=0;return ok;}
static void screen(const char *a,const char *b,const char *c){
 vita2d_start_drawing();vita2d_clear_screen();
 if(font){vita2d_pgf_draw_text(font,24,55,RGBA8(255,255,255,255),1.3f,LAB " | " VF_BUILD_ID);
 vita2d_pgf_draw_text(font,24,125,RGBA8(220,220,220,255),1,a);vita2d_pgf_draw_text(font,24,185,RGBA8(220,220,220,255),1,b);vita2d_pgf_draw_text(font,24,245,RGBA8(220,220,220,255),1,c);vita2d_pgf_draw_text(font,24,350,RGBA8(170,220,255,255),0.9f,path);}
 vita2d_end_drawing();vita2d_swap_buffers();vita2d_wait_rendering_done();
}
static uint32_t le(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int cmp(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
typedef struct {uint64_t sum,max,v[N];unsigned n;} metric;
static void add(metric *m,uint64_t v){if(m->n<N){m->v[m->n++]=v;m->sum+=v;if(v>m->max)m->max=v;}}
static uint64_t pct(metric *m,unsigned p){return m->n?m->v[(m->n*p+99)/100-1]:0;}
static void stats(const char *name,metric *m){
 qsort(m->v,m->n,sizeof m->v[0],cmp);
 fprintf(lab_log,"metric=%s samples=%u mean_us=%" PRIu64 " p50_us=%" PRIu64 " p95_us=%" PRIu64 " p99_us=%" PRIu64 " max_us=%" PRIu64 "\n",name,m->n,m->n?m->sum/m->n:0,pct(m,50),pct(m,95),pct(m,99),m->max);
}
static void memory(const char *tag){SceKernelFreeMemorySizeInfo i={.size=sizeof i};if(sceKernelGetFreeMemorySize(&i)>=0)fprintf(lab_log,"memory=%s user=%d cdram=%d phycont=%d\n",tag,i.size_user,i.size_cdram,i.size_phycont);}
enum {DEC,RGBA,PLANAR_NV12,PLANAR_DIRECT,VPX_DEC,VPX_RGBA,VPX_NV12};
static const char *mode_names[]={"avc_decode","avc_rgba_cached_gpu","avc_planar_nv12_gpu","avc_planar_direct_gpu","vpx_decode","vpx_neon_rgba_gpu","vpx_nv12_gpu"};
static const char *clips[]={"avc1080motion15","avc1080motion30","avc1080detail30","avc720motion30","avc540motion30","avc480motion30","avc360motion30","vp9360motion30","vp9480motion30","vp9540detail30","vp8360motion30"};
typedef struct {unsigned clip,mode,height,fps,threads,core3,pace,jitter;} test;
static void draw(vita2d_texture *t,int nv,unsigned w,unsigned h,int bt,unsigned vw,unsigned vh){
 float sc=(float)vw/w;if((float)vh/h<sc)sc=(float)vh/h;
 float x=(960-w*sc)/2,y=(544-h*sc)/2;
 vita2d_start_drawing();vita2d_clear_screen();
 if(nv)vf_nv12_draw(t,w,h,bt,x,y,sc);else vita2d_draw_texture_part_scale(t,x,y,0,0,(float)w,(float)h,sc,sc);
 vita2d_end_drawing();vita2d_swap_buffers();vita2d_wait_rendering_done();
}
static int run(test t){
 char file[128];snprintf(file,sizeof file,"app0:data/video-lab/%s.vfl",clips[t.clip]);
 fprintf(lab_log,"begin clip=%s mode=%s height=%u target_fps=%u threads=%u cpu3=%u paced=%u jitter=%u cpu_mhz=%d\n",clips[t.clip],mode_names[t.mode],t.height,t.fps,t.threads,t.core3,t.pace,t.jitter,scePowerGetArmClockFrequency());memory("before");if(!sync_log())return -2;
 FILE *in=fopen(file,"rb");uint8_t header[24],len[4];uint8_t *au=malloc(MAX_AU),*small=NULL;unsigned codec=0,sw=0,sh=0,rate=0,w=0,h=0;
 decoder d={.fb=-1,.ob=-1};vf_sps_size src={0};vpx_codec_ctx_t vp={0};vf_cap_worker worker={0};int vp_open=0,mapped=0,errors=0,abort=0,unsupported=0,rc=0;
 vita2d_texture *tex=NULL,direct={0};int nv=t.mode==PLANAR_NV12||t.mode==VPX_NV12;
 metric decode={0},prep={0},gpu={0},service={0},lateness={0},local={0};unsigned inputs=0,decoded=0,shown=0,miss=0,checksum=0;
 uint64_t start=0,first=0,first_decode=0,open_us=0,elapsed=0;
 if(!in||!au||fread(header,1,24,in)!=24||memcmp(header,"VFL1",4)){errors++;goto done;}
 codec=le(header+4);sw=le(header+8);sh=le(header+12);rate=le(header+16);
 if(le(header+20)!=N||(rate!=15&&rate!=30)||!vf_video_fit_at(sw,sh,t.height,&w,&h)||codec<1||codec>3){errors++;goto done;}
 if(nv){w&=~1u;h&=~1u;}if(!w||!h){errors++;goto done;}
 if(codec!=1){
  uint64_t a=tick();vpx_codec_dec_cfg_t cfg={.threads=t.threads,.w=sw,.h=sh};
  if(vpx_codec_dec_init(&vp,codec==2?vpx_codec_vp9_dx():vpx_codec_vp8_dx(),&cfg,0)!=VPX_CODEC_OK){errors++;goto done;}vp_open=1;
#ifdef VPX_CTRL_VP9_DECODE_SET_ROW_MT
  if(codec==2)fprintf(lab_log,"vpx_row_mt_rc=%d\n",vpx_codec_control(&vp,VP9D_SET_ROW_MT,1));
#endif
  if(t.core3&&!vf_cap_worker_start(&worker)){unsupported=1;goto done;}open_us=tick()-a;
 }
 if(t.mode==RGBA||t.mode==VPX_RGBA){tex=vita2d_create_empty_texture(w,h);if(!tex){errors++;goto done;}}
 if(nv){tex=vf_nv12_create(w,h,codec==1);small=malloc((size_t)w*h*3/2);if(!tex||!small){errors++;goto done;}}
 start=tick();
 for(unsigned i=0;i<N;i++){
  if(stopped()){abort=1;break;}
  if(fread(len,1,4,in)!=4){errors++;break;}unsigned n=le(len);if(!n||n>MAX_AU||fread(au,1,n,in)!=n){errors++;break;}
  uint64_t due=start+(uint64_t)i*1000000/rate;
  if(t.pace&&t.jitter&&i)due+=(i%5==0?12000:i%3==0?6000:0);
  if(t.pace){for(;;){uint64_t current=tick();if(current>=due)break;uint64_t remain=due-current;if(remain>1000)sceKernelDelayThread((unsigned)(remain>5000?5000:remain));if(stopped()){abort=1;break;}}if(abort)break;}
  uint64_t ready=tick();if(!t.pace)due=ready;add(&lateness,ready>due?ready-due:0);
  uint64_t a=tick();int out=0,bt=codec==1;const uint8_t *yp=NULL,*up=NULL,*vpix=NULL,*rgba=NULL;unsigned pitch=0,ys=0,us=0,vs=0,ph=0;
  if(codec==1){
   if(!d.dec){if(vf_au_sps(au,n,&src)!=1){errors++;break;}uint64_t op=tick();if(!decoder_open(&d,&src)){errors++;break;}open_us=tick()-op;
    if((t.mode==PLANAR_NV12||t.mode==PLANAR_DIRECT)&&(!d.hd||src.coded_w%32)){unsupported=1;break;}
    if(t.mode==PLANAR_DIRECT){
     unsigned bytes=(src.coded_w*src.coded_h*4+4095u)&~4095u;
     rc=sceGxmMapMemory(d.out,bytes,SCE_GXM_MEMORY_ATTRIB_READ);fprintf(lab_log,"direct_map rc=%d bytes=%u\n",rc,bytes);if(rc<0){unsupported=1;break;}mapped=1;
    }
   }
   int planar=t.mode==PLANAR_NV12||t.mode==PLANAR_DIRECT;
   SceAvcdecAu u={0};u.es.pBuf=au;u.es.size=n;u.pts.upper=u.pts.lower=u.dts.upper=u.dts.lower=0xffffffffu;
   SceAvcdecPicture pic={0},*pp=&pic;SceAvcdecArrayPicture arr={0};arr.numOfElm=1;arr.pPicture=&pp;
   pic.size=sizeof pic;pic.frame.pixelType=planar?SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER:SCE_AVCDEC_PIXELFORMAT_RGBA8888;
   pic.frame.framePitch=pic.frame.frameWidth=src.coded_w;pic.frame.frameHeight=src.coded_h;pic.frame.opt.rgba.alpha=255;pic.frame.pPicture[0]=d.out;
   if(planar)pic.frame.pPicture[1]=(uint8_t*)d.out+(size_t)src.coded_w*src.coded_h;
   a=tick();rc=d.hd?hd_decode(&d,&u,&arr):sceAvcdecDecode(&d.ctrl,&u,&arr);
   if(rc<0){fprintf(lab_log,"decode_error=%d input=%u\n",rc,i);errors++;break;}
   out=arr.numOfOutput!=0;
   if(out){pitch=pic.frame.framePitch;ph=pic.frame.verticalSize;bt=pic.info.matrixCoefficients==1||(pic.info.matrixCoefficients==2&&sh>=720);
    if(!decoded)fprintf(lab_log,"first_output input=%u requested_format=%u returned_format=%u pitch=%u frame=%ux%u picture=%ux%u full_range=%u matrix=%u sps=%ux%u crop=%u,%u\n",i,(unsigned)(planar?SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER:SCE_AVCDEC_PIXELFORMAT_RGBA8888),(unsigned)pic.frame.pixelType,pitch,(unsigned)pic.frame.frameWidth,(unsigned)pic.frame.frameHeight,(unsigned)pic.frame.horizontalSize,ph,(unsigned)pic.info.videoFullRangeFlag,(unsigned)pic.info.matrixCoefficients,src.coded_w,src.coded_h,src.left,src.top);
    if(pitch!=src.coded_w||src.left+sw>pitch||src.top+sh>src.coded_h){fprintf(lab_log,"output_rejected=geometry\n");errors++;break;}
    if(planar){if(ph<src.top+sh||ph>src.coded_h||(ph&1)){fprintf(lab_log,"output_rejected=planar_height height=%u\n",ph);errors++;break;}
     if(pic.info.videoFullRangeFlag){fprintf(lab_log,"output_rejected=full_range flag=%u\n",(unsigned)pic.info.videoFullRangeFlag);errors++;break;}
     if(pic.frame.pixelType!=SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER){fprintf(lab_log,"output_rejected=planar_format format=%u\n",(unsigned)pic.frame.pixelType);errors++;break;}
     yp=(uint8_t*)d.out+(size_t)src.top*pitch+src.left;up=(uint8_t*)d.out+(size_t)pitch*ph+(size_t)(src.top/2)*(pitch/2)+src.left/2;vpix=up+(size_t)pitch*ph/4;ys=pitch;us=vs=pitch/2;
    }else rgba=(uint8_t*)d.out+((size_t)src.top*pitch+src.left)*4;
   }
  }else{
   rc=vf_cap_decode(&worker,&vp,au,n);if(rc!=VPX_CODEC_OK){errors++;break;}
   vpx_codec_iter_t it=NULL;vpx_image_t *im=vpx_codec_get_frame(&vp,&it);
   if(im){if(im->fmt!=VPX_IMG_FMT_I420||im->d_w!=sw||im->d_h!=sh){errors++;break;}out=1;yp=im->planes[0];up=im->planes[1];vpix=im->planes[2];ys=im->stride[0];us=im->stride[1];vs=im->stride[2];}
  }
  uint64_t b=tick();inputs++;add(&decode,b-a);
  if(out){
   decoded++;if(!first_decode)first_decode=b-start;
   /* Preserve all compressed inputs, reduce only presentation frequency. */
   unsigned present=(decoded-1)%((rate>t.fps)?2:1)==0;
   if(t.mode==DEC||t.mode==VPX_DEC){checksum=checksum*33u+(rgba?rgba[0]:yp?yp[0]:0);}
   else if(present){
    if(t.mode==RGBA){uint8_t scratch[VF_SOURCE_W*4];vf_rgba_fit_cached(vita2d_texture_get_datap(tex),vita2d_texture_get_stride(tex),w,h,rgba,pitch*4,sw,sh,scratch,sizeof scratch);}
    else if(t.mode==PLANAR_NV12){
     vf_i420_scale_nv12(small,w,h,yp,up,vpix,pitch,sw,sh);uint8_t *dst=vita2d_texture_get_datap(tex);unsigned dp=(w+15)&~15u;
     for(unsigned row=0;row<h;row++)memcpy(dst+(size_t)row*dp,small+(size_t)row*w,w);
     for(unsigned row=0;row<h/2;row++)memcpy(dst+(size_t)dp*h+(size_t)row*dp,small+(size_t)w*h+(size_t)row*w,w);
    }else if(t.mode==PLANAR_DIRECT){
     rc=sceGxmTextureInitLinear(&direct.gxm_tex,d.out,SCE_GXM_TEXTURE_FORMAT_YUV420P3_CSC1,pitch,ph,0);if(rc<0){fprintf(lab_log,"direct_texture_error=%d\n",rc);errors++;break;}
     vita2d_texture_set_filters(&direct,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);
    }else if(t.mode==VPX_RGBA){
     if(w!=sw||h!=sh){unsupported=1;break;}
     vf_yuv_rgba_neon(vita2d_texture_get_datap(tex),vita2d_texture_get_stride(tex),yp,ys,up,us,vpix,vs,w,h);
    }else if(t.mode==VPX_NV12){
     if(w!=sw||h!=sh){unsupported=1;break;}
     vf_yuv_nv12(vita2d_texture_get_datap(tex),(w+15)&~15u,yp,ys,up,us,vpix,vs,w,h);
    }
    uint64_t c=tick();add(&prep,c-b);
    if(t.mode==PLANAR_DIRECT){
     float sc=(float)w/sw;if((float)h/sh<sc)sc=(float)h/sh;
     vita2d_start_drawing();vita2d_clear_screen();
     vita2d_draw_texture_part_scale(&direct,(960-sw*sc)/2,(544-sh*sc)/2,src.left,src.top,sw,sh,sc,sc);
     vita2d_end_drawing();vita2d_swap_buffers();vita2d_wait_rendering_done();
    }else draw(tex,nv,w,h,bt,w,h);
    uint64_t end=tick();add(&gpu,end-c);add(&local,end-due);shown++;if(!first)first=end-start;
    checksum=checksum*33u+(rgba?rgba[0]:yp?yp[0]:0);
   }
  }
  uint64_t end=tick();add(&service,end-ready);if(end-ready>1000000u/(shown?t.fps:rate))miss++;
 }
 elapsed=tick()-start;
done:
 vita2d_wait_rendering_done();if(mapped)sceGxmUnmapMemory(d.out);if(tex){if(nv)vf_nv12_free(tex);else vita2d_free_texture(tex);}
 vf_cap_worker_stop(&worker);if(vp_open)vpx_codec_destroy(&vp);avc_release(&d);if(in)fclose(in);free(au);free(small);
 stats("decode", &decode);stats("prepare_upload",&prep);stats("gpu_swap_wait",&gpu);stats("service_per_au",&service);stats("scheduled_input_lateness",&lateness);stats("input_to_gpu_complete",&local);
 unsigned expected=t.mode==DEC||t.mode==VPX_DEC?decoded:shown;
 double throughput=elapsed?1000000.0*expected/elapsed:0;
 const char *status=abort?"ABORT":unsupported?"UNSUPPORTED":errors||inputs!=N||decoded+12<inputs?"FAIL":(!expected||pct(&service,95)>1000000u/(shown?t.fps:rate)||throughput<(shown?t.fps:rate)*0.95)?"SLOW":"PASS";
 fprintf(lab_log,"result=%s inputs=%u decoded=%u presented=%u errors=%d source=%ux%u output_box=%ux%u open_us=%" PRIu64 " first_decode_us=%" PRIu64 " first_present_us=%" PRIu64 " elapsed_us=%" PRIu64 " throughput_fps=%.2f over_budget=%u checksum=%08x\n",status,inputs,decoded,shown,errors,sw,sh,w,h,open_us,first_decode,first,elapsed,throughput,miss,checksum);
 memory("after");if(!sync_log())return -2;return abort?-1:(!strcmp(status,"FAIL")||!strcmp(status,"UNSUPPORTED"))?1:0;
}
static unsigned cases,failures;static int halt;
static void execute(test t){
 if(halt)return;char line[96],detail[96];snprintf(line,sizeof line,"Test %u: %s",cases+1,clips[t.clip]);snprintf(detail,sizeof detail,"%s | %up%u | %s",mode_names[t.mode],t.height,t.fps,t.pace?"paced":"maximum throughput");screen(line,detail,"Circle: stop and save partial report");
 int rc=run(t);cases++;if(rc<0)halt=rc;else if(rc)failures++;
}
static void suite(int quick,int cap){
 /* All quick runs use same 1080p motion input at 30fps. */
 for(unsigned mode=RGBA;mode<=PLANAR_DIRECT;mode++){execute((test){1,mode,540,15,1,0,0,0});execute((test){1,mode,540,15,1,0,1,0});}
 for(unsigned mode=RGBA;mode<=PLANAR_DIRECT;mode++)execute((test){1,mode,540,30,1,0,1,0});
 if(quick)return;
 for(unsigned clip=0;clip<3;clip++){
  execute((test){clip,DEC,540,clip?30:15,1,0,0,0});
  for(unsigned mode=RGBA;mode<=PLANAR_DIRECT;mode++)for(unsigned p=0;p<3;p++){
   const unsigned h[]={540,480,360};const unsigned f[]={15,30,30};
   if(!clip&&p)continue;
   execute((test){clip,mode,h[p],f[p],1,0,1,1});
  }
 }
 for(unsigned clip=3;clip<7;clip++){const unsigned h[]={540,540,480,360};execute((test){clip,DEC,h[clip-3],30,1,0,0,0});execute((test){clip,RGBA,h[clip-3],30,1,0,1,1});}
 for(unsigned clip=7;clip<11;clip++){const unsigned h[]={360,480,540,360};for(unsigned th=1;th<=3;th++)for(unsigned mode=VPX_DEC;mode<=VPX_NV12;mode++)execute((test){clip,mode,h[clip-7],30,th,0,mode!=VPX_DEC,mode!=VPX_DEC});if(cap)execute((test){clip,VPX_NV12,h[clip-7],30,1,1,1,1});}
}
#ifdef VF_STRESS_LAB
static void stress_phase(unsigned round,unsigned mask,unsigned repeat,int heavy){
 if(halt)return;
 char info[96];snprintf(info,sizeof info,"Round %u | mask %u | %s",round,mask,heavy?"VP9 software":"AVC hardware");
 screen("Concurrent stress phase",info,"Circle: stop and save");
 fprintf(lab_log,"stress_begin round=%u mask=%u repeats=%u codec=%s\n",round,mask,repeat,heavy?"vp9":"avc");
 if(!sync_log()){halt=-2;return;}
 unsigned before=failures;int started=sl_start(mask);
 if(started){
  for(unsigned i=0;i<repeat&&!halt;i++){
   /* Screen drawing happens in run; workers remain alive across clip reloads. */
   if(heavy)execute((test){9,VPX_NV12,540,30,2,0,1,1});
   else execute((test){1,PLANAR_NV12,540,30,1,0,1,1});
  }
 }
 int valid=started&&!halt&&before==failures;
 valid=sl_end(valid);if(!valid&&!halt)failures++;if(!sync_log())halt=-2;
}
static void stress_suite(unsigned key){
 const unsigned masks[]={SL_ALL,SL_ALL&~SL_MESSAGES,SL_ALL&~SL_NOTICES,SL_ALL&~SL_CAMERA,SL_ALL&~SL_VOICE,SL_CAMERA|SL_VOICE,0};
 const unsigned count=sizeof masks/sizeof masks[0];
 if(key&SCE_CTRL_SQUARE){
  uint64_t until=tick()+1800000000ull;unsigned round=1;
  while(!halt&&tick()<until){stress_phase(round++,SL_ALL,5,1);}
 }else{
  unsigned repeats=(key&SCE_CTRL_START)?2:5;
  for(unsigned round=0;round<2&&!halt;round++)
   for(unsigned i=0;i<count&&!halt;i++)stress_phase(round+1,masks[round?count-1-i:i],repeats,!!(key&SCE_CTRL_TRIANGLE));
 }
}
#endif
int main(void){
 sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),SCE_KERNEL_CPU_MASK_USER_0);
 int cap=vf_cap_probe(),orig=scePowerGetArmClockFrequency();
 vita2d_init();vita2d_set_clear_color(RGBA8(8,10,13,255));font=vita2d_load_default_pgf();
#ifdef VF_STRESS_LAB
 screen("START: quick AVC | X: full AVC ablation","Triangle: full VP9 ablation","Square: 30-minute all-load VP9 | Circle: exit");
#else
 screen("START: 9 HD checks | X: full matrix","Triangle: matrix at current / 333 / 444 MHz","Square: 30-minute stress | Circle: exit");
#endif
 unsigned b=0;while(!(b=buttons()&(SCE_CTRL_START|SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE|SCE_CTRL_SQUARE|SCE_CTRL_CIRCLE)))sceKernelDelayThread(20000);
 if(b&SCE_CTRL_CIRCLE)goto exit;
 if(!reserve()||!(lab_log=fopen(path,"w"))){screen("Cannot create report","Check storage","Circle: exit");while(!stopped())sceKernelDelayThread(20000);goto exit;}
 fprintf(lab_log,LAB " build=" VF_BUILD_ID " cpu_mhz=%d cpu3=%d libvpx=%s neon=%d\n",orig,cap,vpx_codec_version_str(),VF_YUV_NEON);
 fprintf(lab_log,"Offline synthetic AUs. Latency is scheduled local input to GPU completion, not sender-to-screen; no frame-ID correspondence for delayed AVC output. Jitter is simulated arrival timing, not network packet loss. Decode-only excludes rendering. No plugin required.\n");
 if(!sync_log()||!verify(NULL))halt=-2;
#ifdef VF_STRESS_LAB
 stress_suite(b);
#else
 if(b&SCE_CTRL_SQUARE){uint64_t until=tick()+1800000000ull;while(!halt&&tick()<until){execute((test){1,PLANAR_NV12,540,15,1,0,1,1});execute((test){1,RGBA,540,15,1,0,1,1});execute((test){1,PLANAR_DIRECT,540,15,1,0,1,1});execute((test){7,VPX_NV12,360,30,2,0,1,1});}}
 else if(b&SCE_CTRL_TRIANGLE){int clocks[]={orig,333,444};for(unsigned i=0;i<3&&!halt;i++){if(i){int rc=scePowerSetArmClockFrequency(clocks[i]);fprintf(lab_log,"clock_requested=%d rc=%d actual=%d\n",clocks[i],rc,scePowerGetArmClockFrequency());if(!sync_log()){halt=-2;break;}if(rc<0||scePowerGetArmClockFrequency()!=clocks[i])continue;}suite(0,cap);}}
 else suite(!!(b&SCE_CTRL_START),cap);
#endif
 if(orig>0&&scePowerGetArmClockFrequency()!=orig){int rc=scePowerSetArmClockFrequency(orig);fprintf(lab_log,"clock_restore=%d rc=%d actual=%d\n",orig,rc,scePowerGetArmClockFrequency());}
 char footer[128];snprintf(footer,sizeof footer,"completed=%u failures=%u aborted=%d io_error=%d\n",cases,failures,halt==-1,halt==-2);fputs(footer,lab_log);int ok=sync_log();if(fclose(lab_log))ok=0;lab_log=NULL;if(ok)ok=verify(footer);
 screen(ok?"Report verified":"Report write/verify failed",halt==-1?"Stopped: partial report":"Send the exact report shown below","Circle: exit");
 while(stopped())sceKernelDelayThread(20000);while(!stopped())sceKernelDelayThread(20000);
exit:
 if(font)vita2d_free_pgf(font);vita2d_fini();sceKernelExitProcess(0);return 0;
}
