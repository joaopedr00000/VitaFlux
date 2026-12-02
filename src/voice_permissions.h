#pragma once
#include <jansson.h>
#include <stdint.h>
#include <string.h>
#define VF_VOICE_ADMIN (UINT64_C(1)<<3)
#define VF_VOICE_VIEW (UINT64_C(1)<<10)
#define VF_VOICE_CONNECT (UINT64_C(1)<<20)
enum {VF_JOIN_ERROR=-1,VF_JOIN_DENIED=-2,VF_JOIN_UNVERIFIED=-3,VF_JOIN_CANCELLED=-4};
static inline const char *vf_perm_str(json_t *j,const char *k){
 const char *s=json_string_value(json_object_get(j,k));return s?s:"";
}
static inline int vf_perm_mask(json_t *v,uint64_t *out){
 if(json_is_integer(v)){json_int_t n=json_integer_value(v);if(n<0)return 0;*out=(uint64_t)n;return 1;}
 const char *s=json_string_value(v);if(!s||!*s)return 0;
 uint64_t n=0;for(;*s;s++){if(*s<'0'||*s>'9')return 0;unsigned d=(unsigned)(*s-'0');if(n>(UINT64_MAX-d)/10)return 0;n=n*10+d;}
 *out=n;return 1;
}
static inline int vf_perm_has_role(json_t *ids,const char *id){
 size_t i;json_t *v;json_array_foreach(ids,i,v){const char *s=json_string_value(v);if(s&&!strcmp(s,id))return 1;}return 0;
}
/* Returns 1 allow, 0 deny, -1 incomplete data. Never infer from visual lock. */
static inline int vf_voice_permission(json_t *g,json_t *m,json_t *c,const char *gid,const char *uid,const char *cid){
 if(!gid||!*gid||!uid||!*uid||!cid||!*cid||strcmp(vf_perm_str(g,"id"),gid)||strcmp(vf_perm_str(c,"id"),cid)||strcmp(vf_perm_str(c,"guild_id"),gid)||!json_is_integer(json_object_get(c,"type"))||json_integer_value(json_object_get(c,"type"))!=2)return -1;
 if(!strcmp(vf_perm_str(g,"owner_id"),uid))return 1;
 if(strcmp(vf_perm_str(json_object_get(m,"user"),"id"),uid))return -1;
 json_t *ids=json_object_get(m,"roles"),*roles=json_object_get(g,"roles");
 if(!json_is_array(ids)||!json_is_array(roles)||json_array_size(ids)>250)return -1;
 uint64_t mask=0;int everyone=0;size_t i;json_t *r;
 json_array_foreach(roles,i,r){
  const char *id=vf_perm_str(r,"id");int all=!strcmp(id,gid);
  if(all||vf_perm_has_role(ids,id)){uint64_t bits;if(!vf_perm_mask(json_object_get(r,"permissions"),&bits))return -1;mask|=bits;if(all)everyone=1;}
 }
 if(!everyone)return -1;
 /* A missing role is incomplete data, not a denial. */
 json_array_foreach(ids,i,r){
  const char *id=json_string_value(r);if(!id||!*id)return -1;
  int found=0;size_t k;json_t *role;json_array_foreach(roles,k,role)if(!strcmp(id,vf_perm_str(role,"id"))){found=1;break;}
  if(!found)return -1;
 }
 if(mask&VF_VOICE_ADMIN)return 1;
 json_t *over=json_object_get(c,"permission_overwrites");if(!json_is_array(over))return -1;
 uint64_t allow[3]={0},deny[3]={0};
 json_array_foreach(over,i,r){
  const char *id=vf_perm_str(r,"id");json_t *t=json_object_get(r,"type");if(!json_is_integer(t)||!*id)return -1;
  int type=(int)json_integer_value(t),stage=-1;
  if(type==0){if(!strcmp(id,gid))stage=0;else if(vf_perm_has_role(ids,id))stage=1;}
  else if(type==1){if(!strcmp(id,uid))stage=2;}else return -1;
  if(stage>=0){uint64_t a,d;if(!vf_perm_mask(json_object_get(r,"allow"),&a)||!vf_perm_mask(json_object_get(r,"deny"),&d))return -1;allow[stage]|=a;deny[stage]|=d;}
 }
 for(int k=0;k<3;k++)mask=(mask&~deny[k])|allow[k];
 return (mask&(VF_VOICE_VIEW|VF_VOICE_CONNECT))==(VF_VOICE_VIEW|VF_VOICE_CONNECT);
}
