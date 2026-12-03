#pragma once
#include <vita2d.h>
#include <psp2/kernel/sysmem.h>
#include <stdlib.h>
#include <string.h>
#include "video_yuv.h"
/* GreenVita b421 uses SDL NV12; replicate the Vita SDL2 backend's
 * 16-pixel pitch, UV ordering (GXM YVU420P2_CSC0) and limited-range profile.
 * Explicit allocation avoids vita2d's packed-RGB byte-size assumptions. */
static inline vita2d_texture *vf_nv12_create(unsigned w,unsigned h,int bt709){
 if(!w||!h||(w&1)||(h&1)||w>1280||h>1280)return NULL;
 unsigned pitch=(w+15)&~15u,bytes=(pitch*h*3/2+4095)&~4095u;
 vita2d_texture *t=calloc(1,sizeof *t);if(!t)return NULL;
 void *p=NULL;
 t->data_UID=sceKernelAllocMemBlock("vf_nv12",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,bytes,NULL);
 if(t->data_UID<0)goto fail;
 if(sceKernelGetMemBlockBase(t->data_UID,&p)<0)goto block;
 if(sceGxmMapMemory(p,bytes,SCE_GXM_MEMORY_ATTRIB_READ)<0)goto block;
 memset(p,0,bytes);
 if(sceGxmTextureInitLinear(&t->gxm_tex,p,SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC0,pitch,h,0)<0||
    sceGxmSetYuvProfile(vita2d_get_context(),0,bt709?SCE_GXM_YUV_PROFILE_BT709_STANDARD:SCE_GXM_YUV_PROFILE_BT601_STANDARD)<0)goto mapped;
 vita2d_texture_set_filters(t,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);
 return t;
mapped:sceGxmUnmapMemory(p);
block:sceKernelFreeMemBlock(t->data_UID);
fail:free(t);return NULL;
}
static inline void vf_nv12_free(vita2d_texture *t){
 if(!t)return;
 sceGxmUnmapMemory(vita2d_texture_get_datap(t));
 sceKernelFreeMemBlock(t->data_UID);free(t);
}
static inline void vf_nv12_draw(vita2d_texture *t,unsigned w,unsigned h,int bt709,float x,float y,float scale){
 sceGxmSetYuvProfile(vita2d_get_context(),0,bt709?SCE_GXM_YUV_PROFILE_BT709_STANDARD:SCE_GXM_YUV_PROFILE_BT601_STANDARD);
 vita2d_draw_texture_part_scale(t,x,y,0,0,(float)w,(float)h,scale,scale);
}
