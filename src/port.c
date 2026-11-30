/* REST adapter for the original ThePurpleChat browser ABI. No Discord transport. */
#include "fluxer.h"
#include "api/discord.h"
#include "model/store.h"
#include "ui/browser.h"
#include "console.h"
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include "media_policy.h"
static vf_session session;
static SceUID mux=-1;
static const char *str(json_t *j,const char *k){const char *s=json_string_value(json_object_get(j,k));return s?s:"";}
static void cp(char *d,size_t n,const char *v){snprintf(d,n,"%s",v?v:"");}
static json_t *call(const char *m,const char *p,json_t *body,int *status){
 if(mux<0){*status=-1;return NULL;}
 sceKernelLockMutex(mux,1,NULL);json_t *j=vf_request(&session,m,p,body,1);*status=(int)session.http;sceKernelUnlockMutex(mux,1);return j;
}
static int request_status(const char *m,const char *p,json_t *body){int rc;json_t *j=call(m,p,body,&rc);if(j)json_decref(j);return rc;}
static const char *name(json_t *j){const char *s=str(j,"global_name");return *s?s:str(j,"username");}
static int ext_is(const char *name,const char *ext){size_t a=strlen(name),b=strlen(ext);return a>=b&&!strcasecmp(name+a-b,ext);}
static const char *asset_url(json_t *j){const char *p=str(j,"proxy_url");if(vf_media_url(p))return p;p=str(j,"url");return vf_media_url(p)?p:"";}
static int dimension(json_t *j,const char *k){json_int_t n=json_integer_value(json_object_get(j,k));return n>0&&n<=8192?(int)n:0;}
static void parse_assets(json_t *j,message *m){
 json_t *arr=json_object_get(j,"attachments");size_t i;json_t *a;
 json_array_foreach(arr,i,a){
  const char *file=str(a,"filename"),*ct=str(a,"content_type"),*url=asset_url(a);if(!*url||strlen(url)>=sizeof m->video_url)continue;
  int image=!strncmp(ct,"image/",6)||ext_is(file,".png")||ext_is(file,".jpg")||ext_is(file,".jpeg")||ext_is(file,".webp")||ext_is(file,".gif");
  int audio=ext_is(file,".ogg")||ext_is(file,".opus")||ext_is(file,".wav")||!strcmp(ct,"audio/ogg")||!strcmp(ct,"audio/wav");
  int video=ext_is(file,".mp4")||!strcmp(ct,"video/mp4");
  if(image&&!m->has_image){m->has_image=true;cp(m->image_url,sizeof m->image_url,url);m->img_w=dimension(a,"width");m->img_h=dimension(a,"height");}
  else if(!m->has_audio&&!m->has_video&&(audio||video)){m->has_audio=audio;m->has_video=video;cp(m->video_url,sizeof m->video_url,url);cp(m->file_name,sizeof m->file_name,file);m->file_size=json_integer_value(json_object_get(a,"size"));if(video){m->img_w=dimension(a,"width");m->img_h=dimension(a,"height");}}
  else if(!m->has_file&&!m->has_audio&&!m->has_video&&!image){m->has_file=true;cp(m->file_name,sizeof m->file_name,file);m->file_size=json_integer_value(json_object_get(a,"size"));}
 }
 if(m->has_audio)m->has_file=true;else if(m->has_video)m->has_file=false;
 if(!m->has_image&&!m->has_video){json_t *emb=json_array_get(json_object_get(j,"embeds"),0);json_t *im=json_object_get(emb,"image");if(!im)im=json_object_get(emb,"thumbnail");const char *url=asset_url(im);if(*url&&strlen(url)<sizeof m->image_url){m->has_image=true;cp(m->image_url,sizeof m->image_url,url);m->img_w=dimension(im,"width");m->img_h=dimension(im,"height");}}
}
static void parse_message(json_t *j,message *m){
 memset(m,0,sizeof *m);json_t *a=json_object_get(j,"author");
 cp(m->id,sizeof m->id,str(j,"id"));cp(m->channel_id,sizeof m->channel_id,str(j,"channel_id"));
 cp(m->author,sizeof m->author,name(a));cp(m->author_id,sizeof m->author_id,str(a,"id"));cp(m->avatar,sizeof m->avatar,str(a,"avatar"));
 cp(m->content,sizeof m->content,str(j,"content"));cp(m->timestamp,sizeof m->timestamp,str(j,"timestamp"));
 m->is_bot=json_is_true(json_object_get(a,"bot"));m->type=(int)json_integer_value(json_object_get(j,"type"));m->edited=*str(j,"edited_timestamp")!=0;parse_assets(j,m);
 json_t *ref=json_object_get(j,"referenced_message");if(json_is_object(ref)){m->is_reply=true;cp(m->reply_author,sizeof m->reply_author,name(json_object_get(ref,"author")));cp(m->reply_content,sizeof m->reply_content,str(ref,"content"));cp(m->reply_to_id,sizeof m->reply_to_id,str(ref,"id"));}
}
static int history(const char *cid,const char *anchor,unsigned gen,int older){
 if(!vf_id(cid)||(anchor&&*anchor&&!vf_id(anchor)))return -1;
 char path[180];snprintf(path,sizeof path,"/v1/channels/%s/messages?limit=50%s%s",cid,anchor&&*anchor?(older?"&before=":"&around="):"",anchor?anchor:"");
 console_logf("[port] history begin older=%d",older);int rc;json_t *j=call("GET",path,NULL,&rc);console_logf("[port] history HTTP=%d",rc);if(!json_is_array(j)){if(j)json_decref(j);return older?-1:rc==200?-1:rc;}
 int added=0;store_lock();
 if(gen==store_open_generation()&&!strcmp(cid,store_open_channel())){
 if(!older)store_clear_messages();
 int n=(int)json_array_size(j);for(int k=0;k<n;k++){int i=older?k:n-1-k;message m;parse_message(json_array_get(j,i),&m);if(!vf_id(m.id))continue;if(older){if(!store_prepend_message(&m))break;}else store_push_message(&m);added++;}
 }
 store_unlock();json_decref(j);console_logf("[port] history loaded=%d",added);return older?added:200;
}
int discord_get_messages(const char *cid,const char *around,const char *token,const char *ca,unsigned gen){return history(cid,around,gen,0);}
int discord_get_messages_before(const char *cid,const char *before,const char *token,const char *ca,unsigned gen){return history(cid,before,gen,1);}
static int send(const char *cid,const char *text,const char *reply){
 if(!vf_id(cid)||!text||!*text||(reply&&!vf_id(reply)))return -1;
 char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages",cid);
 json_t *body=json_pack("{s:s,s:{s:[]}}","content",text,"allowed_mentions","parse");if(!body)return -1;
 if(reply)json_object_set_new(body,"message_reference",json_pack("{s:s,s:s}","message_id",reply,"channel_id",cid));
 int rc;json_t *j=call("POST",p,body,&rc);json_decref(body);
 if(j){message m;parse_message(j,&m);if(vf_id(m.id)){store_lock();if(!strcmp(cid,store_open_channel()))store_push_message(&m);store_unlock();}json_decref(j);}return rc;
}
int discord_send_message(const char *cid,const char *content,const char *token,const char *ca){return send(cid,content,NULL);}
int discord_send_reply(const char *cid,const char *content,const char *reply,const char *token,const char *ca){return send(cid,content,reply);}
int discord_edit_message(const char *cid,const char *mid,const char *content,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid)||!content)return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);json_t *b=json_pack("{s:s,s:{s:[]}}","content",content,"allowed_mentions","parse");if(!b)return -1;int rc=request_status("PATCH",p,b);json_decref(b);return rc;
}
int discord_delete_message_api(const char *cid,const char *mid,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid))return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);return request_status("DELETE",p,NULL);
}
int discord_ack_message(const char *cid,const char *mid,const char *token,const char *ca){(void)cid;(void)mid;(void)token;(void)ca;return -1;}
int discord_get_relationships(discord_relationship *out,int max,const char *token,const char *ca){
 int rc;json_t *j=call("GET","/v1/users/@me/relationships",NULL,&rc);if(!json_is_array(j)){if(j)json_decref(j);return -1;}int n=0;size_t i;json_t *v;json_array_foreach(j,i,v){if(n>=max)break;json_t *u=json_object_get(v,"user");const char *id=str(u,"id");if(!vf_id(id))id=str(v,"id");if(!vf_id(id))continue;discord_relationship *r=&out[n++];memset(r,0,sizeof *r);cp(r->id,sizeof r->id,id);cp(r->name,sizeof r->name,name(u));cp(r->username,sizeof r->username,str(u,"username"));cp(r->avatar,sizeof r->avatar,str(u,"avatar"));r->type=(int)json_integer_value(json_object_get(v,"type"));}json_decref(j);return n;
}
static void add_dm(json_t *v){
 const char *id=str(v,"id");if(!vf_id(id))return;json_t *u=json_array_get(json_object_get(v,"recipients"),0);const char *n=str(v,"name");if(!*n)n=name(u);
 int type=(int)json_integer_value(json_object_get(v,"type"));store_add_dm(id,*n?n:"Direct message",type,type==3?str(v,"icon"):str(u,"avatar"),str(u,"id"),str(v,"last_message_id"));
}
int discord_open_dm(const char *uid,char *out,size_t cap,const char *token,const char *ca){
 if(!vf_id(uid)||!out||cap<24)return -1;json_t *body=json_pack("{s:s}","recipient_id",uid);if(!body)return -1;int rc;json_t *j=call("POST","/v1/users/@me/channels",body,&rc);json_decref(body);
 if(j){const char *id=str(j,"id");if(vf_id(id)){cp(out,cap,id);store_lock();if(!store_find_channel(id))add_dm(j);store_unlock();}else rc=-1;json_decref(j);}return rc;
}
static int bootstrap(SceSize n,void *arg){
 (void)n;(void)arg;int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);
 if(j){store_lock();store_set_me(str(j,"username"),str(j,"global_name"),str(j,"id"),str(j,"avatar"));store_unlock();json_decref(j);}
 j=call("GET","/v1/users/@me/channels",NULL,&rc);if(json_is_array(j)){store_lock();store_clear_dms();size_t i;json_t *v;json_array_foreach(j,i,v)add_dm(v);store_unlock();}if(j)json_decref(j);
 j=call("GET","/v1/users/@me/guilds",NULL,&rc);
 if(json_is_array(j)){
 char ids[MAX_GUILDS][24];int count=0;size_t i;json_t *v;store_lock();store_clear_guilds();
 json_array_foreach(j,i,v){const char *id=str(v,"id");if(count>=MAX_GUILDS)break;if(!vf_id(id))continue;if(store_add_guild(id,str(v,"name"),str(v,"icon")))cp(ids[count++],24,id);}
 store_unlock();
 for(int k=0;k<count;k++){
 char p[100];snprintf(p,sizeof p,"/v1/guilds/%s/channels",ids[k]);json_t *a=call("GET",p,NULL,&rc);if(json_is_array(a)){store_lock();guild *g=store_find_guild(ids[k]);if(g){size_t z;json_t *c;json_array_foreach(a,z,c){const char *id=str(c,"id");if(!vf_id(id))continue;store_add_channel(g,id,str(c,"name"),(int)json_integer_value(json_object_get(c,"type")),(int)json_integer_value(json_object_get(c,"position")),str(c,"parent_id"),str(c,"last_message_id"));}}store_touch();store_unlock();}if(a)json_decref(a);if(rc==429||rc==401)break;
 }
 }if(j)json_decref(j);
 store_lock();store_set_ready(true);store_touch();store_unlock();console_logf("[port] bootstrap finished");return sceKernelExitDeleteThread(0);
}
int vf_port_start(const vf_session *s,const char *ca){
 session=*s;mux=sceKernelCreateMutex("vf_rest",0,0,NULL);if(mux<0)return -1;store_init();browser_init(s->token,ca);
 SceUID th=sceKernelCreateThread("vf_bootstrap",bootstrap,0x60,0x100000,0,0,NULL);if(th<0)return -1;if(sceKernelStartThread(th,0,NULL)<0){sceKernelDeleteThread(th);return -1;}return 0;
}
