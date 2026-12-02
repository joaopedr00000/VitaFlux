#include "persistent_cache.h"
#include "auth/privatefile.h"
#include "auth/tokenstore.h"
#include "fluxer.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#define ROOT "ux0:data/VitaFlux/cache/state-v1"
#define CAP (768u*1024u)
static SceUID cache_mux=-1;
static unsigned char key[32];
static char account[24];
int vf_cache_init(const char *uid){
 if(cache_mux>=0)return !strcmp(account,uid);
 if(!vf_id(uid)||!tokenstore_unlocked()||!tokenstore_account_key(uid,"state-cache-v1",key))return 0;
 sceIoMkdir(ROOT,0700);
 cache_mux=sceKernelCreateMutex("vf_state_cache",0,0,NULL);if(cache_mux<0){vf_clear(key,sizeof key);return 0;}
 snprintf(account,sizeof account,"%s",uid);return 1;
}
static int path_for(int kind,const char *scope,char path[256]){
 if(cache_mux<0||!vf_cache_slots(kind)||!vf_cache_scope_ok(scope))return 0;
 int n=snprintf(path,256,ROOT "/%s-%d-%02u.bin",account,kind,vf_cache_slot(kind,scope));
 return n>0&&n<256;
}
static json_t *read_locked(const char *path,int kind,const char *scope){
 unsigned char *buf=NULL;size_t n=0;
 if(privatefile_read(path,key,CAP,&buf,&n)!=1)return NULL;
 json_t *envelope=json_loadb((const char *)buf,n,JSON_REJECT_DUPLICATES,NULL);vf_clear(buf,n);free(buf);
 if(!envelope)return NULL;
 const char *stored=json_string_value(json_object_get(envelope,"scope"));
 json_t *data=json_object_get(envelope,"data");
 if(!vf_cache_same(kind,scope,(int)json_integer_value(json_object_get(envelope,"kind")),stored)||json_integer_value(json_object_get(envelope,"version"))!=1)data=NULL;
 if(data)json_incref(data);json_decref(envelope);return data;
}
json_t *vf_cache_read(int kind,const char *scope){
 char path[256];if(!path_for(kind,scope,path))return NULL;
 if(sceKernelLockMutex(cache_mux,1,NULL)<0)return NULL;
 json_t *data=read_locked(path,kind,scope);sceKernelUnlockMutex(cache_mux,1);return data;
}
void vf_cache_write(int kind,const char *scope,json_t *data){
 char path[256];if(!data||!path_for(kind,scope,path))return;
 if(sceKernelLockMutex(cache_mux,1,NULL)<0)return;
 /* Avoid repeated flash writes for identical REST responses. */
 json_t *old=read_locked(path,kind,scope);int same=old&&json_equal(old,data);if(old)json_decref(old);
 if(!same){
  json_t *e=json_pack("{s:i,s:i,s:s,s:O}","version",1,"kind",kind,"scope",scope,"data",data);
  char *buf=e?json_dumps(e,JSON_COMPACT):NULL;if(e)json_decref(e);
  if(buf){size_t n=strlen(buf);if(n<=CAP)privatefile_write(path,key,(const unsigned char *)buf,n);vf_clear(buf,n);free(buf);}
 }
 sceKernelUnlockMutex(cache_mux,1);
}
void vf_cache_forget(int kind,const char *scope){
 char path[256];if(!path_for(kind,scope,path)||sceKernelLockMutex(cache_mux,1,NULL)<0)return;
 json_t *old=read_locked(path,kind,scope);
 if(old){json_decref(old);sceIoRemove(path);char backup[264];snprintf(backup,sizeof backup,"%s.bak",path);sceIoRemove(backup);}
 sceKernelUnlockMutex(cache_mux,1);
}
