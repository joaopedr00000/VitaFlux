#pragma once
#include <string.h>
#include <stdio.h>
#define VF_ROSTER_MAX 512
typedef struct {char uid[24],guild[24],channel[24],conn[129];int streaming,video,muted,deaf,p2p;} vf_voice_entry;
typedef struct {vf_voice_entry entries[VF_ROSTER_MAX];unsigned count;} vf_voice_roster;
static inline void vf_roster_clear(vf_voice_roster *r){r->count=0;}
static inline void vf_roster_remove_scope(vf_voice_roster *r,const char *guild,const char *channel){
 for(unsigned i=0;i<r->count;)if((!guild||!strcmp(r->entries[i].guild,guild))&&(!channel||!strcmp(r->entries[i].channel,channel)))r->entries[i]=r->entries[--r->count];else i++;
}
static inline void vf_roster_update(vf_voice_roster *r,const char *uid,const char *guild,const char *channel,const char *conn,int streaming,int video,int muted,int deaf){
 if(!uid||!*uid||strlen(uid)>=24||!guild||strlen(guild)>=24||!channel||strlen(channel)>=24||!conn||strlen(conn)>=129)return;
 unsigned i=0;while(i<r->count){vf_voice_entry *e=&r->entries[i];if(!strcmp(e->uid,uid)&&!strcmp(e->guild,guild)&&!strcmp(e->conn,conn))break;i++;}
 if(!*channel){if(i<r->count)r->entries[i]=r->entries[--r->count];return;}
 if(i==r->count){if(r->count==VF_ROSTER_MAX)return;r->count++;}
 vf_voice_entry *e=&r->entries[i];memset(e,0,sizeof *e);
 snprintf(e->uid,sizeof e->uid,"%s",uid);snprintf(e->guild,sizeof e->guild,"%s",guild);snprintf(e->channel,sizeof e->channel,"%s",channel);snprintf(e->conn,sizeof e->conn,"%s",conn);
 e->streaming=streaming;e->video=video;e->muted=muted;e->deaf=deaf;
}
