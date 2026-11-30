/* REST adapter for the original ThePurpleChat browser ABI. No Discord transport. */
#include "fluxer.h"
#include "api/discord.h"
#include "model/store.h"
#include "ui/browser.h"
#include "console.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include "media_policy.h"
#include "tls/https_get.h"
#include "net_common.h"
#include <psp2/kernel/rng.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <mbedtls/base64.h>
#include "tls/ws_client.h"
static vf_session session;
static SceUID mux=-1;
int vf_media_auth(char *out,size_t cap){if(!vf_token(session.token)||cap<sizeof session.token+16)return 0;return snprintf(out,cap,"Authorization: %s",session.token)>0;}
static const char *str(json_t *j,const char *k){const char *s=json_string_value(json_object_get(j,k));return s?s:"";}
static void cp(char *d,size_t n,const char *v){snprintf(d,n,"%s",v?v:"");}
static json_t *call(const char *m,const char *p,json_t *body,int *status){
 if(mux<0){*status=-1;return NULL;}
 sceKernelLockMutex(mux,1,NULL);json_t *j=vf_request(&session,m,p,body,1);*status=(int)session.http;sceKernelUnlockMutex(mux,1);return j;
}
static int request_status(const char *m,const char *p,json_t *body){int rc;json_t *j=call(m,p,body,&rc);if(j)json_decref(j);return rc;}
static const char *name(json_t *j){const char *s=str(j,"global_name");return *s?s:str(j,"username");}
static int ext_is(const char *name,const char *ext){size_t a=strlen(name),b=strlen(ext);return a>=b&&!strcasecmp(name+a-b,ext);}
static const char *asset_url(json_t *j){const char *p=str(j,"proxy_url");if(vf_media_url(p))return p;p=str(j,"proxy_src");if(vf_media_url(p))return p;p=str(j,"url");return vf_media_url(p)?p:"";}
static int dimension(json_t *j,const char *k){json_int_t n=json_integer_value(json_object_get(j,k));return n>0&&n<=8192?(int)n:0;}
static void parse_assets(json_t *j,message *m){
 json_t *arr=json_object_get(j,"attachments");size_t i;json_t *a;
 json_array_foreach(arr,i,a){
  const char *file=str(a,"filename"),*ct=str(a,"content_type"),*url=asset_url(a);if(!*url||strlen(url)>=sizeof m->video_url)continue;
  int image=!strncmp(ct,"image/",6)||ext_is(file,".png")||ext_is(file,".jpg")||ext_is(file,".jpeg")||ext_is(file,".webp")||ext_is(file,".gif");
  int audio=ext_is(file,".ogg")||ext_is(file,".opus")||ext_is(file,".wav")||!strncmp(ct,"audio/ogg",9)||!strncmp(ct,"audio/wav",9)||!strcmp(ct,"audio/x-wav")||!strcmp(ct,"audio/opus");
  int video=ext_is(file,".mp4")||!strcmp(ct,"video/mp4");
  if(image&&!m->has_image){m->has_image=true;cp(m->image_url,sizeof m->image_url,url);m->img_w=dimension(a,"width");m->img_h=dimension(a,"height");}
  else if(!m->has_audio&&!m->has_video&&(audio||video)){m->has_audio=audio;m->has_video=video;cp(m->video_url,sizeof m->video_url,url);cp(m->file_name,sizeof m->file_name,file);m->file_size=json_integer_value(json_object_get(a,"size"));if(video){m->img_w=dimension(a,"width");m->img_h=dimension(a,"height");}}
  else if(!m->has_file&&!m->has_audio&&!m->has_video&&!image){m->has_file=true;cp(m->file_name,sizeof m->file_name,file);m->file_size=json_integer_value(json_object_get(a,"size"));}
 }
 if(m->has_audio)m->has_file=true;else if(m->has_video)m->has_file=false;
 if(!m->has_image&&!m->has_video&&!m->has_audio){
  json_t *embs=json_object_get(j,"embeds");size_t z;json_t *emb;
  json_array_foreach(embs,z,emb){
   json_t *v=json_object_get(emb,"video"),*im=json_object_get(emb,"image");
   const char *url=asset_url(v),*ct=str(v,"content_type");
   if(*url&&strlen(url)<sizeof m->video_url&&(!strncmp(ct,"video/mp4",9)||strstr(url,".mp4"))){m->has_video=true;cp(m->video_url,sizeof m->video_url,url);m->img_w=dimension(v,"width");m->img_h=dimension(v,"height");break;}
   if(!im)im=json_object_get(emb,"thumbnail");
   url=asset_url(im);if(!*url){im=emb;url=asset_url(emb);}
   if(*url&&strlen(url)<sizeof m->image_url){m->has_image=true;cp(m->image_url,sizeof m->image_url,url);m->img_w=dimension(im,"width");m->img_h=dimension(im,"height");break;}
  }
 }
 console_dbgf("[media] mapped image=%d video=%d audio=%d file=%d",m->has_image,m->has_video,m->has_audio,m->has_file);
}
static void parse_message(json_t *j,message *m){
 memset(m,0,sizeof *m);json_t *a=json_object_get(j,"author");
 cp(m->id,sizeof m->id,str(j,"id"));cp(m->channel_id,sizeof m->channel_id,str(j,"channel_id"));
 cp(m->author,sizeof m->author,name(a));cp(m->author_id,sizeof m->author_id,str(a,"id"));cp(m->avatar,sizeof m->avatar,str(a,"avatar"));
 cp(m->content,sizeof m->content,str(j,"content"));cp(m->timestamp,sizeof m->timestamp,str(j,"timestamp"));
 m->is_bot=json_is_true(json_object_get(a,"bot"));m->type=(int)json_integer_value(json_object_get(j,"type"));m->edited=*str(j,"edited_timestamp")!=0;parse_assets(j,m);
 json_t *rs=json_object_get(j,"reactions");size_t ri;json_t *rv;json_array_foreach(rs,ri,rv){if(m->reaction_count>=MAX_REACTIONS)break;json_t *e=json_object_get(rv,"emoji");reaction *rr=&m->reactions[m->reaction_count++];cp(rr->name,sizeof rr->name,str(e,"name"));cp(rr->emoji_id,sizeof rr->emoji_id,str(e,"id"));rr->animated=json_is_true(json_object_get(e,"animated"));rr->me=json_is_true(json_object_get(rv,"me"));rr->count=(int)json_integer_value(json_object_get(rv,"count"));}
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
static void upsert_msg(const message *m);
static int send(const char *cid,const char *text,const char *reply){
 if(!vf_id(cid)||!text||!*text||(reply&&!vf_id(reply)))return -1;
 char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages",cid);
 json_t *body=json_pack("{s:s,s:{s:[]}}","content",text,"allowed_mentions","parse");if(!body)return -1;
 if(reply)json_object_set_new(body,"message_reference",json_pack("{s:s,s:s}","message_id",reply,"channel_id",cid));
 int rc;json_t *j=call("POST",p,body,&rc);json_decref(body);
 if(j){message m;parse_message(j,&m);if(vf_id(m.id)){store_lock();if(!strcmp(cid,store_open_channel()))upsert_msg(&m);store_unlock();}json_decref(j);}return rc;
}
int discord_send_message(const char *cid,const char *content,const char *token,const char *ca){return send(cid,content,NULL);}
int discord_send_reply(const char *cid,const char *content,const char *reply,const char *token,const char *ca){return send(cid,content,reply);}
int discord_edit_message(const char *cid,const char *mid,const char *content,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid)||!content)return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);json_t *b=json_pack("{s:s,s:{s:[]}}","content",content,"allowed_mentions","parse");if(!b)return -1;int rc=request_status("PATCH",p,b);json_decref(b);return rc;
}
int discord_delete_message_api(const char *cid,const char *mid,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid))return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);return request_status("DELETE",p,NULL);
}
int discord_ack_message(const char *cid,const char *mid,const char *token,const char *ca){if(!vf_id(cid)||!vf_id(mid))return -1;json_t *b=json_pack("{s:[{s:s,s:s}]}","read_states","channel_id",cid,"message_id",mid);if(!b)return -1;int rc=request_status("POST","/v1/read-states/ack-bulk",b);json_decref(b);return rc;}
int discord_get_relationships(discord_relationship *out,int max,const char *token,const char *ca){
 int rc;json_t *j=call("GET","/v1/users/@me/relationships",NULL,&rc);if(!json_is_array(j)){if(j)json_decref(j);return -1;}int n=0;size_t i;json_t *v;json_array_foreach(j,i,v){if(n>=max)break;json_t *u=json_object_get(v,"user");const char *id=str(u,"id");if(!vf_id(id))id=str(v,"id");if(!vf_id(id))continue;discord_relationship *r=&out[n++];memset(r,0,sizeof *r);cp(r->id,sizeof r->id,id);cp(r->name,sizeof r->name,name(u));snprintf(r->username,sizeof r->username,"%s%s%s",str(u,"username"),*str(u,"discriminator")?"#":"",str(u,"discriminator"));cp(r->avatar,sizeof r->avatar,str(u,"avatar"));r->type=(int)json_integer_value(json_object_get(v,"type"));}json_decref(j);return n;
}
static void add_dm(json_t *v){
 const char *id=str(v,"id");if(!vf_id(id))return;json_t *u=json_array_get(json_object_get(v,"recipients"),0);const char *n=str(v,"name");if(!*n)n=name(u);
 int type=(int)json_integer_value(json_object_get(v,"type"));store_add_dm(id,*n?n:"Direct message",type,type==3?str(v,"icon"):str(u,"avatar"),str(u,"id"),str(v,"last_message_id"));
}
int discord_open_dm(const char *uid,char *out,size_t cap,const char *token,const char *ca){
 if(!vf_id(uid)||!out||cap<24)return -1;json_t *body=json_pack("{s:s}","recipient_id",uid);if(!body)return -1;int rc;json_t *j=call("POST","/v1/users/@me/channels",body,&rc);json_decref(body);
 if(j){const char *id=str(j,"id");if(vf_id(id)){cp(out,cap,id);store_lock();if(!store_find_channel(id))add_dm(j);store_unlock();}else rc=-1;json_decref(j);}return rc;
}
/* Polling fallback until the Fluxer Gateway is ported. All requests are
 * read-only and serialized with foreground REST. No history reset. */
