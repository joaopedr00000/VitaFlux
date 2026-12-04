#pragma once
/* Snapshot of the verified live AVC backend, isolated from client state.
 * Based on VitaIPTV (MIT, emrhky); see packaged license.
 * Keep synchronized deliberately, not by modifying the production receiver. */
#include "video_360.h"
#include "video_avc_hd.h"
#include <psp2/sysmodule.h>
#define console_logf(...) do { if(lab_log){fprintf(lab_log,__VA_ARGS__);fputc('\n',lab_log);} } while(0)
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
typedef struct {SceAvcdecCtrl ctrl;SceUID fb,ob;void *out;int lib,dec,hd;SceUID hd_mem,hd_map;SceUIntVAddr hd_va;SceInt32 hd_pic;vf_sps_size source;} decoder;
static void avc_release(decoder *d){
 if(d->dec)sceAvcdecDeleteDecoder(&d->ctrl);if(d->lib)sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
 if(d->hd){if(d->hd_va)sceCodecEngineFreeMemoryFromUnmapMemBlock(d->hd_map,d->hd_va);if(d->hd_map>0)sceCodecEngineCloseUnmapMemBlock(d->hd_map);if(d->hd_mem>=0)sceKernelFreeMemBlock(d->hd_mem);sceAvcdecSetDecodeMode(SCE_VIDEODEC_TYPE_HW_AVCDEC,0);sceVideodecSetConfigInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC,0);}
 if(d->fb>=0)sceKernelFreeMemBlock(d->fb);if(d->ob>=0)sceKernelFreeMemBlock(d->ob);
 memset(d,0,sizeof *d);d->fb=d->ob=-1;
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


#undef console_logf
