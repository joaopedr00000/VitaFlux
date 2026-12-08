#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vp8dx.h>
#include "video_vp9.h"
#include "video_yuv.h"
#include "video_reorder.h"
#ifdef VF_LAB_VITA
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/power.h>
#include <vita2d.h>
#include "cap_cpu.h"
#include "video_nv12_vita.h"
#ifndef VF_BUILD_ID
#define VF_BUILD_ID "unknown"
#endif
#define LAB_ID "VitaFluxer VP9 Lab 0.3"
static vita2d_pgf *font;
static char report_path[96];
static const char *report_root="ux0:data/VFVP9-03";
/* Reserve a new directory, never truncate an earlier run. */
static int reserve_report(void){
 sceIoMkdir("ux0:data",0777);sceIoMkdir(report_root,0777);
 for(unsigned i=1;i<=9999;i++){
  char dir[64];SceIoStat st={0};snprintf(dir,sizeof dir,"%s/run-%04u",report_root,i);
  if(sceIoMkdir(dir,0777)>=0){snprintf(report_path,sizeof report_path,"%s/vp9-03-%04u.txt",dir,i);return 1;}
  if(sceIoGetstat(dir,&st)<0)return 0;
 }
 return 0;
}
static int verify_report(const char *footer){
 FILE *f=fopen(report_path,"r");if(!f)return 0;
 char line[1024];int ok=fgets(line,sizeof line,f)!=NULL&&strstr(line,LAB_ID " build=" VF_BUILD_ID)!=NULL;
 if(footer&&ok){int found=0;while(fgets(line,sizeof line,f))if(!strcmp(line,footer))found=1;ok=found&&!ferror(f);}
 if(fclose(f)!=0)ok=0;return ok;
}
static uint64_t tick(void){return sceKernelGetProcessTimeWide();}
static int cancel(void){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return !!(p.buttons&SCE_CTRL_CIRCLE);}
static int free_user(void){SceKernelFreeMemorySizeInfo i={.size=sizeof i};return sceKernelGetFreeMemorySize(&i)<0?-1:i.size_user;}
static void screen(const char *a,const char *b,const char *c){
 vita2d_start_drawing();vita2d_clear_screen();
 if(font){vita2d_pgf_draw_text(font,32,70,RGBA8(255,255,255,255),1.4f,LAB_ID " | " VF_BUILD_ID);vita2d_pgf_draw_text(font,32,150,RGBA8(230,230,230,255),1.0f,a);vita2d_pgf_draw_text(font,32,215,RGBA8(230,230,230,255),1.0f,b);vita2d_pgf_draw_text(font,32,280,RGBA8(230,230,230,255),1.0f,c);}
 if(font&&report_path[0])vita2d_pgf_draw_text(font,32,365,RGBA8(170,220,255,255),0.95f,report_path);
 vita2d_end_drawing();vita2d_swap_buffers();
}
#else
#include <time.h>
static uint64_t tick(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000+(uint64_t)t.tv_nsec/1000;}
static int cancel(void){return 0;}
static int free_user(void){return -1;}
#endif
/* Check stdio AND storage sync; stop rather than silently losing a run. */
static int log_sync(FILE *log){
 if(fflush(log)!=0||ferror(log))return 0;
#ifdef VF_LAB_VITA
 if(sceIoSync("ux0:",0)<0)return 0;
#endif
 return 1;
}
#define COUNT 120
static unsigned le16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int cmp64(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static int valid_image(const vpx_image_t *im){return im->fmt==VPX_IMG_FMT_I420&&vf_vp9_size_ok(im->d_w,im->d_h)&&im->planes[0]&&im->planes[1]&&im->planes[2]&&im->stride[0]>=(int)im->d_w&&im->stride[1]>=(int)((im->d_w+1)/2)&&im->stride[2]>=(int)((im->d_w+1)/2);}
enum { MODE_DECODE,MODE_SCALAR,MODE_PAIR,MODE_NEON,MODE_NV12,MODE_RGB565,MODE_RTP,MODE_GPU };
static const char *modes[]={"decode","scalar_rgba","paired_rgba","neon_rgba","nv12_pack","rgb565","rtp_replay","nv12_gpu"};
#ifdef VF_LAB_VITA
#define MODE_COUNT 8u
#else
#define MODE_COUNT 7u
#endif
/* Replay real compressed IVF bytes in synthetic RTP VP9 fragments, delivering
 * adjacent middle packets out of order. Use exactly the live parser/window. */
static int replay(vf_h264_au *au,vf_reorder *r,const uint8_t *buf,unsigned n,uint16_t *seq,uint32_t ts){
 unsigned packets=(n+1199)/1200;int complete=0;
 for(unsigned i=0;i<packets;i++){
  unsigned j=i;
  if(i>0&&i+1<packets&&i%2==1)j=i+1;
  else if(i>0&&i%2==0)j=i-1;
  unsigned pos=j*1200,len=n-pos;if(len>1200)len=1200;
  uint8_t p[1201];p[0]=(j==0?8:0)|(j+1==packets?4:0);memcpy(p+1,buf+pos,len);
  if(vf_reorder_offer(r,p,len+1,(uint16_t)(*seq+j),ts,j+1==packets,ts+1)<0)return 0;
  vf_reorder_packet q;while(vf_reorder_pop(r,&q)){
   int rc=vf_vp9_push(au,q.data,q.n,q.seq,q.ts,q.marker);
   if(rc<0)return 0;
   if(rc>0)complete++;
  }
 }
 *seq=(uint16_t)(*seq+packets);
 return complete==1&&au->n==n&&!memcmp(au->data,buf,n);
}
static void rgb565(uint8_t *out,const vpx_image_t *im){
 for(unsigned y=0;y<im->d_h;y++)for(unsigned x=0;x<im->d_w;x++){
  int u=im->planes[1][(y/2)*im->stride[1]+x/2]-128,v=im->planes[2][(y/2)*im->stride[2]+x/2]-128;
  uint8_t c[4];vf_yuv_pixel(c,im->planes[0][y*im->stride[0]+x],409*v,-100*u-208*v,516*u);
  unsigned p=((unsigned)(c[0]>>3)<<11)|((unsigned)(c[1]>>2)<<5)|(c[2]>>3);
  size_t o=((size_t)y*im->d_w+x)*2;out[o]=(uint8_t)p;out[o+1]=(uint8_t)(p>>8);
 }
}
/* Read one IVF frame outside the timed interval. Includes guard, decode,
 * output validation and optional conversion. Does not claim GPU FPS. */
static int trial(FILE *log,const char *path,const char *name,unsigned threads,unsigned mode,int mhz,int core3){
 fprintf(log,"begin clip=%s threads=%u mode=%s clock=%d cpu3_worker=%d\n",name,threads,modes[mode],mhz,core3);
 if(!log_sync(log))return -2;
 FILE *in=fopen(path,"rb");uint8_t head[32],fh[12];
 unsigned char *buf=NULL,*rgba=NULL;vf_h264_au *au=NULL;vf_reorder *reorder=NULL;uint16_t seq=65520;vpx_codec_ctx_t dec={0};int opened=0,errors=0,aborted=0;
 unsigned w=0,h=0,frames=0,output=0,slow=0;uint64_t dt[COUNT],sum=0,decode_sum=0,conv_sum=0,max=0;uint32_t hash=0;int free_start=free_user(),min_free=free_start;vf_vp9_refs refs={0};
#ifdef VF_LAB_VITA
 vf_cap_worker worker={0};vita2d_texture *gpu=NULL;
#endif
 if(!in||fread(head,1,32,in)!=32||memcmp(head,"DKIF",4)||le16(head+4)||le16(head+6)!=32||memcmp(head+8,"VP90",4)){errors++;goto done;}
 w=le16(head+12);h=le16(head+14);if(!vf_vp9_size_ok(w,h)||le32(head+16)!=15*le32(head+20)||le32(head+24)!=COUNT){errors++;goto done;}
 buf=malloc(VF_AU_MAX);if(mode&&mode!=MODE_RTP&&mode!=MODE_GPU)rgba=malloc((size_t)((w+15)&~15u)*h*4);
 if(mode==MODE_RTP){au=calloc(1,sizeof *au);reorder=calloc(1,sizeof *reorder);}
 if(!buf||(mode&&mode!=MODE_RTP&&mode!=MODE_GPU&&!rgba)||(mode==MODE_RTP&&(!au||!reorder))){errors++;goto done;}
#ifdef VF_LAB_VITA
 if(mode==MODE_GPU){gpu=vf_nv12_create(w,h,0);if(!gpu){errors++;goto done;}}
#endif
 vpx_codec_dec_cfg_t cfg={.threads=threads,.w=w,.h=h};
 if(vpx_codec_dec_init(&dec,vpx_codec_vp9_dx(),&cfg,0)!=VPX_CODEC_OK){errors++;goto done;}opened=1;
#ifdef VF_LAB_VITA
 if(core3&&!vf_cap_worker_start(&worker)){errors++;goto done;}
#endif
 for(unsigned i=0;i<COUNT;i++){
  if(cancel()){aborted=1;break;}
  if(fread(fh,1,12,in)!=12){errors++;break;}
  unsigned n=le32(fh);if(!n||n>VF_AU_MAX||fread(buf,1,n,in)!=n){errors++;break;}
  uint64_t start=tick();unsigned fw=0,fhgt=0;vf_vp9_refs next=refs;
  if(mode==MODE_RTP&&!replay(au,reorder,buf,n,&seq,i*6000)){errors++;break;}
  const uint8_t *input=mode==MODE_RTP?au->data:buf;
  int key=vf_vp9_guard(input,n,&next,&fw,&fhgt);
  if(key<0||(!i&&!key)){errors++;break;}
#ifdef VF_LAB_VITA
  vpx_codec_err_t rc=vf_cap_decode(&worker,&dec,input,n);
#else
  vpx_codec_err_t rc=vpx_codec_decode(&dec,input,n,NULL,0);
#endif
  if(rc!=VPX_CODEC_OK){const char *detail=vpx_codec_error_detail(&dec);fprintf(log,"vpx_error=%s detail=%s\n",vpx_codec_error(&dec),detail?detail:"none");errors++;break;}refs=next;
  uint64_t decoded=tick();vpx_codec_iter_t it=NULL;vpx_image_t *im;
  while((im=vpx_codec_get_frame(&dec,&it))){
   if(!valid_image(im)||im->d_w!=w||im->d_h!=h){errors++;break;}output++;
   if(mode==MODE_SCALAR||mode==MODE_PAIR||mode==MODE_NEON){
    if(mode==MODE_SCALAR)vf_yuv_rgba_scalar(rgba,w*4,im->planes[0],im->stride[0],im->planes[1],im->stride[1],im->planes[2],im->stride[2],w,h);
    else if(mode==MODE_PAIR)vf_yuv_rgba_pair(rgba,w*4,im->planes[0],im->stride[0],im->planes[1],im->stride[1],im->planes[2],im->stride[2],w,h);
    else vf_yuv_rgba_neon(rgba,w*4,im->planes[0],im->stride[0],im->planes[1],im->stride[1],im->planes[2],im->stride[2],w,h);
    hash=hash*33u+rgba[(size_t)(i%(w*h))*4];
   }else if(mode==MODE_NV12){vf_yuv_nv12(rgba,(w+15)&~15u,im->planes[0],im->stride[0],im->planes[1],im->stride[1],im->planes[2],im->stride[2],w,h);hash=hash*33u+rgba[i%(w*h)];}
   else if(mode==MODE_RGB565){rgb565(rgba,im);hash=hash*33u+rgba[(size_t)(i%(w*h))*2];}
#ifdef VF_LAB_VITA
   else if(mode==MODE_GPU){
    vita2d_wait_rendering_done();vf_yuv_nv12(vita2d_texture_get_datap(gpu),(w+15)&~15u,im->planes[0],im->stride[0],im->planes[1],im->stride[1],im->planes[2],im->stride[2],w,h);
    vita2d_start_drawing();vita2d_clear_screen();float sc=960.0f/w;if(544.0f/h<sc)sc=544.0f/h;
    vf_nv12_draw(gpu,w,h,0,(960-w*sc)/2,(544-h*sc)/2,sc);
    vita2d_end_drawing();vita2d_swap_buffers();vita2d_wait_rendering_done();hash=hash*33u+im->planes[0][0];
   }
#endif
   else hash=hash*33u+im->planes[0][0];
  }
  uint64_t end=tick(),elapsed=end-start;dt[frames++]=elapsed;sum+=elapsed;decode_sum+=decoded-start;conv_sum+=end-decoded;if(elapsed>max)max=elapsed;if(elapsed>66667)slow++;
  int free_now=free_user();if(free_now>=0&&(min_free<0||free_now<min_free))min_free=free_now;
  if(errors)break;
 }
done:
#ifdef VF_LAB_VITA
 vf_cap_worker_stop(&worker);if(gpu){vita2d_wait_rendering_done();vf_nv12_free(gpu);}
#endif
 if(opened)vpx_codec_destroy(&dec);
 if(in)fclose(in);
 free(buf);free(rgba);free(au);free(reorder);
 qsort(dt,frames,sizeof dt[0],cmp64);
 unsigned p95=frames?(unsigned)dt[(frames*95+99)/100-1]:0;
 double fps=sum?(double)output*1000000.0/(double)sum:0;
 const char *status=aborted?"ABORT":errors||frames!=COUNT||output!=COUNT?"FAIL":p95<=66667&&fps>=15?"PASS":"SLOW";
 fprintf(log,"clip=%s res=%ux%u threads=%u mode=%s clock=%d cpu3_worker=%d frames=%u output=%u errors=%d mean_us=%" PRIu64 " decode_us=%" PRIu64 " convert_us=%" PRIu64 " p95_us=%u max_us=%" PRIu64 " over_budget=%u fps=%.2f free_start=%d free_min=%d checksum=%08x result=%s\n",name,w,h,threads,modes[mode],mhz,core3,frames,output,errors,frames?sum/frames:0,frames?decode_sum/frames:0,frames?conv_sum/frames:0,p95,max,slow,fps,free_start,min_free,hash,status);
 if(!log_sync(log))return -2;
 return aborted?-1:errors||frames!=COUNT||output!=COUNT?1:0;
}
#ifdef VF_LAB_VITA
int main(void){
 sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),SCE_KERNEL_CPU_MASK_USER_0);
 int cap=vf_cap_probe();
 vita2d_init();vita2d_set_clear_color(RGBA8(9,10,12,255));font=vita2d_load_default_pgf();
 screen("START: quick check | X: full benchmark","Triangle: extra clocks | Square: stress", "New report per run. Circle: exit.");
 int extra=0,stress=0,quick=0;for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE)goto exit;if(p.buttons&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE|SCE_CTRL_SQUARE|SCE_CTRL_START)){extra=!!(p.buttons&SCE_CTRL_TRIANGLE);stress=!!(p.buttons&SCE_CTRL_SQUARE);quick=!!(p.buttons&SCE_CTRL_START);break;}sceKernelDelayThread(20000);}
 if(!reserve_report()){screen("Cannot reserve a new report","Check ux0:data/VFVP9-03 and storage","No benchmark started. Circle: exit.");while(!cancel())sceKernelDelayThread(20000);goto exit;}
 FILE *log=fopen(report_path,"w");
 if(!log){screen("Cannot open new report","Check free storage","No benchmark started. Circle: exit.");while(!cancel())sceKernelDelayThread(20000);goto exit;}
 int orig=scePowerGetArmClockFrequency(),abort=0,fail=0,io_fail=0;
 fprintf(log,LAB_ID " build=" VF_BUILD_ID " | libvpx=%s | target=360p15 budget_us=66667 | original_clock=%d cpu3_available=%d\n",vpx_codec_version_str(),orig,cap);
 fprintf(log,"report=%s mode=%s neon_conversion=%d libvpx_config=%s\n",report_path,stress?"stress":quick?"quick":extra?"clocks":"full",VF_YUV_NEON,vpx_codec_build_config());
 if(!log_sync(log)||!verify_report(NULL)){fclose(log);screen("Report write/read verification FAILED","No benchmark started. Check storage.","Circle: exit.");while(!cancel())sceKernelDelayThread(20000);goto exit;}
 const char *clips[]={"motion360","detail360","fallback240"};
 int clocks[3]={orig,333,444};unsigned passes=extra&&orig>0?3:1,total=passes*(9*MODE_COUNT+(cap?3*MODE_COUNT:0)),step=0;
 if(quick&&!stress){
  const unsigned qm[]={MODE_PAIR,MODE_NEON,MODE_NV12,MODE_RTP,MODE_GPU};
  for(unsigned i=0;i<5&&!abort&&!io_fail;i++){
   char status[96];snprintf(status,sizeof status,"Quick check %u / 5: %s",i+1,modes[qm[i]]);
   screen(status,"360p, two decoder threads","Circle: stop and save");
   int rc=trial(log,"app0:data/lab/motion360.ivf","motion360",2,qm[i],orig,0);step++;
   if(rc==-2)io_fail=1;else if(rc<0)abort=1;else if(rc>0)fail++;
  }
 }else if(stress){
  const uint64_t started=tick();
  unsigned cycle=0;fprintf(log,"stress duration_target_s=1800 threads=2\n");if(!log_sync(log))io_fail=1;
  while(!abort&&!io_fail&&tick()-started<1800000000ull){
   const char *clip=clips[cycle%3];unsigned mode=cycle%2?MODE_RTP:MODE_GPU;
   char path[128],status[96];snprintf(path,sizeof path,"app0:data/lab/%s.ivf",clip);
   snprintf(status,sizeof status,"Stress cycle %u: %s",cycle+1,modes[mode]);screen(status,clip,"Circle: stop and save");
   int rc=trial(log,path,clip,2,mode,orig,0);cycle++;step++;
   if(rc==-2)io_fail=1;else if(rc<0)abort=1;else if(rc>0){fail++;break;}
  }
  fprintf(log,"stress cycles=%u elapsed_s=%u failures=%d aborted=%d\n",cycle,(unsigned)((tick()-started)/1000000ull),fail,abort);
 }else for(unsigned pass=0;pass<passes&&!abort&&!io_fail;pass++){
  if(pass){int rc=scePowerSetArmClockFrequency(clocks[pass]);fprintf(log,"clock request=%d rc=%d actual=%d\n",clocks[pass],rc,scePowerGetArmClockFrequency());if(!log_sync(log)){io_fail=1;break;}if(rc<0||scePowerGetArmClockFrequency()!=clocks[pass])continue;}
  int mhz=scePowerGetArmClockFrequency();
  for(unsigned c=0;c<3&&!abort&&!io_fail;c++)for(unsigned th=1;th<=3&&!abort&&!io_fail;th++)for(unsigned m=0;m<MODE_COUNT&&!abort&&!io_fail;m++){
   char path[128],status[128],detail[128];snprintf(path,sizeof path,"app0:data/lab/%s.ivf",clips[c]);
   snprintf(status,sizeof status,"Test %u / %u : %s | %u threads",++step,total,clips[c],th);
   snprintf(detail,sizeof detail,"Mode: %s | CPU %d MHz",modes[m],mhz);screen(status,detail,"Circle: stop and save partial results");
   int rc=trial(log,path,clips[c],th,m,mhz,0);if(rc==-2)io_fail=1;else if(rc<0)abort=1;else if(rc>0)fail++;
  }
  if(cap)for(unsigned c=0;c<3&&!abort&&!io_fail;c++)for(unsigned m=0;m<MODE_COUNT&&!abort&&!io_fail;m++){
   char path[128],status[128],detail[128];snprintf(path,sizeof path,"app0:data/lab/%s.ivf",clips[c]);
   snprintf(status,sizeof status,"Test %u / %u : %s | CPU3 worker",++step,total,clips[c]);
   snprintf(detail,sizeof detail,"Mode: %s | CPU %d MHz",modes[m],mhz);screen(status,detail,"Circle: stop and save partial results");
   int rc=trial(log,path,clips[c],1,m,mhz,1);if(rc==-2)io_fail=1;else if(rc<0)abort=1;else if(rc>0)fail++;
  }
 }
 if(orig>0&&scePowerGetArmClockFrequency()!=orig){int rc=scePowerSetArmClockFrequency(orig);fprintf(log,"restore clock=%d rc=%d actual=%d\n",orig,rc,scePowerGetArmClockFrequency());}
 char footer[128];snprintf(footer,sizeof footer,"completed=%u failures=%d aborted=%d io_error=%d\n",step,fail,abort,io_fail);
 fputs(footer,log);if(!log_sync(log))io_fail=1;if(fclose(log)!=0)io_fail=1;
 if(!io_fail&&!verify_report(footer))io_fail=1;
 screen(io_fail?"LOG ERROR: report not verified":abort?"Stopped: partial report verified":"Benchmark finished: report verified",io_fail?"Keep the partial file if present":"Send the exact file shown below", "Circle: exit.");
 while(cancel())sceKernelDelayThread(20000);
 while(!cancel())sceKernelDelayThread(20000);
exit:
 if(font)vita2d_free_pgf(font);
 vita2d_fini();sceKernelExitProcess(0);return 0;
}
#else
int main(int argc,char **argv){
 if(argc<2)return 2;
 int fail=0;for(int i=1;i<argc;i++)for(unsigned mode=0;mode<MODE_COUNT;mode++)fail|=trial(stdout,argv[i],argv[i],1,mode,0,0)!=0;
 return fail;
}
#endif
