#pragma once
#include <string.h>
#include <stddef.h>
#define VF_VIDEO_MAX 32
typedef struct {char sid[128],uid[24];int source;} vf_video_item;
typedef struct {vf_video_item items[VF_VIDEO_MAX];unsigned count;char selected[128];} vf_video_list;
static inline int vf_video_find(const vf_video_list *l,const char *sid){
 if(!sid||!*sid)return -1;
 for(unsigned i=0;i<l->count;i++)if(!strcmp(l->items[i].sid,sid))return (int)i;
 return -1;
}
static inline int vf_video_find_user(const vf_video_list *l,const char *uid){
 if(!uid||!*uid)return -1;
 for(unsigned i=0;i<l->count;i++)if(l->items[i].source==3&&!strcmp(l->items[i].uid,uid))return (int)i;
 for(unsigned i=0;i<l->count;i++)if(!strcmp(l->items[i].uid,uid))return (int)i;
 return -1;
}
static inline int vf_video_find_source(const vf_video_list *l,const char *uid,int source){
 if(!uid||!*uid)return -1;
 for(unsigned i=0;i<l->count;i++)if(l->items[i].source==source&&!strcmp(l->items[i].uid,uid))return (int)i;
 return -1;
}
static inline void vf_video_list_update(vf_video_list *l,const vf_video_item *items,unsigned n){
 if(n>VF_VIDEO_MAX)n=VF_VIDEO_MAX;
 if(n)memcpy(l->items,items,n*sizeof *items);
 l->count=n;
 if(vf_video_find(l,l->selected)<0)l->selected[0]=0;
}
static inline int vf_video_list_select(vf_video_list *l,const char *sid){
 int i=vf_video_find(l,sid);
 if(i<0){l->selected[0]=0;return 0;}
 memcpy(l->selected,l->items[i].sid,sizeof l->selected);return 1;
}
static inline int vf_video_preview_allowed(const vf_video_list *l,int visible,int camera){
 return visible&&camera&&!l->count&&!l->selected[0];
}