static int idcmp(const char *a,const char *b){size_t x=strlen(a),y=strlen(b);return x!=y?(x>y?1:-1):strcmp(a,b);}
static void upsert_msg(const message *m){
 int n=0;message *ms=store_messages(&n);
 for(int i=0;i<n;i++)if(!strcmp(ms[i].id,m->id)){if(memcmp(&ms[i],m,sizeof *m)){ms[i]=*m;store_touch();}return;}
 if(!n||idcmp(m->id,ms[n-1].id)>0)store_push_message(m);
}
static int sync_chat(void){
 char cid[24];unsigned gen,rev;int busy;
 store_lock();cp(cid,sizeof cid,store_open_channel());gen=store_open_generation();rev=store_msg_rev();busy=store_msg_loading();store_unlock();
 if(busy||!vf_id(cid))return 0;
 char path[96];snprintf(path,sizeof path,"/v1/channels/%s/messages?limit=50",cid);
 int rc;json_t *j=call("GET",path,NULL,&rc);
 if(!json_is_array(j)){if(j)json_decref(j);return rc;}
 int n=(int)json_array_size(j);if(n>50){json_decref(j);return -1;}
 /* Reject stale replies if foreground send, reload, or channel switch won. */
 store_lock();
 if(gen!=store_open_generation()||strcmp(cid,store_open_channel())||rev!=store_msg_rev()||store_msg_loading()){store_unlock();json_decref(j);return 200;}
 int count=0;message *ms=store_messages(&count);char newest[24]="";if(count)cp(newest,sizeof newest,ms[count-1].id);
 // Only reconcile deletions in the authoritative window, never earlier history.
 const char *low=n?str(json_array_get(j,n-1),"id"):"";
 if(vf_id(low)){
  for(int i=count-1;i>=0;i--){if(idcmp(ms[i].id,low)<0)continue;int found=0;for(int k=0;k<n;k++)if(!strcmp(ms[i].id,str(json_array_get(j,k),"id"))){found=1;break;}if(!found){char id[24];cp(id,sizeof id,ms[i].id);store_delete_message(id);}}
 }else if(!n){store_clear_messages();}
 int added=0;
 for(int k=n-1;k>=0;k--){message m;parse_message(json_array_get(j,k),&m);if(!vf_id(m.id))continue;if(!newest[0]||idcmp(m.id,newest)>0)added++;upsert_msg(&m);}
 if(n){const char *mid=str(json_array_get(j,0),"id");channel *c=store_find_channel(cid);if(c&&vf_id(mid)&&idcmp(mid,c->last_message_id)>0){cp(c->last_message_id,sizeof c->last_message_id,mid);store_touch();}}
 store_unlock();json_decref(j);if(added)console_logf("[sync] new messages=%d",added);return 200;
}
static int sync_dms(void){
 int rc;json_t *j=call("GET","/v1/users/@me/channels",NULL,&rc);
 if(!json_is_array(j)){if(j)json_decref(j);return rc;}
 size_t i;json_t *v;store_lock();
 json_array_foreach(j,i,v){const char *id=str(v,"id"),*last=str(v,"last_message_id");if(!vf_id(id))continue;channel *c=store_find_channel(id);
  if(!c){add_dm(v);store_touch();continue;}
  if(vf_id(last)&&idcmp(last,c->last_message_id)>0){if(strcmp(id,store_open_channel()))store_bump_unread(id,last,false);else{cp(c->last_message_id,sizeof c->last_message_id,last);store_touch();}}
 }
 store_unlock();json_decref(j);return 200;
}
static int sync_worker(SceSize n,void *arg){
 (void)n;(void)arg;unsigned delay=5000;unsigned long long nextdm=0;
 for(;;){
  sceKernelDelayThread(delay*1000);
  if(!net_is_connected()){delay=10000;continue;}
  int rc=sync_chat();unsigned long long now=sceKernelGetProcessTimeWide()/1000ull;
  if(rc!=429&&rc!=401&&now>=nextdm){int d=sync_dms();nextdm=now+30000;if(d!=200)rc=d;}
  if(rc==401){console_logf("[sync] session rejected");break;}
  if(rc==429||rc<0||rc>=500){delay=delay<30000?delay*2:60000;if(delay>60000)delay=60000;}else delay=5000;
 }
 return sceKernelExitDeleteThread(0);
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
 store_lock();store_set_ready(true);store_touch();store_unlock();console_logf("[port] bootstrap finished");SceUID t=sceKernelCreateThread("vf_sync",sync_worker,0x75,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);if(t>=0&&sceKernelStartThread(t,0,NULL)<0)sceKernelDeleteThread(t);return sceKernelExitDeleteThread(0);
}
int vf_port_start(const vf_session *s,const char *ca){
 session=*s;mux=sceKernelCreateMutex("vf_rest",0,0,NULL);if(mux<0)return -1;store_init();browser_init(s->token,ca);
 SceUID th=sceKernelCreateThread("vf_bootstrap",bootstrap,0x60,0x100000,0,0,NULL);if(th<0)return -1;if(sceKernelStartThread(th,0,NULL)<0){sceKernelDeleteThread(th);return -1;}return 0;
}

