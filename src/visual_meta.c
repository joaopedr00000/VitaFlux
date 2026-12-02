#include "visual_meta.h"
#include "fluxer.h"
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
/* bounded ID-keyed atomic metadata; no private text stored, no extra textures */
#define N 2048
typedef struct {unsigned long long id;unsigned flags;} row;
static row bots[N],channels[N];
static volatile int guard;
static void lock(void){while(__atomic_exchange_n(&guard,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(100);}
static void unlock(void){__atomic_store_n(&guard,0,__ATOMIC_RELEASE);}
static row *slot(row *a,unsigned long long id,int create){
 unsigned k=(unsigned)((id^(id>>32))*2654435761u)%N;
 for(unsigned i=0;i<N;i++){row *r=&a[(k+i)%N];if(r->id==id)return r;if(!r->id){if(create){r->id=id;return r;}return NULL;}}
 if(create){a[k].id=id;a[k].flags=0;return &a[k];}return NULL;
}
static unsigned get(row *a,const char *id){if(!vf_id(id))return 0;lock();row *r=slot(a,strtoull(id,NULL,10),0);unsigned v=r?r->flags:0;unlock();return v;}
void vf_visual_bot_note(const char *id,int bot){if(!vf_id(id))return;lock();row *r=slot(bots,strtoull(id,NULL,10),1);if(r)r->flags=!!bot;unlock();}
int vf_visual_bot(const char *id){return !!get(bots,id);}
static unsigned long long perm(json_t *o,const char *key){json_t *v=json_object_get(o,key);const char *s=json_string_value(v);return s?strtoull(s,NULL,10):(unsigned long long)json_integer_value(v);}
void vf_visual_channel_note(const char *id,const char *gid,json_t *d){
 if(!vf_id(id))return;
 json_t *limit=json_object_get(d,"user_limit"),*over=json_object_get(d,"permission_overwrites");
 unsigned flags=get(channels,id);
 if(json_is_integer(limit)){long long n=json_integer_value(limit);flags=(flags&1u)|((unsigned)(n>0&&n<=999?n:0)<<1);}
 if(json_is_array(over)&&vf_id(gid)){flags&=~1u;size_t i;json_t *v;json_array_foreach(over,i,v){const char *who=json_string_value(json_object_get(v,"id"));if(who&&!strcmp(who,gid)&&(perm(v,"deny")&((1ULL<<20)|(1ULL<<10))))flags|=1u;}}
 lock();row *r=slot(channels,strtoull(id,NULL,10),1);if(r)r->flags=flags;unlock();
}
int vf_visual_locked(const char *id){return !!(get(channels,id)&1);}
int vf_visual_limit(const char *id){return (int)(get(channels,id)>>1);}

#define NAME_N 512
static struct {unsigned long long id;char name[80];} names[NAME_N];
static unsigned name_rev;
void vf_visual_name_note(const char *id,const char *name){
 if(!vf_id(id)||!name||!*name)return;
 unsigned long long n=strtoull(id,NULL,10);unsigned k=(unsigned)(n^(n>>32))%NAME_N;
 char clean[80];snprintf(clean,sizeof clean,"%s",name);
 for(char *p=clean;*p;p++)if((unsigned char)*p<32)*p=' ';
 lock();if(names[k].id!=n||strcmp(names[k].name,clean)){names[k].id=n;snprintf(names[k].name,sizeof names[k].name,"%s",clean);__atomic_add_fetch(&name_rev,1,__ATOMIC_RELEASE);}unlock();
}
int vf_visual_name(const char *id,char out[80]){
 out[0]=0;if(!vf_id(id))return 0;
 unsigned long long n=strtoull(id,NULL,10);unsigned k=(unsigned)(n^(n>>32))%NAME_N;
 lock();if(names[k].id==n)snprintf(out,80,"%s",names[k].name);unlock();return !!out[0];
}
unsigned vf_visual_name_revision(void){return __atomic_load_n(&name_rev,__ATOMIC_ACQUIRE);}
