#pragma once
/* CapUnlocker exposes CPU3 to ordinary homebrew. Test the actual capability,
 * not a config file or plugin filename. No installation or kernel patching. */
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <string.h>
#include <vpx/vpx_decoder.h>
#define VF_CAP_CORE3 0x80000
static inline int vf_cap_here(void){
 SceKernelThreadInfo i={0};i.size=sizeof i;
 return sceKernelGetThreadInfo(sceKernelGetThreadId(),&i)>=0&&i.currentCpuId==3&&(i.currentCpuAffinityMask&VF_CAP_CORE3)!=0;
}
static int vf_cap_probe_entry(SceSize n,void *arg){(void)n;(void)arg;return vf_cap_here()?3:0;}
static inline int vf_cap_probe(void){
 SceUID t=sceKernelCreateThread("vf_cap_probe",vf_cap_probe_entry,0x80,0x4000,0,VF_CAP_CORE3,NULL);
 if(t<0)return 0;
 if(sceKernelStartThread(t,0,NULL)<0){sceKernelDeleteThread(t);return 0;}
 int status=0;SceUInt timeout=500000;
 int rc=sceKernelWaitThreadEnd(t,&status,&timeout);
 if(rc>=0)sceKernelDeleteThread(t);
 /* A timed-out tiny probe may exit later; never force-delete a live thread. */
 return rc>=0&&status==3;
}
/* One synchronous, single-thread VP9 job at a time. The caller keeps
 * ownership of ctx and compressed bytes and waits for completion before
 * accessing output or destroying ctx. GPU calls remain on render thread. */
typedef struct {
 SceUID thread,job,done;
 int started,stop,ready,finished;
 vpx_codec_ctx_t *ctx;const uint8_t *data;unsigned len;vpx_codec_err_t result;
} vf_cap_worker;
static int vf_cap_worker_entry(SceSize n,void *arg){
 (void)n;vf_cap_worker *w=*(vf_cap_worker**)arg;
 __atomic_store_n(&w->ready,vf_cap_here()?1:-1,__ATOMIC_RELEASE);
 sceKernelSignalSema(w->done,1);
 if(__atomic_load_n(&w->ready,__ATOMIC_ACQUIRE)<0)return 0;
 for(;;){
  if(sceKernelWaitSema(w->job,1,NULL)<0){if(__atomic_load_n(&w->stop,__ATOMIC_ACQUIRE))break;sceKernelDelayThread(1000);continue;}
  if(__atomic_load_n(&w->stop,__ATOMIC_ACQUIRE))break;
  w->result=vpx_codec_decode(w->ctx,w->data,w->len,NULL,0);
  __atomic_store_n(&w->finished,1,__ATOMIC_RELEASE);
  sceKernelSignalSema(w->done,1);
 }
 return 0;
}
static inline void vf_cap_worker_stop(vf_cap_worker *w){
 if(w->started){
  __atomic_store_n(&w->stop,1,__ATOMIC_RELEASE);
  sceKernelSignalSema(w->job,1);
  while(sceKernelWaitThreadEnd(w->thread,NULL,NULL)<0)sceKernelDelayThread(1000);
  sceKernelDeleteThread(w->thread);
  sceKernelDeleteSema(w->job);sceKernelDeleteSema(w->done);
 }
 memset(w,0,sizeof *w);
}
static inline int vf_cap_worker_start(vf_cap_worker *w){
 memset(w,0,sizeof *w);
 w->job=sceKernelCreateSema("vf_vp9_job",0,0,1,NULL);
 if(w->job<0)return 0;
 w->done=sceKernelCreateSema("vf_vp9_done",0,0,1,NULL);
 if(w->done<0){sceKernelDeleteSema(w->job);return 0;}
 w->thread=sceKernelCreateThread("vf_vp9_cpu3",vf_cap_worker_entry,0x80,0x40000,0,VF_CAP_CORE3,NULL);
 if(w->thread<0){sceKernelDeleteSema(w->job);sceKernelDeleteSema(w->done);return 0;}
 vf_cap_worker *ptr=w;
 if(sceKernelStartThread(w->thread,sizeof ptr,&ptr)<0){sceKernelDeleteThread(w->thread);sceKernelDeleteSema(w->job);sceKernelDeleteSema(w->done);return 0;}
 w->started=1;
 while(sceKernelWaitSema(w->done,1,NULL)<0)sceKernelDelayThread(1000);
 if(__atomic_load_n(&w->ready,__ATOMIC_ACQUIRE)!=1){vf_cap_worker_stop(w);return 0;}
 return 1;
}
static inline vpx_codec_err_t vf_cap_decode(vf_cap_worker *w,vpx_codec_ctx_t *ctx,const uint8_t *p,unsigned n){
 if(!w->started)return vpx_codec_decode(ctx,p,n,NULL,0);
 w->ctx=ctx;w->data=p;w->len=n;
 __atomic_store_n(&w->finished,0,__ATOMIC_RELEASE);
 if(sceKernelSignalSema(w->job,1)<0)return VPX_CODEC_ERROR;
 /* Wait for the worker's completion signal before reusing buffers. */
 while(sceKernelWaitSema(w->done,1,NULL)<0)sceKernelDelayThread(1000);
 if(!__atomic_load_n(&w->finished,__ATOMIC_ACQUIRE))return VPX_CODEC_ERROR;
 return w->result;
}
