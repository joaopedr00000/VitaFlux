#pragma once
#include <string.h>
#define VF_GUILD_ROWS 200
#define VF_MENTION_ROWS 64
typedef struct {
 int kind,status,count,bot,owner; /* 0 empty, 1 group, 2 member */
 unsigned rgb;
 char id[24],avatar[40],label[401],activity[128];
} vf_guild_row;
typedef struct {char id[24],cid[24],author[96],channel[96],text[384];} vf_guild_mention;
static inline int vf_guild_range(int start,int end){return start>=0&&start<VF_GUILD_ROWS&&end>=start&&end<VF_GUILD_ROWS&&end-start<100;}
static inline int vf_role_above(int p,const char *id,int old,const char *oid){
 if(p!=old)return p>old;
 size_t a=strlen(id),b=strlen(oid);return a!=b?a<b:strcmp(id,oid)<0;
}
static inline unsigned vf_role_color(unsigned rgb){return 0xff000000u|((rgb&255u)<<16)|(rgb&0xff00u)|((rgb>>16)&255u);}
int vf_guild_panel_request(const char *gid,const char *cid);
int vf_guild_panel_snapshot(const char *uid,const char *gid,const char *cid,vf_guild_row *rows,int *total,int *online);
int vf_guild_mentions(const char *uid,const char *gid,vf_guild_mention *rows,int *partial);