static const char *media_type(const char *f){if(ext_is(f,".wav"))return "audio/wav";if(ext_is(f,".jpg")||ext_is(f,".jpeg"))return "image/jpeg";if(ext_is(f,".png"))return "image/png";if(ext_is(f,".gif"))return "image/gif";if(ext_is(f,".webp"))return "image/webp";if(ext_is(f,".mp4"))return "video/mp4";if(ext_is(f,".ogg")||ext_is(f,".opus"))return "audio/ogg";return "application/octet-stream";}
/* Direct multipart upload for explicit recordings and other small attachments. */
int discord_send_bytes(const char *cid,const char *content,const void *data,int len,const char *filename,const char *token,const char *ca){
 (void)token;if(!vf_id(cid)||!data||len<=0||len>8*1024*1024||!filename||strlen(filename)>63||strpbrk(filename,"\r\n\"/\\")||!vf_token(session.token))return -1;
 unsigned char rnd[16];if(sceKernelGetRandomNumber(rnd,sizeof rnd)<0)return -1;
 char boundary[48]="VitaFlux";for(int i=0;i<16;i++)snprintf(boundary+8+i*2,3,"%02x",rnd[i]);
 json_t *meta=json_pack("{s:s,s:[{s:i,s:s}],s:{s:[]}}","content",content?content:"","attachments","id",0,"filename",filename,"allowed_mentions","parse");
 if(!meta)return -1;char *payload=json_dumps(meta,JSON_COMPACT);json_decref(meta);if(!payload)return -1;
 const char *mime=media_type(filename);
 char prefix[8192],tail[80],ct[128],url[1024],auth[544];
 int n=snprintf(prefix,sizeof prefix,"--%s\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n",boundary,payload,boundary,filename,mime);
 vf_clear(payload,strlen(payload));free(payload);
 int t=snprintf(tail,sizeof tail,"\r\n--%s--\r\n",boundary);
 if(n<0||n>=(int)sizeof prefix||t<0||t>=(int)sizeof tail||!vf_media_auth(auth,sizeof auth))return -1;
 if(snprintf(url,sizeof url,"%s/v1/channels/%s/messages",session.api,cid)>=(int)sizeof url){vf_clear(auth,sizeof auth);return -1;}
 snprintf(ct,sizeof ct,"Content-Type: multipart/form-data; boundary=%s",boundary);
 unsigned char *body=malloc((size_t)n+len+t);if(!body){vf_clear(auth,sizeof auth);return -1;}
 memcpy(body,prefix,n);memcpy(body+n,data,len);memcpy(body+n+len,tail,t);
 const char *headers[]={auth,ct,"Accept: application/json",NULL};unsigned char *out=NULL;int outn=0;long http=0;
 net_lock();int rc=https_request("POST",url,ca,headers,body,n+len+t,&out,&outn,&http,1024*1024);net_unlock();
 vf_clear(auth,sizeof auth);vf_clear(body,(size_t)n+len+t);free(body);
 if(rc==0&&http>=200&&http<300&&out){json_t *j=json_loadb((char*)out,outn,JSON_REJECT_DUPLICATES,NULL);if(j){message m;parse_message(j,&m);if(vf_id(m.id)){store_lock();if(!strcmp(cid,store_open_channel()))upsert_msg(&m);store_unlock();}json_decref(j);}}
 if(out){vf_clear(out,outn>0?(size_t)outn:0);free(out);}console_logf("[media] upload HTTP=%ld transport=%d",http,rc);return rc<0?-1:(int)http;
}

/* File upload: stream selected file without allocating its full size. */
typedef struct {SceUID fd;const char *prefix,*tail;int pn,tn,size,pos;discord_upload_progress progress;} vf_upload;
static int file_reader(void *ctx,unsigned char *buf,int cap){
 vf_upload *u=ctx;int off=u->pos,n=0;
 if(off<u->pn){n=u->pn-off;if(n>cap)n=cap;memcpy(buf,u->prefix+off,n);}
 else if(off<u->pn+u->size){n=u->pn+u->size-off;if(n>cap)n=cap;n=sceIoRead(u->fd,buf,n);}
 else{off-=u->pn+u->size;n=u->tn-off;if(n>cap)n=cap;if(n>0)memcpy(buf,u->tail+off,n);}
 if(n>0)u->pos+=n;return n;
}
static void file_progress(void *ctx,int sent,int total){vf_upload *u=ctx;if(u->progress)u->progress(sent,total);}
static int upload_file(const char *cid,const char *content,const char *path,const char *ca,discord_upload_progress progress){
 if(!vf_id(cid)||!path||strncmp(path,"ux0:",4)||strstr(path,"/../")||strpbrk(path,"\r\n"))return -1;
 SceIoStat st;memset(&st,0,sizeof st);if(sceIoGetstat(path,&st)<0||st.st_size<=0||st.st_size>20000000)return -1;
 const char *base=strrchr(path,'/');base=base?base+1:path+4;char file[64];size_t j=0;
 for(size_t i=0;base[i]&&j<sizeof file-1;i++){unsigned char c=base[i];file[j++]=(c>=32&&c<127&&c!='"'&&c!='\\'&&c!='/'&&c!=':')?c:'_';}file[j]=0;if(!j)return -1;
 unsigned char rnd[16];if(sceKernelGetRandomNumber(rnd,sizeof rnd)<0)return -1;
 char boundary[48]="VitaFlux";for(int i=0;i<16;i++)snprintf(boundary+8+i*2,3,"%02x",rnd[i]);
 json_t *b=json_pack("{s:s,s:[{s:i,s:s}],s:{s:[]}}","content",content?content:"","attachments","id",0,"filename",file,"allowed_mentions","parse");
 if(!b)return -1;char *payload=json_dumps(b,JSON_COMPACT);json_decref(b);if(!payload)return -1;
 char prefix[8192],tail[80],ct[128],url[1024],auth[544];
 int pn=snprintf(prefix,sizeof prefix,"--%s\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n",boundary,payload,boundary,file,media_type(file));free(payload);
 int tn=snprintf(tail,sizeof tail,"\r\n--%s--\r\n",boundary);
 if(pn<0||pn>=(int)sizeof prefix||tn<0||tn>=(int)sizeof tail||!vf_media_auth(auth,sizeof auth))return -1;
 snprintf(url,sizeof url,"%s/v1/channels/%s/messages",session.api,cid);snprintf(ct,sizeof ct,"Content-Type: multipart/form-data; boundary=%s",boundary);
 SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0){vf_clear(auth,sizeof auth);return -1;}
 vf_upload u={fd,prefix,tail,pn,tn,(int)st.st_size,0,progress};const char *headers[]={auth,ct,"Accept: application/json",NULL};long http=0;
 net_lock();int rc=https_request_stream("POST",url,ca,headers,pn+tn+u.size,file_reader,file_progress,&u,&http,1024*1024);net_unlock();sceIoClose(fd);vf_clear(auth,sizeof auth);
 console_logf("[media] file upload HTTP=%ld transport=%d",http,rc);return rc<0?-1:(int)http;
}
int discord_send_file(const char *cid,const char *content,const char *path,const char *token,const char *ca){return upload_file(cid,content,path,ca,NULL);}
int discord_send_video(const char *cid,const char *path,const char *token,const char *ca,discord_upload_progress progress){return upload_file(cid,"",path,ca,progress);}
static int owned_body(const char *method,const char *path,json_t *b){if(!b)return -1;int rc=request_status(method,path,b);json_decref(b);return rc;}
int discord_get_me(const char *token,const char *ca,discord_user *out){if(!out)return -1;int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);if(j){memset(out,0,sizeof *out);cp(out->id,sizeof out->id,str(j,"id"));cp(out->username,sizeof out->username,str(j,"username"));cp(out->global_name,sizeof out->global_name,str(j,"global_name"));cp(out->avatar,sizeof out->avatar,str(j,"avatar"));json_decref(j);}return rc;}
void discord_json_to_message(json_t *j,message *out){if(out)parse_message(j,out);}
static int profile_field(const char *key,const char *value){if(!value)return -1;json_t *b=json_object();if(!b)return -1;json_object_set_new(b,key,*value?json_string(value):json_null());int rc;json_t *j=call("PATCH","/v1/users/@me",b,&rc);json_decref(b);if(j){store_lock();store_set_me(str(j,"username"),str(j,"global_name"),str(j,"id"),str(j,"avatar"));store_touch();store_unlock();json_decref(j);}return rc;}
int discord_set_bio(const char *bio,const char *token,const char *ca){return profile_field("bio",bio);}
int discord_set_global_name(const char *name,const char *token,const char *ca){return profile_field("global_name",name);}
int discord_set_avatar(const char *path,const char *token,const char *ca){
 if(!path||strncmp(path,"ux0:",4))return -1;SceIoStat st;if(sceIoGetstat(path,&st)<0||st.st_size<8||st.st_size>2*1024*1024)return -1;
 size_t n=(size_t)st.st_size,cap=4*((n+2)/3)+64,olen=0;unsigned char *raw=malloc(n),*enc=malloc(cap);if(!raw||!enc){free(raw);free(enc);return -1;}
 SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);size_t off=0;if(fd>=0){while(off<n){int got=sceIoRead(fd,raw+off,n-off);if(got<=0)break;off+=got;}sceIoClose(fd);}
 int rc=-1;if(off==n){const char *mime=raw[0]==0xff&&raw[1]==0xd8?"image/jpeg":!memcmp(raw,"\x89PNG",4)?"image/png":NULL;if(mime){int hdr=snprintf((char*)enc,cap,"data:%s;base64,",mime);if(!mbedtls_base64_encode(enc+hdr,cap-hdr,&olen,raw,n))rc=profile_field("avatar",(char*)enc);}}
 vf_clear(raw,n);vf_clear(enc,cap);free(raw);free(enc);return rc;
}
int discord_get_user_profile(const char *uid,const char *gid,const char *token,const char *ca,char *bio,size_t cap,unsigned *accent,discord_profile_extra *extra){
 if(!vf_id(uid))return -1;char p[160];snprintf(p,sizeof p,"/v1/users/%s/profile%s%s",uid,vf_id(gid)?"?guild_id=":"",vf_id(gid)?gid:"");int rc;json_t *j=call("GET",p,NULL,&rc);if(j){json_t *prof=json_object_get(j,"user_profile");if(!prof)prof=j;if(bio&&cap)cp(bio,cap,str(prof,"bio"));if(accent)*accent=(unsigned)json_integer_value(json_object_get(prof,"accent_color"));if(extra){memset(extra,0,sizeof *extra);cp(extra->banner,sizeof extra->banner,str(prof,"banner"));json_t *arr=json_object_get(j,"mutual_guilds");size_t i;json_t *v;json_array_foreach(arr,i,v){if(extra->n_guilds>=16)break;if(vf_id(str(v,"id")))cp(extra->guild_ids[extra->n_guilds++],24,str(v,"id"));}}json_decref(j);}return rc;
}
static int relation(const char *method,const char *uid,int type){if(!vf_id(uid))return -1;char path[100];snprintf(path,sizeof path,"/v1/users/@me/relationships/%s",uid);return type?owned_body(method,path,json_pack("{s:i}","type",type)):request_status(method,path,NULL);}
int discord_friend_accept(const char *uid,const char *t,const char *c){return relation("PUT",uid,1);}
int discord_friend_block(const char *uid,const char *t,const char *c){return relation("PUT",uid,2);}
int discord_friend_remove(const char *uid,const char *t,const char *c){return relation("DELETE",uid,0);}
int discord_friend_add(const char *tag,const char *t,const char *c){if(!tag||!*tag||strlen(tag)>37)return -1;char name[40];cp(name,sizeof name,tag);char *d=strrchr(name,'#');if(d){*d++=0;if(!*d||strlen(d)>4||strspn(d,"0123456789")!=strlen(d))return -1;}return owned_body("POST","/v1/users/@me/relationships",d?json_pack("{s:s,s:s}","username",name,"discriminator",d):json_pack("{s:s}","username",name));}
int discord_set_note(const char *uid,const char *note,const char *t,const char *c){if(!vf_id(uid)||!note||strlen(note)>256)return -1;char p[100];snprintf(p,sizeof p,"/v1/users/@me/notes/%s",uid);return owned_body("PUT",p,json_pack("{s:s}","note",note));}
static int pct(const char *s,char *out,size_t cap){if(!s||!*s||strlen(s)>64||cap<strlen(s)*3+1)return 0;const char *hex="0123456789ABCDEF";size_t n=0;for(;*s;s++){unsigned char c=*s;if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-')out[n++]=c;else{out[n++]='%';out[n++]=hex[c>>4];out[n++]=hex[c&15];}}out[n]=0;return 1;}
int discord_react(const char *cid,const char *mid,const char *emoji,bool add,const char *t,const char *c){char e[200],p[360];if(!vf_id(cid)||!vf_id(mid)||!pct(emoji,e,sizeof e))return -1;snprintf(p,sizeof p,"/v1/channels/%s/messages/%s/reactions/%s/@me",cid,mid,e);return request_status(add?"PUT":"DELETE",p,NULL);}
int discord_pin_message(const char *cid,const char *mid,int pin,const char *t,const char *c){if(!vf_id(cid)||!vf_id(mid))return -1;char p[120];snprintf(p,sizeof p,"/v1/channels/%s/pins/%s",cid,mid);return request_status(pin?"PUT":"DELETE",p,NULL);}
int discord_get_pins(const char *cid,message *out,int max,const char *t,const char *c){if(!vf_id(cid)||!out||max<=0)return -1;char p[100];snprintf(p,sizeof p,"/v1/channels/%s/messages/pins?limit=%d",cid,max>50?50:max);int rc,n=0;json_t *j=call("GET",p,NULL,&rc);if(!j)return -1;json_t *arr=json_object_get(j,"items");size_t i;json_t *v;json_array_foreach(arr,i,v){if(n>=max)break;json_t *m=json_object_get(v,"message");if(json_is_object(m))parse_message(m,&out[n++]);}json_decref(j);return n;}
int discord_search_messages(int guild,const char *id,const char *query,message *out,int max,const char *t,const char *c){if(!vf_id(id)||!query||!*query||!out||max<=0)return -1;json_t *b=json_pack("{s:s,s:s,s:i}","content",query,guild?"context_guild_id":"context_channel_id",id,"hits_per_page",max>25?25:max);if(!b)return -1;int rc,n=0;json_t *j=call("POST","/v1/search/messages",b,&rc);json_decref(b);if(!j)return -1;size_t i;json_t *v;json_array_foreach(json_object_get(j,"messages"),i,v){if(n>=max)break;parse_message(v,&out[n++]);}json_decref(j);return n;}
int discord_create_group_dm(const char recipients[][24],int count,char *out,size_t cap,const char *t,const char *c){if(count<2||count>9||!out||cap<24)return -1;json_t *arr=json_array();if(!arr)return -1;for(int i=0;i<count;i++){if(!vf_id(recipients[i])){json_decref(arr);return -1;}json_array_append_new(arr,json_string(recipients[i]));}json_t *b=json_pack("{s:o}","recipients",arr);if(!b)return -1;int rc;json_t *j=call("POST","/v1/users/@me/channels",b,&rc);json_decref(b);if(j){if(vf_id(str(j,"id"))){cp(out,cap,str(j,"id"));store_lock();if(!store_find_channel(out))add_dm(j);store_touch();store_unlock();}else rc=-1;json_decref(j);}return rc;}
static int invite_path(const char *code,char *p,size_t cap){if(!code||!*code||strlen(code)>64||strspn(code,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=strlen(code))return 0;snprintf(p,cap,"/v1/invites/%s",code);return 1;}
int discord_join_invite(const char *code,const char *t,const char *c){char p[100];if(!invite_path(code,p,sizeof p))return -1;return owned_body("POST",p,json_object());}
int discord_get_invite(const char *code,discord_invite *out,const char *t,const char *c){char p[100];if(!out||!invite_path(code,p,sizeof p))return -1;int rc;json_t *j=call("GET",p,NULL,&rc);if(j){memset(out,0,sizeof *out);json_t *g=json_object_get(j,"guild");cp(out->code,sizeof out->code,str(j,"code"));cp(out->guild_id,sizeof out->guild_id,str(g,"id"));cp(out->name,sizeof out->name,str(g,"name"));cp(out->icon,sizeof out->icon,str(g,"icon"));cp(out->splash,sizeof out->splash,str(g,"splash"));out->members=(int)json_integer_value(json_object_get(j,"approximate_member_count"));out->online=(int)json_integer_value(json_object_get(j,"approximate_presence_count"));json_decref(j);}return rc;}
int discord_create_invite(const char *cid,char *out,size_t cap,const char *t,const char *c){if(!vf_id(cid)||!out||!cap)return -1;char p[100];snprintf(p,sizeof p,"/v1/channels/%s/invites",cid);int rc;json_t *b=json_object(),*j=call("POST",p,b,&rc);json_decref(b);if(j){cp(out,cap,str(j,"code"));json_decref(j);}return rc;}
int discord_leave_guild(const char *gid,const char *t,const char *c){if(!vf_id(gid))return -1;char p[100];snprintf(p,sizeof p,"/v1/users/@me/guilds/%s",gid);return request_status("DELETE",p,NULL);}
int discord_create_guild(const char *name,const char *t,const char *c){if(!name||!*name)return -1;return owned_body("POST","/v1/guilds",json_pack("{s:s}","name",name));}
static int member_path(char *p,size_t cap,const char *gid,const char *uid,const char *kind){if(!vf_id(gid)||!vf_id(uid))return 0;snprintf(p,cap,"/v1/guilds/%s/%s/%s",gid,kind,uid);return 1;}
int discord_kick_member(const char *g,const char *u,const char *t,const char *c){char p[120];return member_path(p,sizeof p,g,u,"members")?request_status("DELETE",p,NULL):-1;}
int discord_ban_member(const char *g,const char *u,const char *t,const char *c){char p[120];return member_path(p,sizeof p,g,u,"bans")?owned_body("PUT",p,json_object()):-1;}
int discord_timeout_member(const char *g,const char *u,const char *iso,const char *t,const char *c){char p[120];if(!member_path(p,sizeof p,g,u,"members"))return -1;json_t *b=json_object();if(!b)return -1;json_object_set_new(b,"communication_disabled_until",iso&&*iso?json_string(iso):json_null());return owned_body("PATCH",p,b);}
int discord_member_role(const char *g,const char *u,const char *role,int add,const char *t,const char *c){char p[180];if(!member_path(p,sizeof p,g,u,"members")||!vf_id(role))return -1;size_t n=strlen(p);snprintf(p+n,sizeof p-n,"/roles/%s",role);return request_status(add?"PUT":"DELETE",p,NULL);}
