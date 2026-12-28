/* REST adapter for the original ThePurpleChat browser ABI. No Discord transport. */
#include "fluxer.h"
#include "guild_panel.h"
#include "voice_security.h"
#include "voice_permissions.h"
#include "persistent_cache.h"
#include "folder_sync.h"
#include "mesh_signal.h"
#include "discovery_join.h"
#include "settings_extra.h"
#include "settings_rules.h"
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
#include "media/download_policy.h"
#include "upload_path.h"
#include <psp2/apputil.h>
#include "tls/https_get.h"
#include "net_common.h"
#include <psp2/kernel/rng.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <mbedtls/base64.h>
#include <mbedtls/md.h>
#include "tls/ws_client.h"
#include "gateway/gateway.h"
#include "voice/voice.h"
#include "livekit_probe.h"
#include "native_voice.h"
#include "native_video.h"
#include "visual_meta.h"
#include "flux_expressions.h"
#include "voice_roster.h"
#include "call_switch.h"
#include "social_features.h"
#include "model/settings.h"
#include "media/sounds.h"
#include <pthread.h>
extern int vf_rtc_pthread_ready(void);
#include "voice/voice_audio.h"
#include "background_voice.h"
/* UI facade for the native background transport (main thread owns IPC). */
extern int vf_bg_ui_active(void),vf_bg_ui_ready(void),vf_bg_ui_muted(void),vf_bg_ui_deafened(void);
extern void vf_bg_ui_stop(void),vf_bg_ui_set_mute(int),vf_bg_ui_set_deaf(int);
extern int vf_bg_ui_channel(char out[24]);
extern unsigned vf_bg_ui_elapsed(void);
extern int vf_bg_ui_p2p(void);
static void vf_voice_event(const char *event,json_t *d);
static int vf_voice_drain(ws_client *w);
static void vf_voice_disconnect(void);
static void vf_voice_error(json_t *d);
static vf_session session;
static SceUID mux=-1;
static int gw_ready;
static int vf_silent_calls;
static int upload_cancel;
void vf_upload_reset(void){__atomic_store_n(&upload_cancel,0,__ATOMIC_RELEASE);}
void vf_upload_cancel(void){__atomic_store_n(&upload_cancel,1,__ATOMIC_RELEASE);}
static char gw_ca[256];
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
static void vf_parse_attachment(json_t *a,message_attachment *m){
 memset(m,0,sizeof *m);const char *id=str(a,"id"),*file=str(a,"filename"),*ct=str(a,"content_type"),*url=str(a,"url"),*preview=asset_url(a);
 if(!vf_id(id))return;cp(m->id,sizeof m->id,id);cp(m->name,sizeof m->name,*file?file:"Attachment");
 m->size=json_integer_value(json_object_get(a,"size"));
 if(!strncmp(ct,"image/",6)||ext_is(file,".png")||ext_is(file,".jpg")||ext_is(file,".jpeg")||ext_is(file,".webp")||ext_is(file,".gif"))m->kind=1;
 else if(!strncmp(ct,"video/",6)||ext_is(file,".mp4"))m->kind=2;
 if(download_url_ok(url)&&strlen(url)<sizeof m->original)cp(m->original,sizeof m->original,url);
 if(m->kind&&vf_media_url(preview)&&strlen(preview)<sizeof m->preview)cp(m->preview,sizeof m->preview,preview);
 m->w=dimension(a,"width");m->h=dimension(a,"height");
}
static void parse_rich_embed(json_t *j,message *m){
 json_t *embeds=json_object_get(j,"embeds"),*e;size_t i;
 json_array_foreach(embeds,i,e){
  const char *title=str(e,"title"),*desc=str(e,"description"),*author=str(json_object_get(e,"author"),"name");
  json_t *fields=json_object_get(e,"fields");
  if(!*title&&!*desc&&!*author&&!json_array_size(fields))continue;
  m->has_embed=true;cp(m->embed_title,sizeof m->embed_title,title);cp(m->embed_desc,sizeof m->embed_desc,desc);cp(m->embed_author,sizeof m->embed_author,author);
  m->embed_color=(unsigned)json_integer_value(json_object_get(e,"color"))&0xffffffu;
  size_t k;json_t *field;json_array_foreach(fields,k,field){
   if(m->embed_field_count>=8)break;
   int n=m->embed_field_count++;
   cp(m->embed_fields[n].name,sizeof m->embed_fields[n].name,str(field,"name"));cp(m->embed_fields[n].value,sizeof m->embed_fields[n].value,str(field,"value"));m->embed_fields[n].inline_=json_is_true(json_object_get(field,"inline"));
  }
  break;
 }
}
static void parse_assets(json_t *j,message *m){
 json_t *arr=json_object_get(j,"attachments");size_t i;json_t *a;
 m->has_attachments=json_is_array(arr)&&json_array_size(arr)>0;
 json_array_foreach(arr,i,a){
  if(m->attachment_count<MAX_ATTACHMENTS){message_attachment *att=&m->attachments[m->attachment_count];vf_parse_attachment(a,att);if(att->id[0])m->attachment_count++;}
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
 if(!m->has_image&&!m->has_video&&!m->has_audio){json_t *stickers=json_object_get(j,"stickers");json_t *st=json_array_get(stickers,0);const char *id=str(st,"id");if(vf_id(id)){char url[256];snprintf(url,sizeof url,"https://fluxerusercontent.com/stickers/%s.%s",id,json_is_true(json_object_get(st,"animated"))?"gif":"png");m->has_image=true;cp(m->image_url,sizeof m->image_url,url);m->img_w=160;m->img_h=160;}}
 parse_rich_embed(j,m);
 if(m->has_image||m->has_video||m->has_audio||m->has_file)console_dbgf("[media] mapped image=%d video=%d audio=%d file=%d",m->has_image,m->has_video,m->has_audio,m->has_file);
}
static void parse_message(json_t *j,message *m){
 memset(m,0,sizeof *m);json_t *a=json_object_get(j,"author");
 cp(m->id,sizeof m->id,str(j,"id"));cp(m->channel_id,sizeof m->channel_id,str(j,"channel_id"));
 cp(m->author,sizeof m->author,name(a));cp(m->author_id,sizeof m->author_id,str(a,"id"));cp(m->avatar,sizeof m->avatar,str(a,"avatar"));
 vf_visual_name_note(m->author_id,m->author);size_t mi;json_t *mu;json_array_foreach(json_object_get(j,"mentions"),mi,mu){vf_visual_name_note(str(mu,"id"),name(mu));}
 cp(m->content,sizeof m->content,str(j,"content"));cp(m->timestamp,sizeof m->timestamp,str(j,"timestamp"));
 m->is_bot=json_is_true(json_object_get(a,"bot"));vf_visual_bot_note(m->author_id,m->is_bot);m->type=(int)json_integer_value(json_object_get(j,"type"));m->edited=*str(j,"edited_timestamp")!=0;parse_assets(j,m);
 if(m->type==3){json_t *v=json_object_get(j,"call");const char *end=str(v,"ended_timestamp");discord_call_participants(m,v);discord_call_summary(m,end,*end!=0);}
 json_t *snap=json_object_get(json_array_get(json_object_get(j,"message_snapshots"),0),"message");if(json_is_object(snap)){if(!m->content[0])snprintf(m->content,sizeof m->content,"[Forwarded] %s",str(snap,"content"));if(!m->has_image&&!m->has_video&&!m->has_audio&&!m->has_file){parse_assets(snap,m);m->attachment_count=0;m->has_attachments=false;}}
 json_t *rs=json_object_get(j,"reactions");size_t ri;json_t *rv;json_array_foreach(rs,ri,rv){if(m->reaction_count>=MAX_REACTIONS)break;json_t *e=json_object_get(rv,"emoji");reaction *rr=&m->reactions[m->reaction_count++];cp(rr->name,sizeof rr->name,str(e,"name"));cp(rr->emoji_id,sizeof rr->emoji_id,str(e,"id"));rr->animated=json_is_true(json_object_get(e,"animated"));rr->me=json_is_true(json_object_get(rv,"me"));rr->count=(int)json_integer_value(json_object_get(rv,"count"));}
 json_t *ref=json_object_get(j,"referenced_message");if(json_is_object(ref)){m->is_reply=true;cp(m->reply_author,sizeof m->reply_author,name(json_object_get(ref,"author")));cp(m->reply_content,sizeof m->reply_content,str(ref,"content"));cp(m->reply_to_id,sizeof m->reply_to_id,str(ref,"id"));}
}
static void cached_history(const char *cid,unsigned gen){
 json_t *j=vf_cache_read(VF_CACHE_CHAT,cid);if(!json_is_array(j)){if(j)json_decref(j);return;}
 store_lock();int count=0;store_messages(&count);channel *c=store_find_channel(cid);
 if(c&&!c->hidden&&!count&&gen==store_open_generation()&&!strcmp(cid,store_open_channel())){
  int n=(int)json_array_size(j);if(n>50)n=50;
  for(int k=n-1;k>=0;k--){message m;parse_message(json_array_get(j,k),&m);if(vf_id(m.id)&&!strcmp(m.channel_id,cid))store_push_message(&m);}
  store_touch();
 }store_unlock();json_decref(j);
}
static int history(const char *cid,const char *anchor,unsigned gen,int older){
 if(!vf_id(cid)||(anchor&&*anchor&&!vf_id(anchor)))return -1;
 char path[180];snprintf(path,sizeof path,"/v1/channels/%s/messages?limit=50%s%s",cid,anchor&&*anchor?(older?"&before=":"&around="):"",anchor?anchor:"");
 if(!older&&(!anchor||!*anchor))cached_history(cid,gen);
 console_logf("[port] history begin older=%d",older);int rc;json_t *j=call("GET",path,NULL,&rc);console_logf("[port] history HTTP=%d",rc);if(!json_is_array(j)){if(j)json_decref(j);if(rc==403||rc==404){vf_cache_forget(VF_CACHE_CHAT,cid);store_lock();if(gen==store_open_generation()&&!strcmp(cid,store_open_channel()))store_clear_messages();store_unlock();}return older?-1:rc==200?-1:rc;}
 int added=0;store_lock();
 if(gen==store_open_generation()&&!strcmp(cid,store_open_channel())){
 if(!older)store_clear_messages();
 int n=(int)json_array_size(j);for(int k=0;k<n;k++){int i=older?k:n-1-k;message m;parse_message(json_array_get(j,i),&m);if(!vf_id(m.id))continue;if(older){if(!store_prepend_message(&m))break;}else store_push_message(&m);added++;}
 }
 store_unlock();if(!older&&(!anchor||!*anchor)&&json_array_size(j)<=50)vf_cache_write(VF_CACHE_CHAT,cid,j);json_decref(j);console_logf("[port] history loaded=%d",added);return older?added:200;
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
static int vf_query_encode(const char *s,char *out,size_t cap){
 static const char hex[]="0123456789ABCDEF";
 if(!s||strlen(s)>255||cap<strlen(s)*3+1)return 0;
 size_t n=0;for(;*s;s++){unsigned char c=*s;
 if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out[n++]=c;
 else{out[n++]='%';out[n++]=hex[c>>4];out[n++]=hex[c&15];}}
 out[n]=0;return 1;
}
int vf_expression_list(int stickers,const char *gid,const char *query,vf_expression *out,int max){
 if(!out||max<=0||max>VF_EXPRESSION_MAX)return -1;
 char path[900],encoded[770];int status=0;
 if(stickers){if(!vf_id(gid))return -1;snprintf(path,sizeof path,"/v1/guilds/%s/stickers",gid);}
 else if(query&&*query){if(!vf_query_encode(query,encoded,sizeof encoded))return -1;snprintf(path,sizeof path,"/v1/gifs/search?q=%s&locale=pt-BR",encoded);}
 else snprintf(path,sizeof path,"/v1/gifs/trending?locale=pt-BR");
 json_t *j=call("GET",path,NULL,&status);if(!json_is_array(j)){if(j)json_decref(j);return -1;}
 int n=0;size_t i;json_t *x;json_array_foreach(j,i,x){
  if(n>=max)break;const char *id=str(x,"id"),*url=str(x,"url");
  if(stickers?!vf_id(id):!vf_expression_share_url(url))continue;
  vf_expression *e=&out[n];memset(e,0,sizeof *e);
  if(strlen(id)>=sizeof e->id||strlen(url)>=sizeof e->url)continue;
  cp(e->id,sizeof e->id,id);cp(e->url,sizeof e->url,url);
  cp(e->title,sizeof e->title,str(x,stickers?"name":"title"));cp(e->provider,sizeof e->provider,str(x,"provider"));
  if(stickers){snprintf(e->preview,sizeof e->preview,"https://fluxerusercontent.com/stickers/%s.%s",id,json_is_true(json_object_get(x,"animated"))?"gif":"png");}
  else{const char *formats[]={"tinygif","nanogif","gif"};json_t *media=json_object_get(x,"media");for(unsigned k=0;k<sizeof formats/sizeof formats[0];k++){const char *preview=str(json_object_get(media,formats[k]),"proxy_src");if(vf_public_media_url(preview)&&strlen(preview)<sizeof e->preview){cp(e->preview,sizeof e->preview,preview);break;}}}
  if(!e->title[0])cp(e->title,sizeof e->title,stickers?"Sticker":"GIF");n++;
 }
 json_decref(j);return n;
}
int vf_expression_send(const char *cid,int stickers,const vf_expression *item,const char *query){
 if(!vf_id(cid)||!item)return -1;
 if(!stickers){
  if(!vf_expression_share_url(item->url))return -1;
  int rc=send(cid,item->url,NULL);
  if(rc>=200&&rc<300&&item->id[0]){json_t *j=json_pack("{s:s,s:s,s:s}","id",item->id,"q",query?query:"","locale","pt-BR");if(j){request_status("POST","/v1/gifs/register-share",j);json_decref(j);}}
  return rc;
 }
 if(!vf_id(item->id))return -1;
 char path[128];snprintf(path,sizeof path,"/v1/channels/%s/messages",cid);
 json_t *body=json_pack("{s:[s],s:{s:[]}}","sticker_ids",item->id,"allowed_mentions","parse");if(!body)return -1;
 int rc;json_t *j=call("POST",path,body,&rc);json_decref(body);
 if(j){message m;parse_message(j,&m);if(vf_id(m.id)){store_lock();if(!strcmp(cid,store_open_channel()))upsert_msg(&m);store_unlock();}json_decref(j);}return rc;
}
int discord_send_reply(const char *cid,const char *content,const char *reply,const char *token,const char *ca){return send(cid,content,reply);}
int discord_edit_message(const char *cid,const char *mid,const char *content,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid)||!content)return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);json_t *b=json_pack("{s:s,s:{s:[]}}","content",content,"allowed_mentions","parse");if(!b)return -1;int rc=request_status("PATCH",p,b);json_decref(b);return rc;
}
int discord_delete_message_api(const char *cid,const char *mid,const char *token,const char *ca){
 if(!vf_id(cid)||!vf_id(mid))return -1;char p[150];snprintf(p,sizeof p,"/v1/channels/%s/messages/%s",cid,mid);return request_status("DELETE",p,NULL);
}
int discord_ack_message(const char *cid,const char *mid,const char *token,const char *ca){if(!vf_id(cid)||!vf_id(mid))return -1;json_t *b=json_pack("{s:[{s:s,s:s}]}","read_states","channel_id",cid,"message_id",mid);if(!b)return -1;int rc=request_status("POST","/v1/read-states/ack-bulk",b);json_decref(b);return rc;}
static void apply_relationships(json_t *arr){
 if(!json_is_array(arr))return;
 store_friends_begin();store_clear_blocked();size_t i;json_t *v;json_array_foreach(arr,i,v){
  json_t *u=json_object_get(v,"user");const char *id=str(u,"id");if(!vf_id(id))continue;
  int t=(int)json_integer_value(json_object_get(v,"type"));if(t==1){store_add_friend(name(u),id,str(u,"avatar"));store_user_cache(id,name(u),str(u,"avatar"));}if(t==2)store_set_blocked(id,true);
 }store_touch();
}
static int sync_relationships(void){
 int rc;json_t *j=call("GET","/v1/users/@me/relationships",NULL,&rc);
 if(json_is_array(j)){store_lock();apply_relationships(j);store_unlock();vf_cache_write(VF_CACHE_FRIENDS,"1",j);rc=200;}
 if(j)json_decref(j);return rc;
}
int discord_get_relationships(discord_relationship *out,int max,const char *token,const char *ca){
 int rc;json_t *j=call("GET","/v1/users/@me/relationships",NULL,&rc);if(json_is_array(j)){store_lock();apply_relationships(j);store_unlock();vf_cache_write(VF_CACHE_FRIENDS,"1",j);}else{if(j)json_decref(j);j=(rc==401||rc==403)?NULL:vf_cache_read(VF_CACHE_FRIENDS,"1");}if(!json_is_array(j)){if(j)json_decref(j);return -1;}int n=0;size_t i;json_t *v;json_array_foreach(j,i,v){if(n>=max)break;json_t *u=json_object_get(v,"user");const char *id=str(u,"id");if(!vf_id(id))id=str(v,"id");if(!vf_id(id))continue;discord_relationship *r=&out[n++];memset(r,0,sizeof *r);cp(r->id,sizeof r->id,id);cp(r->name,sizeof r->name,name(u));snprintf(r->username,sizeof r->username,"%s%s%s",str(u,"username"),*str(u,"discriminator")?"#":"",str(u,"discriminator"));cp(r->avatar,sizeof r->avatar,str(u,"avatar"));r->type=(int)json_integer_value(json_object_get(v,"type"));}json_decref(j);return n;
}
static void add_dm(json_t *v){
 const char *id=str(v,"id");if(!vf_id(id))return;json_t *u=json_array_get(json_object_get(v,"recipients"),0);const char *n=str(v,"name");if(!*n)n=name(u);
 int type=(int)json_integer_value(json_object_get(v,"type"));if(vf_id(str(u,"id")))vf_visual_bot_note(str(u,"id"),json_is_true(json_object_get(u,"bot")));store_add_dm(id,*n?n:"Direct message",type,type==3?str(v,"icon"):str(u,"avatar"),str(u,"id"),str(v,"last_message_id"));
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
 if(!json_is_array(j)){if(j)json_decref(j);if(rc==403||rc==404){vf_cache_forget(VF_CACHE_CHAT,cid);store_lock();if(gen==store_open_generation()&&!strcmp(cid,store_open_channel()))store_clear_messages();store_unlock();}return rc;}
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
 store_unlock();vf_cache_write(VF_CACHE_CHAT,cid,j);json_decref(j);if(added)console_logf("[sync] new messages=%d",added);return 200;
}
static int sync_dms(void){
 int rc;json_t *j=call("GET","/v1/users/@me/channels",NULL,&rc);
 if(!json_is_array(j)){if(j)json_decref(j);return rc;}
 size_t i;json_t *v;store_lock();
 json_array_foreach(j,i,v){const char *id=str(v,"id"),*last=str(v,"last_message_id");if(!vf_id(id))continue;channel *c=store_find_channel(id);
  if(!c){add_dm(v);store_touch();continue;}
  json_t *u=json_array_get(json_object_get(v,"recipients"),0);const char *icon=c->type==CH_GROUP_DM?str(v,"icon"):str(u,"avatar");if((c->type==CH_GROUP_DM&&json_object_get(v,"icon"))||(c->type==CH_DM&&json_is_object(u)&&json_object_get(u,"avatar"))){if(strcmp(c->avatar,icon)){cp(c->avatar,sizeof c->avatar,icon);store_touch();}}if(c->type==CH_DM&&vf_id(str(u,"id")))cp(c->recipient_id,sizeof c->recipient_id,str(u,"id"));if(*str(v,"name")&&strcmp(c->name,str(v,"name"))){cp(c->name,sizeof c->name,str(v,"name"));store_touch();}
  if(vf_id(last)&&idcmp(last,c->last_message_id)>0){if(strcmp(id,store_open_channel()))store_bump_unread(id,last,false);else{cp(c->last_message_id,sizeof c->last_message_id,last);store_touch();}}
 }
 store_unlock();json_decref(j);return 200;
}
/* Layout updates are published atomically through store's single lock.
 * Never upload the truncated UI list; edit the complete fresh REST snapshot. */
extern void vf_store_folder_layout(const guild_folder_entry *,int,const char (*)[24],int);
static int vf_folder_known;
static unsigned vf_folder_revision;
int vf_folders_synced(void){return __atomic_load_n(&vf_folder_known,__ATOMIC_ACQUIRE);}
static void vf_folder_publish(json_t *arr){
 if(!vf_folder_layout_ok(arr))return;
 guild_folder_entry *rows=calloc(MAX_GUILDS,sizeof *rows);char (*order)[24]=calloc(MAX_GUILDS,24);if(!rows||!order){free(rows);free(order);return;}
 int n=0,o=0;size_t i,k;json_t *f,*v;
 store_lock();
 json_array_foreach(arr,i,f){
  json_int_t fid=vf_folder_id(f);json_array_foreach(json_object_get(f,"guild_ids"),k,v){
   const char *id=json_string_value(v);if(!store_find_guild(id)||o>=MAX_GUILDS)continue;
   int duplicate=0;for(int q=0;q<o;q++)if(!strcmp(order[q],id)){duplicate=1;break;}if(duplicate)continue;
   cp(order[o++],24,id);if(fid<0)continue;
   guild_folder_entry *e=&rows[n++];cp(e->guild_id,sizeof e->guild_id,id);snprintf(e->folder_id,sizeof e->folder_id,"%lld",(long long)fid);cp(e->name,sizeof e->name,str(f,"name"));e->color=(unsigned)json_integer_value(json_object_get(f,"color"))&0xffffffu;
  }
 }
 vf_store_folder_layout(rows,n,order,o);__atomic_store_n(&vf_folder_known,1,__ATOMIC_RELEASE);__atomic_add_fetch(&vf_folder_revision,1,__ATOMIC_RELEASE);store_touch();store_unlock();free(rows);free(order);
}
static int vf_folder_refresh(void){
 unsigned rev=__atomic_load_n(&vf_folder_revision,__ATOMIC_ACQUIRE);int rc;
 json_t *j=call("GET","/v1/users/@me/settings",NULL,&rc);
 if(rc==200&&rev==__atomic_load_n(&vf_folder_revision,__ATOMIC_ACQUIRE))vf_folder_publish(json_object_get(j,"guild_folders"));
 if(j)json_decref(j);return rc;
}
int vf_folder_remote_edit(int op,const char (*ids)[24],int n,const char *name,unsigned color,const vf_folder_local *local,int local_n){
 unsigned rev=__atomic_load_n(&vf_folder_revision,__ATOMIC_ACQUIRE);
 int rc;json_t *j=call("GET","/v1/users/@me/settings",NULL,&rc);
 if(rc!=200||!j){if(j)json_decref(j);return rc==200?-1:rc;}
 json_t *a=json_deep_copy(json_object_get(j,"guild_folders"));json_decref(j);
 if(!vf_folder_layout_ok(a)){if(a)json_decref(a);return -1;}
 int ok=op==VF_FOLDER_IMPORT?vf_folder_import(a,local,local_n):vf_folder_edit(a,op,ids,n,name,color);
 if(!ok){json_decref(a);return -2;}
 if(rev!=__atomic_load_n(&vf_folder_revision,__ATOMIC_ACQUIRE)){json_decref(a);return 409;}
 /* null is a read representation for an uncategorised folder; input requires integer. */
 size_t i;json_t *f;json_array_foreach(a,i,f)if(json_is_null(json_object_get(f,"id")))json_object_set_new(f,"id",json_integer(-1));
 json_t *b=json_pack("{s:o}","guild_folders",a);if(!b)return -1;
 j=call("PATCH","/v1/users/@me/settings",b,&rc);json_decref(b);
 if(rc==200&&vf_folder_layout_ok(json_object_get(j,"guild_folders"))){if(rev==__atomic_load_n(&vf_folder_revision,__ATOMIC_ACQUIRE))vf_folder_publish(json_object_get(j,"guild_folders"));else vf_folder_refresh();}
 else if(rc==200)rc=-1;
 if(j)json_decref(j);console_logf("[folders] remote edit result=%d",rc);return rc;
}
static int sync_worker(SceSize n,void *arg){
 (void)n;(void)arg;unsigned delay=5000;unsigned long long boot=sceKernelGetProcessTimeWide()/1000ull,nextdm=boot+30000,nextfriends=0,nextguilds=boot+120000,nextfolders=boot+120000,nextchat=boot+5000;int previous_ready=0;
 for(;;){
  sceKernelDelayThread(delay*1000);
  if(!net_is_connected()){delay=10000;continue;}
  unsigned long long now=sceKernelGetProcessTimeWide()/1000ull;int ready=__atomic_load_n(&gw_ready,__ATOMIC_ACQUIRE);if(previous_ready&&!ready){nextchat=nextdm=nextfriends=now;}previous_ready=ready;
  int rc=200;if(now>=nextchat){rc=sync_chat();nextchat=now+(ready?45000:5000);}
  if(rc!=429&&rc!=401&&now>=nextdm){int d=sync_dms();nextdm=now+30000;if(d!=200)rc=d;}
  if(rc!=429&&rc!=401&&now>=nextfriends){int f=sync_relationships();nextfriends=now+60000;if(f!=200)rc=f;}
  /* Refresh guild identity / icon hashes even if no gateway event arrived. */
  if(rc!=429&&rc!=401&&now>=nextguilds){
   int gcode;json_t *glist=call("GET","/v1/users/@me/guilds",NULL,&gcode);
   if(json_is_array(glist)){store_lock();size_t i;json_t *v;json_array_foreach(glist,i,v){guild *g=store_find_guild(str(v,"id"));if(g){cp(g->name,sizeof g->name,str(v,"name"));cp(g->icon,sizeof g->icon,str(v,"icon"));}}store_touch();store_unlock();}
   if(glist)json_decref(glist);nextguilds=now+120000;if(gcode!=200)rc=gcode;
  }
  if(rc!=429&&rc!=401&&now>=nextfolders){int f=vf_folder_refresh();nextfolders=now+120000;if(f!=200)rc=f;}
  if(rc==401){console_logf("[sync] session rejected");break;}
  if(rc==429||rc<0||rc>=500){delay=delay<30000?delay*2:60000;if(delay>60000)delay=60000;}else delay=__atomic_load_n(&gw_ready,__ATOMIC_ACQUIRE)?15000:5000;
 }
 return sceKernelExitDeleteThread(0);
}
int vf_remote_settings(int field,int op,int value,int *out);
static int bootstrap(SceSize n,void *arg){
 (void)n;(void)arg;int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);
 if(j){store_lock();store_set_me(str(j,"username"),str(j,"global_name"),str(j,"id"),str(j,"avatar"));store_unlock();if(vf_id(str(j,"id"))&&vf_cache_init(str(j,"id"))){json_t *fr=vf_cache_read(VF_CACHE_FRIENDS,"1");if(fr){store_lock();apply_relationships(fr);store_unlock();json_decref(fr);}}json_decref(j);}
 j=call("GET","/v1/users/@me/channels",NULL,&rc);if(json_is_array(j)){store_lock();store_clear_dms();size_t i;json_t *v;json_array_foreach(j,i,v)add_dm(v);store_unlock();}if(j)json_decref(j);
 j=call("GET","/v1/users/@me/guilds",NULL,&rc);
 if(json_is_array(j)){
 char ids[MAX_GUILDS][24];int count=0;size_t i;json_t *v;store_lock();store_clear_guilds();
 json_array_foreach(j,i,v){const char *id=str(v,"id");if(count>=MAX_GUILDS)break;if(!vf_id(id))continue;guild *g=store_add_guild(id,str(v,"name"),str(v,"icon"));if(g){cp(g->banner,sizeof g->banner,str(v,"banner"));cp(ids[count++],24,id);}}
 store_unlock();
 for(int k=0;k<count;k++){
 char p[100];snprintf(p,sizeof p,"/v1/guilds/%s/channels",ids[k]);json_t *a=call("GET",p,NULL,&rc);if(json_is_array(a)){store_lock();guild *g=store_find_guild(ids[k]);if(g){size_t z;json_t *c;json_array_foreach(a,z,c){const char *id=str(c,"id");if(!vf_id(id))continue;store_add_channel(g,id,str(c,"name"),(int)json_integer_value(json_object_get(c,"type")),(int)json_integer_value(json_object_get(c,"position")),str(c,"parent_id"),str(c,"last_message_id"));vf_visual_channel_note(id,g->id,c);channel *ch=store_find_channel(id);if(ch)cp(ch->avatar,sizeof ch->avatar,str(c,"icon"));}}store_touch();store_unlock();}if(a)json_decref(a);if(rc==429||rc==401)break;
 }
 }if(j)json_decref(j);
 store_lock();store_set_ready(true);store_touch();store_unlock();console_logf("[port] bootstrap finished");gateway_start(session.token,gw_ca);
 vf_folder_refresh();int prefs[11];vf_remote_settings(-1,0,0,prefs);SceUID t=sceKernelCreateThread("vf_sync",sync_worker,0x75,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);if(t>=0&&sceKernelStartThread(t,0,NULL)<0)sceKernelDeleteThread(t);return sceKernelExitDeleteThread(0);
}
int vf_port_start(const vf_session *s,const char *ca){
 session=*s;cp(gw_ca,sizeof gw_ca,ca);mux=sceKernelCreateMutex("vf_rest",0,0,NULL);if(mux<0)return -1;store_init();browser_init(s->token,ca);
 SceUID th=sceKernelCreateThread("vf_bootstrap",bootstrap,0x60,0x100000,0,0,NULL);if(th<0)return -1;if(sceKernelStartThread(th,0,NULL)<0){sceKernelDeleteThread(th);return -1;}return 0;
}

static const char *media_type(const char *f){if(ext_is(f,".wav"))return "audio/wav";if(ext_is(f,".jpg")||ext_is(f,".jpeg"))return "image/jpeg";if(ext_is(f,".png"))return "image/png";if(ext_is(f,".gif"))return "image/gif";if(ext_is(f,".webp"))return "image/webp";if(ext_is(f,".mp4"))return "video/mp4";if(ext_is(f,".ogg")||ext_is(f,".opus"))return "audio/ogg";return "application/octet-stream";}
/* Common multipart body for audio, camera, gallery and local files.
 * Keep one bounded allocation and use the already tested HTTPS POST transport. */
#define VF_UPLOAD_LIMIT 20000000
#define VF_UPLOAD_CHUNK 4096
extern int vf_https_upload(const char *url,const char *ca,const char *const *headers,const unsigned char *body,int len,unsigned char **out,int *outn,long *http,discord_upload_progress progress);
int vf_upload_cancelled(void){return __atomic_load_n(&upload_cancel,__ATOMIC_ACQUIRE);}
static int multipart_send(const char *cid,const char *content,const void *data,SceUID fd,int len,const char *filename,const char *ca,discord_upload_progress progress){
 if(!vf_id(cid)||(!data&&fd<0)||len<=0||len>VF_UPLOAD_LIMIT||!filename||!*filename||strlen(filename)>63||strpbrk(filename,"\r\n\"/\\")||!vf_token(session.token)){console_logf("[upload] invalid arguments");return -1;}
 unsigned char rnd[16];if(sceKernelGetRandomNumber(rnd,sizeof rnd)<0)return -1;
 char boundary[48]="VitaFlux";for(int i=0;i<16;i++)snprintf(boundary+8+i*2,3,"%02x",rnd[i]);
 json_t *meta=json_pack("{s:s,s:[{s:i,s:s}],s:{s:[]}}","content",content?content:"","attachments","id",0,"filename",filename,"allowed_mentions","parse");
 if(!meta)return -1;char *payload=json_dumps(meta,JSON_COMPACT);json_decref(meta);if(!payload)return -1;
 char prefix[8192],tail[80],ct[128],url[1024],auth[544];
 int n=snprintf(prefix,sizeof prefix,"--%s\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n",boundary,payload,boundary,filename,media_type(filename));
 vf_clear(payload,strlen(payload));free(payload);
 int t=snprintf(tail,sizeof tail,"\r\n--%s--\r\n",boundary);
 if(n<0||n>=(int)sizeof prefix||t<0||t>=(int)sizeof tail||!vf_media_auth(auth,sizeof auth))return -1;
 int u=snprintf(url,sizeof url,"%s/v1/channels/%s/messages",session.api,cid);
 if(u<0||u>=(int)sizeof url){vf_clear(auth,sizeof auth);return -1;}
 snprintf(ct,sizeof ct,"Content-Type: multipart/form-data; boundary=%s",boundary);
 size_t total=(size_t)n+len+t;
 unsigned char *body=malloc(total);if(!body){vf_clear(auth,sizeof auth);console_logf("[upload] allocation failed bytes=%u",(unsigned)total);return -1;}
 memcpy(body,prefix,n);
 if(data)memcpy(body+n,data,len);
 else{int off=0;while(off<len&&!vf_upload_cancelled()){int want=len-off;if(want>65536)want=65536;int got=sceIoRead(fd,body+n+off,want);if(got<=0){console_logf("[upload] file read failed rc=%d offset=%d",got,off);break;}off+=got;}if(off!=len){vf_clear(body,total);free(body);vf_clear(auth,sizeof auth);return -1;}}
 memcpy(body+n+len,tail,t);
 const char *headers[]={auth,ct,"Accept: application/json","X-Fluxer-Features: channel_threads",NULL};unsigned char *out=NULL;int outn=0;long http=0;
 console_logf("[upload] begin source=%d bytes=%d",fd>=0?1:0,len);
 int rc=-1;
 net_lock();if(!vf_upload_cancelled())rc=vf_https_upload(url,ca,headers,body,(int)total,&out,&outn,&http,progress);net_unlock();
 vf_clear(auth,sizeof auth);vf_clear(body,total);free(body);
 if(rc==0&&http>=200&&http<300&&out){json_t *j=json_loadb((char*)out,outn,JSON_REJECT_DUPLICATES,NULL);if(j){message m;parse_message(j,&m);if(vf_id(m.id)){store_lock();if(!strcmp(cid,store_open_channel()))upsert_msg(&m);store_unlock();}json_decref(j);}}
 if(out){/* log numeric API error only; never log the response or local path */
  if(http>=400){json_t *j=json_loadb((char*)out,outn,0,NULL);if(j){console_logf("[upload] api error code=%d",(int)json_integer_value(json_object_get(j,"code")));json_decref(j);}}
  vf_clear(out,outn>0?(size_t)outn:0);free(out);}
 console_logf("[media] upload HTTP=%ld transport=%d",http,rc);
 if(http>=400&&http<=599)return (int)http;
 if(vf_upload_cancelled()&&rc<0)return -3;
 return rc<0?-1:(int)http;
}
int discord_send_bytes(const char *cid,const char *content,const void *data,int len,const char *filename,const char *token,const char *ca){
 (void)token;vf_upload_reset();return multipart_send(cid,content,data,-1,len,filename,ca,NULL);
}
/* Mount the public photo library only when opening the gallery. */
static int photo_initialized;
int vf_photo_mount(void){
 if(!photo_initialized){
  SceAppUtilInitParam init={0};SceAppUtilBootParam boot={0};
  int rc=sceAppUtilInit(&init,&boot);console_logf("[photo] apputil init rc=%d",rc);photo_initialized=1;
 }
 int rc=sceAppUtilPhotoMount();console_logf("[photo] mount rc=%d",rc);return rc;
}
static int upload_file(const char *cid,const char *path_content,const char *path,const char *ca,discord_upload_progress progress){
 if(!vf_id(cid)){console_logf("[upload] invalid channel");return -1;}
 char normalized[1024];int kind=vf_upload_path(path,normalized,sizeof normalized);
 if(!kind){console_logf("[upload] path rejected class=%d length=%u",path&&!strncmp(path,"ux0:",4)?1:path&&!strncmp(path,"photo0:",7)?2:0,path?(unsigned)strlen(path):0);return -4;}
 console_logf("[upload] path accepted class=%d",kind);
 if(kind==2)vf_photo_mount();
 path=normalized;
 SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);
 if(fd<0&&kind==2){
  /* Same explicitly selected photo via its physical gallery path. */
  char alternate[1024];int n=snprintf(alternate,sizeof alternate,"ux0:picture/%s",path+7);
  if(n>0&&n<(int)sizeof alternate)fd=sceIoOpen(alternate,SCE_O_RDONLY,0);
 }
 if(fd<0){console_logf("[upload] open failed rc=%d",fd);return -5;}
 SceOff size=sceIoLseek(fd,0,SCE_SEEK_END);
 if(size<=0||sceIoLseek(fd,0,SCE_SEEK_SET)<0){console_logf("[upload] seek failed");sceIoClose(fd);return -5;}
 if(size>VF_UPLOAD_LIMIT){console_logf("[upload] size limit exceeded");sceIoClose(fd);return -2;}
 console_logf("[upload] file ready bytes=%d",(int)size);
 const char *base=strrchr(path,'/');base=base?base+1:strchr(path,':')+1;char file[64];size_t j=0;
 /* Preserve the extension when the original basename is long. */
 const char *ext=strrchr(base,'.');size_t suffix=ext&&strlen(ext)<12?strlen(ext):0;
 size_t stem=strlen(base)-suffix;if(stem>sizeof file-1-suffix)stem=sizeof file-1-suffix;
 for(size_t i=0;i<stem;i++){unsigned char c=base[i];file[j++]=(c>=32&&c<127&&c!='"'&&c!='\\'&&c!='/'&&c!=':')?c:'_';}
 for(size_t i=0;i<suffix;i++){unsigned char c=ext[i];file[j++]=(c>=32&&c<127&&c!='"'&&c!='\\'&&c!='/'&&c!=':')?c:'_';}file[j]=0;if(!j){sceIoClose(fd);return -1;}
 int rc=multipart_send(cid,path_content,NULL,fd,(int)size,file,ca,progress);sceIoClose(fd);return rc;
}
int discord_send_file(const char *cid,const char *content,const char *path,const char *token,const char *ca){(void)token;vf_upload_reset();return upload_file(cid,content,path,ca,NULL);}
int discord_send_video(const char *cid,const char *path,const char *token,const char *ca,discord_upload_progress progress){(void)token;return upload_file(cid,"",path,ca,progress);}
static int owned_body(const char *method,const char *path,json_t *b){if(!b)return -1;int rc=request_status(method,path,b);json_decref(b);return rc;}
int discord_get_me(const char *token,const char *ca,discord_user *out){if(!out)return -1;int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);if(j){memset(out,0,sizeof *out);cp(out->id,sizeof out->id,str(j,"id"));cp(out->username,sizeof out->username,str(j,"username"));cp(out->global_name,sizeof out->global_name,str(j,"global_name"));cp(out->avatar,sizeof out->avatar,str(j,"avatar"));json_decref(j);}return rc;}
void discord_json_to_message(json_t *j,message *out){if(out)parse_message(j,out);}
static int profile_field(const char *key,const char *value){if(!value)return -1;json_t *b=json_object();if(!b)return -1;json_object_set_new(b,key,*value?json_string(value):json_null());int rc;json_t *j=call("PATCH","/v1/users/@me",b,&rc);json_decref(b);if(j){store_lock();store_set_me(str(j,"username"),str(j,"global_name"),str(j,"id"),str(j,"avatar"));store_touch();store_unlock();json_decref(j);}return rc;}
/* Settings API: read authoritative values, patch one field, validate returned state.
 * Never send the entire settings object or overwrite unrelated flag bits. */
static const char *vf_pref_keys[]={"profile_privacy","friend_source_flags","default_guilds_restricted","bot_default_guilds_restricted","incoming_call_flags","group_dm_add_permission_flags","developer_mode","sensitive_content_friend_dm_filter","sensitive_content_non_friend_dm_filter","sensitive_content_guild_filter","default_share_voice_activity"};
#define VF_PREF_N 11
int vf_incoming_silent(void){return __atomic_load_n(&vf_silent_calls,__ATOMIC_ACQUIRE);}
static int vf_pref_value(json_t *j,int i){json_t *v=json_object_get(j,vf_pref_keys[i]);if(i==2||i==3||i==6||i==10)return json_is_boolean(v)?json_is_true(v):-1;if(!json_is_integer(v))return -1;json_int_t n=json_integer_value(v);return n>=0&&n<=65535?(int)n:-1;}
int vf_remote_settings(int field,int op,int value,int *out){
 int rc=0;json_t *j=call("GET","/v1/users/@me/settings",NULL,&rc);
 if(!json_is_object(j)||rc!=200){if(j)json_decref(j);return rc==200?-1:rc;}
 if(field>=0){
  if(field>=VF_PREF_N||vf_pref_value(j,field)<0){json_decref(j);return -1;}
  int current=vf_pref_value(j,field),next=vf_settings_next_flags(field,op,value,current);
  if(next<0){json_decref(j);return -1;}
  if(field==10){
   json_decref(j);json_t *b=json_pack("{s:b}","share_voice_activity",next);if(!b)return -1;
   int change=request_status("PUT","/v1/users/@me/settings/voice-activity-sharing",b);json_decref(b);if(change!=200)return change;
   j=call("GET","/v1/users/@me/settings",NULL,&rc);if(!json_is_object(j)||rc!=200){if(j)json_decref(j);return rc==200?-1:rc;}
  }else{
  json_t *b=json_object();if(!b){json_decref(j);return -1;}
  json_t *v=(field==2||field==3||field==6)?json_boolean(next):json_integer(next);
  if(json_object_set_new(b,vf_pref_keys[field],v)<0){json_decref(b);json_decref(j);return -1;}
  json_decref(j);j=call("PATCH","/v1/users/@me/settings",b,&rc);json_decref(b);
  if(!json_is_object(j)||rc!=200){if(j)json_decref(j);return rc==200?-1:rc;}
  }
 }
 for(int i=0;i<VF_PREF_N;i++)out[i]=vf_pref_value(j,i);
 if(out[4]>=0)__atomic_store_n(&vf_silent_calls,(out[4]&32)!=0,__ATOMIC_RELEASE);
 json_decref(j);return 200;
}
int vf_profile_details(char *pron,size_t pn,char *tz,size_t tn,char *mail,size_t mn,char *tag,size_t dn,int *mfa,int *premium,int *tzflags){
 int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);if(!json_is_object(j)||rc!=200){if(j)json_decref(j);return rc==200?-1:rc;}
 cp(pron,pn,str(j,"pronouns"));cp(tz,tn,str(j,"timezone"));cp(tag,dn,str(j,"discriminator"));const char *email=str(j,"email"),*at=strrchr(email,'@');if(at)snprintf(mail,mn,"********%s",at);else if(mn)mail[0]=0;
 json_t *v=json_object_get(j,"mfa_enabled");*mfa=json_is_boolean(v)?json_is_true(v):-1;v=json_object_get(j,"premium_type");*premium=json_is_integer(v)?(int)json_integer_value(v):-1;v=json_object_get(j,"timezone_privacy_flags");*tzflags=json_is_integer(v)?(int)json_integer_value(v):-1;json_decref(j);return 200;
}
int vf_profile_text(int kind,const char *value){
 if(kind==0)return profile_field("pronouns",value);
 if(kind==1){/* Preserve established visibility; a new timezone is private. */
  int rc;json_t *u=call("GET","/v1/users/@me",NULL,&rc);if(!json_is_object(u)||rc!=200){if(u)json_decref(u);return -1;}
  int existing=*str(u,"timezone")!=0;json_decref(u);
  json_t *b=existing?json_pack("{s:s}","timezone",value):json_pack("{s:s,s:i}","timezone",value,"timezone_privacy_flags",0);
  return owned_body("PATCH","/v1/users/@me",b);
 }
 if(kind==2)return profile_field("avatar","");
 if(kind==3){int n=atoi(value);if(n!=0&&n!=1&&n!=2&&n!=6)return -1;return owned_body("PATCH","/v1/users/@me",json_pack("{s:i}","timezone_privacy_flags",n));}
 if(kind==4)return profile_field("timezone","");
 return -1;
}
int discord_set_bio(const char *bio,const char *token,const char *ca){return profile_field("bio",bio);}
int discord_set_global_name(const char *name,const char *token,const char *ca){return profile_field("global_name",name);}
static int vf_profile_image(const char *key,const char *path){
 if(!path||strncmp(path,"ux0:",4))return -1;SceIoStat st;if(sceIoGetstat(path,&st)<0||st.st_size<8||st.st_size>2*1024*1024)return -1;
 size_t n=(size_t)st.st_size,cap=4*((n+2)/3)+64,olen=0;unsigned char *raw=malloc(n),*enc=malloc(cap);if(!raw||!enc){free(raw);free(enc);return -1;}
 SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);size_t off=0;if(fd>=0){while(off<n){int got=sceIoRead(fd,raw+off,n-off);if(got<=0)break;off+=got;}sceIoClose(fd);}
 int rc=-1;if(off==n){const char *mime=raw[0]==0xff&&raw[1]==0xd8?"image/jpeg":!memcmp(raw,"\x89PNG",4)?"image/png":NULL;if(mime){int hdr=snprintf((char*)enc,cap,"data:%s;base64,",mime);if(!mbedtls_base64_encode(enc+hdr,cap-hdr,&olen,raw,n)&&hdr+olen<cap){enc[hdr+olen]=0;rc=profile_field(key,(char*)enc);}}}
 vf_clear(raw,n);vf_clear(enc,cap);free(raw);free(enc);return rc;
}
int discord_set_avatar(const char *path,const char *token,const char *ca){(void)token;(void)ca;return vf_profile_image("avatar",path);}
int vf_profile_banner(const char *path){return path?vf_profile_image("banner",path):profile_field("banner","");}
int vf_profile_accent(int color){
 if(color < -1 || color > 0xffffff)return -1;
 json_t *b=json_object();if(!b)return -1;
 json_t *v=color<0?json_null():json_integer(color);if(!v){json_decref(b);return -1;}
 if(json_object_set_new(b,"accent_color",v)<0){json_decref(b);return -1;}
 return owned_body("PATCH","/v1/users/@me",b);
}
int discord_get_user_profile(const char *uid,const char *gid,const char *token,const char *ca,char *bio,size_t cap,unsigned *accent,discord_profile_extra *extra){
 if(!vf_id(uid))return -1;char p[160];snprintf(p,sizeof p,"/v1/users/%s/profile?with_mutual_guilds=true%s%s",uid,vf_id(gid)?"&guild_id=":"",vf_id(gid)?gid:"");int rc;json_t *j=call("GET",p,NULL,&rc);if(j){json_t *user=json_object_get(j,"user");if(json_is_object(user))vf_visual_bot_note(uid,json_is_true(json_object_get(user,"bot")));json_t *prof=json_object_get(j,"user_profile");if(!prof)prof=j;if(bio&&cap)cp(bio,cap,str(prof,"bio"));if(accent)*accent=(unsigned)json_integer_value(json_object_get(prof,"accent_color"));if(extra){memset(extra,0,sizeof *extra);cp(extra->banner,sizeof extra->banner,str(prof,"banner"));json_t *arr=json_object_get(j,"mutual_guilds");size_t i;json_t *v;json_array_foreach(arr,i,v){if(extra->n_guilds>=16)break;if(vf_id(str(v,"id")))cp(extra->guild_ids[extra->n_guilds++],24,str(v,"id"));}}json_decref(j);}return rc;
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

/* Fluxer Gateway v1, uncompressed JSON. REST remains authoritative fallback.
 * One worker owns the socket; only bounded data crosses the store mutex. */
static SceUID gw_thread=-1,gw_commands=-1,gw_members_thread=-1;
static int gw_run,gw_auth_bad,gw_state,gw_presence_dirty,gw_custom_dirty,gw_members_dirty;
static char gw_status_value[16]="online",gw_custom[129],gw_member_guild[24],gw_member_channel[24];
/* Authoritative member list, bounded to two server-supplied SYNC windows.
 * The Gateway owns the role metadata; the store mutex protects published rows. */
static vf_guild_row gp_rows[VF_GUILD_ROWS];
static char gp_user[24],gp_guild[24],gp_channel[24],gp_owner[24];
static char gp_pending_guild[24],gp_pending_channel[24];
static int gp_dirty,gp_ready,gp_total,gp_online,gp_cached,gp_save;
static unsigned gp_fresh_windows;
static char gp_roles_guild[24];
static unsigned long long gp_last_refresh,gp_save_at,gp_roles_at;
static json_t *gp_roles;
int vf_guild_panel_request(const char *gid,const char *cid){
 if(gw_commands<0||!vf_id(gid)||!vf_id(cid))return 0;
 store_lock();int same=!strcmp(gp_user,store_me_id())&&!strcmp(gp_guild,gid)&&!strcmp(gp_channel,cid);
 if(!same){gp_ready=gp_cached=gp_save=0;gp_fresh_windows=0;gp_total=0;gp_online=-1;memset(gp_rows,0,sizeof gp_rows);}
 cp(gp_user,sizeof gp_user,store_me_id());cp(gp_guild,sizeof gp_guild,gid);cp(gp_channel,sizeof gp_channel,cid);store_unlock();
 sceKernelLockMutex(gw_commands,1,NULL);cp(gp_pending_guild,sizeof gp_pending_guild,gid);cp(gp_pending_channel,sizeof gp_pending_channel,cid);gp_dirty=1;sceKernelUnlockMutex(gw_commands,1);return 1;
}
int vf_guild_panel_snapshot(const char *uid,const char *gid,const char *cid,vf_guild_row *rows,int *total,int *online){
 int n=-1;store_lock();
 if(gp_ready&&store_find_guild(gid)&&store_find_channel(cid)&&!store_find_channel(cid)->hidden&&!strcmp(uid,gp_user)&&!strcmp(uid,store_me_id())&&!strcmp(gid,gp_guild)&&!strcmp(cid,gp_channel)){
  n=0;for(int i=0;i<VF_GUILD_ROWS;i++)if(gp_rows[i].kind)rows[n++]=gp_rows[i];
  *total=gp_total;*online=gp_online;
 }store_unlock();return n;
}
static json_t *gp_role(const char *id){
 size_t i;json_t *r;json_array_foreach(gp_roles,i,r)if(!strcmp(id,str(r,"id")))return r;return NULL;
}
static unsigned gp_color(json_t *m,const char *gid){
 unsigned best=0;int pos=-2147483647;const char *bid="";size_t i;json_t *v;
 json_array_foreach(json_object_get(m,"roles"),i,v){
  const char *id=json_string_value(v);if(!id)continue;json_t *r=gp_role(id);if(!r)continue;
  unsigned rgb=(unsigned)json_integer_value(json_object_get(r,"color"))&0xffffffu;int p=(int)json_integer_value(json_object_get(r,"position"));
  if(rgb&&(!best||vf_role_above(p,id,pos,bid))){best=rgb;pos=p;bid=id;}
 }
 if(!best)best=(unsigned)json_integer_value(json_object_get(gp_role(gid),"color"))&0xffffffu;
 return best;
}

static unsigned long long gw_now(void){return sceKernelGetProcessTimeWide()/1000ull;}
static struct {char cid[24],uid[24],name[80];unsigned long long until;} vf_typers[32];
/* Caller holds store mutex. Expire independently; never mix channels. */
static void vf_typing_event(const char *cid,const char *uid,const char *label){
 unsigned at=0;for(unsigned i=0;i<32;i++){if(!strcmp(vf_typers[i].cid,cid)&&!strcmp(vf_typers[i].uid,uid)){at=i;break;}if(vf_typers[i].until<vf_typers[at].until)at=i;}
 cp(vf_typers[at].cid,24,cid);cp(vf_typers[at].uid,24,uid);cp(vf_typers[at].name,80,label);vf_typers[at].until=gw_now()+10000;
 store_set_typing(cid,label,gw_now());store_touch();
}
static void vf_typing_stop(const char *cid,const char *uid){for(unsigned i=0;i<32;i++)if(!strcmp(vf_typers[i].cid,cid)&&!strcmp(vf_typers[i].uid,uid))vf_typers[i].until=0;}
int vf_typing_names_locked(const char *cid,char *out,unsigned cap){
 if(!out||!cap)return 0;out[0]=0;int count=0;unsigned long long now=gw_now();
 for(unsigned i=0;i<32;i++)if(vf_typers[i].until>now&&!strcmp(cid,vf_typers[i].cid)){if(count<2){size_t k=strlen(out);snprintf(out+k,cap-k,"%s%s",count?", ":"",vf_typers[i].name);}count++;}
 return count;
}
/* Disk I/O stays on the gateway worker, not the render thread or store lock. */
static void gp_cache_load(const char *gid,const char *cid){
 char scope[50];snprintf(scope,sizeof scope,"%s-%s",gid,cid);
 json_t *j=vf_cache_read(VF_CACHE_MEMBERS,scope);if(!j)return;
 json_t *items=json_object_get(j,"rows");store_lock();
 if(!gp_ready&&!strcmp(gid,gp_guild)&&!strcmp(cid,gp_channel)&&!strcmp(gp_user,store_me_id())&&json_is_array(items)&&json_array_size(items)<=VF_GUILD_ROWS){
  memset(gp_rows,0,sizeof gp_rows);size_t i;json_t *v;json_array_foreach(items,i,v){
   vf_guild_row *r=&gp_rows[i];int k=(int)json_integer_value(json_object_get(v,"kind"));if(k!=1&&k!=2)continue;
   r->kind=k;r->status=-1;r->count=(int)json_integer_value(json_object_get(v,"count"));r->bot=json_is_true(json_object_get(v,"bot"));r->owner=json_is_true(json_object_get(v,"owner"));r->rgb=(unsigned)json_integer_value(json_object_get(v,"rgb"))&0xffffffu;
   cp(r->id,sizeof r->id,str(v,"id"));cp(r->avatar,sizeof r->avatar,str(v,"avatar"));cp(r->label,sizeof r->label,str(v,"label"));if(k==2&&!vf_id(r->id))r->kind=0;
  }
  gp_total=(int)json_integer_value(json_object_get(j,"total"));gp_online=-1;gp_ready=gp_cached=1;store_touch();
 }store_unlock();json_decref(j);
}
static void gp_cache_flush(void){
 if(gw_now()<gp_save_at)return;
 char scope[50];json_t *rows=NULL,*data=NULL;store_lock();
 if(gp_save&&gp_ready&&!gp_cached&&gp_fresh_windows==3u){
  rows=json_array();if(rows){for(int i=0;i<VF_GUILD_ROWS;i++){vf_guild_row *r=&gp_rows[i];
   json_t *v=json_pack("{s:i,s:i,s:b,s:b,s:i,s:s,s:s,s:s}","kind",r->kind,"count",r->count,"bot",r->bot,"owner",r->owner,"rgb",(int)r->rgb,"id",r->id,"avatar",r->avatar,"label",r->label);if(!v||json_array_append_new(rows,v)<0){json_decref(rows);rows=NULL;break;}}
   if(rows)data=json_pack("{s:i,s:o}","total",gp_total,"rows",rows);}
  snprintf(scope,sizeof scope,"%s-%s",gp_guild,gp_channel);gp_save=0;
 }store_unlock();if(data){vf_cache_write(VF_CACHE_MEMBERS,scope,data);json_decref(data);gp_save_at=gw_now()+5000;}
}
static int ws_json(ws_client *w,json_t *j){
 if(!j)return -1;char *s=json_dumps(j,JSON_COMPACT);json_decref(j);if(!s)return -1;
 size_t n=strlen(s);int rc=n>16384?-1:ws_send_text(w,s,(int)n);vf_clear(s,n);free(s);return rc;
}
static int presence_num(const char *s){return !strcmp(s,"online")?1:!strcmp(s,"idle")?2:!strcmp(s,"dnd")?3:0;}
static void apply_presence(json_t *d){const char *id=str(json_object_get(d,"user"),"id");if(!vf_id(id))id=str(d,"user_id");if(!vf_id(id))return;store_set_presence(id,presence_num(str(d,"status")));store_set_activity(id,str(json_object_get(d,"custom_status"),"text"));}
/* Called while holding the store lock, only on the Gateway thread. */
static void gp_apply(json_t *d){
 const char *gid=str(d,"guild_id"),*cid=str(d,"channel_id");
 if(strcmp(gid,gp_guild)||strcmp(cid,gp_channel)||strcmp(gp_user,store_me_id()))return;
 json_t *ops=json_object_get(d,"ops");size_t k;json_t *op;
 int accepted=0;
 json_array_foreach(ops,k,op){
  if(strcmp(str(op,"op"),"SYNC"))continue;
  json_t *range=json_object_get(op,"range"),*items=json_object_get(op,"items");
  if(!json_is_integer(json_array_get(range,0))||!json_is_integer(json_array_get(range,1))||!json_is_array(items))continue;
  int start=(int)json_integer_value(json_array_get(range,0)),end=(int)json_integer_value(json_array_get(range,1));
  if(!vf_guild_range(start,end))continue;
  if(start==0&&end==99)gp_fresh_windows|=1u;
  if(start==100&&end==199)gp_fresh_windows|=2u;
  memset(gp_rows+start,0,(size_t)(end-start+1)*sizeof *gp_rows);
  size_t i;json_t *v;json_array_foreach(items,i,v){
   if(i>(size_t)(end-start))break;vf_guild_row *r=&gp_rows[start+i];
   json_t *g=json_object_get(v,"group"),*m=json_object_get(v,"member");
   if(json_is_object(g)){
    const char *id=str(g,"id");r->kind=1;r->count=(int)json_integer_value(json_object_get(g,"count"));if(r->count<0)r->count=0;
    cp(r->id,sizeof r->id,id);
    const char *label=!strcmp(id,"online")||!strcmp(id,"offline")?id:str(gp_role(id),"name");
    cp(r->label,sizeof r->label,label);
   }else if(json_is_object(m)){
    json_t *u=json_object_get(m,"user"),*pr=json_object_get(m,"presence");const char *id=str(u,"id"),*nick=str(m,"nick");
    if(!vf_id(id))continue;r->kind=2;cp(r->id,sizeof r->id,id);cp(r->label,sizeof r->label,*nick?nick:name(u));
    cp(r->avatar,sizeof r->avatar,str(u,"avatar"));r->status=json_is_string(json_object_get(pr,"status"))?presence_num(str(pr,"status")):-1;
    r->bot=json_is_true(json_object_get(u,"bot"));r->owner=*gp_owner&&!strcmp(id,gp_owner);r->rgb=gp_color(m,gid);
    cp(r->activity,sizeof r->activity,str(json_object_get(pr,"custom_status"),"text"));
    store_user_cache(id,name(u),str(u,"avatar"));if(r->status>=0)store_set_presence(id,r->status);
   }
  }accepted=1;
 }
 if(accepted){gp_total=(int)json_integer_value(json_object_get(d,"member_count"));gp_online=(int)json_integer_value(json_object_get(d,"online_count"));gp_ready=1;gp_cached=gp_fresh_windows!=3u;gp_save=!gp_cached;if(gp_cached)gp_online=-1;store_touch();}
}
static void read_states(json_t *arr){size_t i;json_t *x;json_array_foreach(arr,i,x){const char *id=str(x,"id"),*mid=str(x,"last_message_id");channel *c=store_find_channel(id);if(!c||!vf_id(mid))continue;cp(c->last_read_id,sizeof c->last_read_id,mid);c->unread=idcmp(c->last_message_id,mid)>0;c->mentions=(int)json_integer_value(json_object_get(x,"mention_count"));if(c->unread)store_seed_dm_unread(c,1,false);}}
/* Under store lock. Merge only missing channels, retaining unread state. */
static int vf_merge_joined_guild(json_t *d,json_t *channels){
 const char *gid=str(d,"id");if(!vf_id(gid)||json_is_true(json_object_get(d,"unavailable")))return 0;
 guild *g=store_find_guild(gid);
 if(!g)g=store_add_guild(gid,str(d,"name"),str(d,"icon"));
 if(!g)return 0;
 if(json_is_string(json_object_get(d,"name")))cp(g->name,sizeof g->name,str(d,"name"));
 if(json_object_get(d,"icon"))cp(g->icon,sizeof g->icon,str(d,"icon"));
 if(json_object_get(d,"banner"))cp(g->banner,sizeof g->banner,str(d,"banner"));
 size_t i;json_t *v;json_array_foreach(channels,i,v){
  const char *id=str(v,"id");if(!vf_id(id))continue;
  if(!store_find_channel(id)){
   store_add_channel(g,id,str(v,"name"),(int)json_integer_value(json_object_get(v,"type")),(int)json_integer_value(json_object_get(v,"position")),str(v,"parent_id"),str(v,"last_message_id"));
   channel *ch=store_find_channel(id);if(ch)cp(ch->avatar,sizeof ch->avatar,str(v,"icon"));
  }
  vf_visual_channel_note(id,gid,v);
 }
 store_touch();return 1;
}
static void gw_dispatch(const char *event,json_t *d){
 if(!strcmp(event,"READY"))vf_folder_publish(json_object_get(json_object_get(d,"user_settings"),"guild_folders"));
 else if(!strcmp(event,"USER_SETTINGS_UPDATE"))vf_folder_publish(json_object_get(d,"guild_folders"));
 if(!strcmp(event,"USER_SETTINGS_UPDATE")){json_t *flags=json_object_get(d,"incoming_call_flags");if(json_is_integer(flags))__atomic_store_n(&vf_silent_calls,(json_integer_value(flags)&32)!=0,__ATOMIC_RELEASE);}

 if(!json_is_object(d))return;store_lock();
 vf_voice_event(event,d);
 const char *cid=str(d,"channel_id"),*mid=str(d,"id");
 if(!strcmp(event,"READY")){
  memset(vf_typers,0,sizeof vf_typers);json_t *u=json_object_get(d,"user");if(vf_id(str(u,"id")))store_set_me(str(u,"username"),str(u,"global_name"),str(u,"id"),str(u,"avatar"));
  json_t *arr=json_object_get(d,"private_channels");size_t i;json_t *v;json_array_foreach(arr,i,v)if(vf_id(str(v,"id"))&&!store_find_channel(str(v,"id")))add_dm(v);
  read_states(json_object_get(d,"read_states"));arr=json_object_get(d,"presences");json_array_foreach(arr,i,v)apply_presence(v);
  arr=json_object_get(d,"relationships");if(json_is_array(arr))apply_relationships(arr);
  json_t *notes=json_object_get(d,"notes");if(json_is_object(notes)){store_clear_notes();const char *k;json_t *v;json_object_foreach(notes,k,v)if(vf_id(k)&&json_is_string(v))store_set_note(k,json_string_value(v));}
  store_touch();
 }else if(!strcmp(event,"GUILD_CREATE")&&vf_id(mid)){vf_merge_joined_guild(d,json_object_get(d,"channels"));
 }else if(!strcmp(event,"MESSAGE_CREATE")&&vf_id(cid)&&vf_id(mid)){
  message m;parse_message(d,&m);vf_typing_stop(cid,m.author_id);channel *c=store_find_channel(cid);int own=!strcmp(m.author_id,store_me_id());if(!own&&!__atomic_load_n(&g_settings.mute_message_sounds,__ATOMIC_RELAXED)&&(c&&(c->type==CH_DM||c->type==CH_GROUP_DM||!strcmp(cid,store_open_channel()))))sounds_play(SOUND_MESSAGE);
  if(!strcmp(cid,store_open_channel())&&!store_msg_loading()){upsert_msg(&m);if(c&&idcmp(mid,c->last_message_id)>0)cp(c->last_message_id,sizeof c->last_message_id,mid);}
  else if(c&&!own&&idcmp(mid,c->last_message_id)>0){store_bump_unread(cid,mid,false);if(c->type==CH_DM||c->type==CH_GROUP_DM)store_notice_set(cid,mid,m.author,m.content);}
 }else if(!strcmp(event,"MESSAGE_UPDATE")&&vf_id(mid)&&!strcmp(cid,store_open_channel())){
  if(json_is_object(json_object_get(d,"author"))&&json_is_string(json_object_get(d,"content"))){message m;parse_message(d,&m);upsert_msg(&m);}
  else if(json_is_string(json_object_get(d,"content")))store_update_message(mid,str(d,"content"));
 }else if(!strcmp(event,"MESSAGE_DELETE")&&vf_id(mid)&&!strcmp(cid,store_open_channel()))store_delete_message(mid);
 else if(!strcmp(event,"MESSAGE_DELETE_BULK")&&!strcmp(cid,store_open_channel())){size_t i;json_t *v;json_array_foreach(json_object_get(d,"ids"),i,v)if(json_is_string(v))store_delete_message(json_string_value(v));}
 else if(!strcmp(event,"MESSAGE_ACK")){const char *id=str(d,"message_id");if(vf_id(cid)&&vf_id(id))store_ack_read(cid,id);}
 else if(!strcmp(event,"CHANNEL_UPDATE")&&vf_id(mid)){channel *ch=store_find_channel(mid);if(ch){if(json_is_string(json_object_get(d,"name")))cp(ch->name,sizeof ch->name,str(d,"name"));if(json_object_get(d,"icon"))cp(ch->avatar,sizeof ch->avatar,str(d,"icon"));vf_visual_channel_note(mid,str(d,"guild_id"),d);store_touch();}}
 else if(!strcmp(event,"GUILD_MEMBER_LIST_UPDATE"))gp_apply(d);
 else if(!strcmp(event,"PRESENCE_UPDATE")){apply_presence(d);const char *uid=str(json_object_get(d,"user"),"id");if(!vf_id(uid))uid=str(d,"user_id");if(vf_id(uid))for(int k=0;k<VF_GUILD_ROWS;k++)if(gp_rows[k].kind==2&&!strcmp(gp_rows[k].id,uid)){gp_rows[k].status=presence_num(str(d,"status"));cp(gp_rows[k].activity,sizeof gp_rows[k].activity,str(json_object_get(d,"custom_status"),"text"));}store_touch();}
 else if(!strcmp(event,"TYPING_START")&&vf_id(cid)){const char *uid=str(d,"user_id");if(vf_id(uid)&&strcmp(uid,store_me_id())){char nick[80]="",avatar[40]="";store_user_identity(uid,nick,avatar);json_t *member=json_object_get(d,"member");const char *n=str(member,"nick");if(!*n)n=name(json_object_get(member,"user"));vf_typing_event(cid,uid,*n?n:*nick?nick:"Someone");}}
 else if((!strcmp(event,"CHANNEL_CREATE")||!strcmp(event,"THREAD_CREATE"))&&vf_id(mid)&&!store_find_channel(mid)){int type=(int)json_integer_value(json_object_get(d,"type"));if(type==CH_DM||type==CH_GROUP_DM)add_dm(d);else{guild *g=store_find_guild(str(d,"guild_id"));if(g){store_add_channel(g,mid,str(d,"name"),type,(int)json_integer_value(json_object_get(d,"position")),str(d,"parent_id"),str(d,"last_message_id"));vf_visual_channel_note(mid,g->id,d);channel *ch=store_find_channel(mid);if(ch)cp(ch->avatar,sizeof ch->avatar,str(d,"icon"));}}store_touch();}
 else if(!strcmp(event,"USER_UPDATE")&&vf_id(mid)){
  if(!strcmp(mid,store_me_id()))store_set_me(str(d,"username"),str(d,"global_name"),mid,str(d,"avatar"));
  int n=0;member_row *fr=store_friends(&n);for(int k=0;k<n;k++)if(!strcmp(fr[k].id,mid)){if(*name(d))cp(fr[k].text,sizeof fr[k].text,name(d));if(json_object_get(d,"avatar"))cp(fr[k].avatar,sizeof fr[k].avatar,str(d,"avatar"));}
  for(int k=0;k<VF_GUILD_ROWS;k++)if(gp_rows[k].kind==2&&!strcmp(gp_rows[k].id,mid)&&json_object_get(d,"avatar"))cp(gp_rows[k].avatar,sizeof gp_rows[k].avatar,str(d,"avatar"));
  store_touch();
 }
 else if(!strcmp(event,"GUILD_UPDATE")&&vf_id(mid)){guild *g=store_find_guild(mid);if(g){if(json_is_string(json_object_get(d,"name")))cp(g->name,sizeof g->name,str(d,"name"));if(json_object_get(d,"icon"))cp(g->icon,sizeof g->icon,str(d,"icon"));if(json_object_get(d,"banner"))cp(g->banner,sizeof g->banner,str(d,"banner"));store_touch();}}
 else if((!strcmp(event,"CHANNEL_DELETE")||!strcmp(event,"THREAD_DELETE"))&&vf_id(mid)){if(!strcmp(mid,store_open_channel()))store_clear_messages();if(!strcmp(mid,gp_channel)){gp_ready=gp_cached=gp_save=0;memset(gp_rows,0,sizeof gp_rows);}store_remove_channel(mid);store_touch();}
 else if(!strcmp(event,"GUILD_DELETE")&&vf_id(mid)&&!json_is_true(json_object_get(d,"unavailable"))){if(!strcmp(mid,gp_guild)){gp_ready=gp_cached=gp_save=0;memset(gp_rows,0,sizeof gp_rows);}store_remove_guild(mid);store_touch();}
 else if(!strcmp(event,"USER_NOTE_UPDATE")){const char *uid=str(d,"id");if(vf_id(uid))store_set_note(uid,str(d,"note"));}
 store_unlock();
 if(!strcmp(event,"READY")){json_t *fr=json_object_get(d,"relationships");if(json_is_array(fr))vf_cache_write(VF_CACHE_FRIENDS,"1",fr);}
 if((!strcmp(event,"CHANNEL_DELETE")||!strcmp(event,"THREAD_DELETE"))&&vf_id(mid))vf_cache_forget(VF_CACHE_CHAT,mid);
}
static void gw_member_fetch(const char *gid,const char *cid){
 if(!vf_id(gid))return;char path[120];snprintf(path,sizeof path,"/v1/guilds/%s/members?limit=199",gid);
 int rc;json_t *j=call("GET",path,NULL,&rc);
 if(json_is_array(j)){store_lock();if(!strcmp(cid,store_open_channel())){
  store_members_begin(gid);store_add_member_group("Members",(int)json_array_size(j));size_t i;json_t *v;json_array_foreach(j,i,v){json_t *u=json_object_get(v,"user");const char *id=str(u,"id"),*nick=str(v,"nick");if(vf_id(id)){store_user_cache(id,name(u),str(u,"avatar"));store_add_member(*nick?nick:name(u),id,str(u,"avatar"),store_member_status(id));}}store_touch();}
  store_unlock();
 }if(j)json_decref(j);
}
/* One bounded REST worker, latest selection wins. Gateway keeps processing
 * voice, presence, message events and heartbeat while members load. */
static int gw_members_worker(SceSize n,void *arg){
 (void)n;(void)arg;
 while(__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE)){
  char gid[24]="",cid[24]="";int pending=0;
  sceKernelLockMutex(gw_commands,1,NULL);
  pending=gw_members_dirty;gw_members_dirty=0;
  if(pending){cp(gid,sizeof gid,gw_member_guild);cp(cid,sizeof cid,gw_member_channel);}
  sceKernelUnlockMutex(gw_commands,1);
  if(pending&&__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE))gw_member_fetch(gid,cid);
  else sceKernelDelayThread(100000);
 }
 return 0;
}
static int gp_subscribe(ws_client *w,const char *gid,const char *cid){
 if(!vf_id(gid)||!vf_id(cid))return 0;
 gp_cache_load(gid,cid);gp_last_refresh=gw_now();
 if(strcmp(gid,gp_roles_guild)){if(gp_roles)json_decref(gp_roles);gp_roles=NULL;gp_owner[0]=0;gp_roles_at=0;cp(gp_roles_guild,sizeof gp_roles_guild,gid);}
 store_lock();gp_fresh_windows=0;store_unlock();
 /* Fetch authoritative names and role colours, not guessed labels. */
 if(!gp_roles||!gp_roles_at||gw_now()-gp_roles_at>=300000){
 char path[96];int rc;
 snprintf(path,sizeof path,"/v1/guilds/%s/roles",gid);
 json_t *roles=call("GET",path,NULL,&rc);
 if(rc==403||rc==404){char scope[50];snprintf(scope,sizeof scope,"%s-%s",gid,cid);vf_cache_forget(VF_CACHE_MEMBERS,scope);store_lock();if(!strcmp(gid,gp_guild)&&!strcmp(cid,gp_channel)){gp_ready=gp_cached=gp_save=0;memset(gp_rows,0,sizeof gp_rows);}store_unlock();if(roles)json_decref(roles);return 0;}
 if(json_is_array(roles)){if(gp_roles)json_decref(gp_roles);gp_roles=roles;}else if(roles)json_decref(roles);
 snprintf(path,sizeof path,"/v1/guilds/%s",gid);
 json_t *g=call("GET",path,NULL,&rc);if(json_is_object(g)){cp(gp_owner,sizeof gp_owner,str(g,"owner_id"));if(json_object_get(g,"banner")){store_lock();guild *local=store_find_guild(gid);if(local&&strcmp(local->banner,str(g,"banner"))){cp(local->banner,sizeof local->banner,str(g,"banner"));store_touch();}store_unlock();}}if(g)json_decref(g);if(gp_roles)gp_roles_at=gw_now();
 }
 /* Clear stale metadata if another UI request superseded this one. */
 store_lock();int valid=!strcmp(gid,gp_guild)&&!strcmp(cid,gp_channel)&&!strcmp(gp_user,store_me_id());store_unlock();if(!valid)return 0;
 json_t *payload=json_pack("{s:i,s:{s:{s:{s:b,s:{s:[[i,i],[i,i]]}}}}}","op",14,"d","subscriptions",gid,"active",1,"member_list_channels",cid,0,99,100,199);
 if(!payload)return -1;return ws_json(w,payload);
}
static int gw_drain(ws_client *w){
 char status[16],custom[129],gid[24],cid[24],pg[24],pc[24];int pd,cd,md,gpd;
 sceKernelLockMutex(gw_commands,1,NULL);pd=gw_presence_dirty;cd=gw_custom_dirty;md=gw_members_thread<0?gw_members_dirty:0;gw_presence_dirty=gw_custom_dirty=0;if(gw_members_thread<0)gw_members_dirty=0;cp(status,sizeof status,gw_status_value);cp(custom,sizeof custom,gw_custom);cp(gid,sizeof gid,gw_member_guild);cp(cid,sizeof cid,gw_member_channel);gpd=gp_dirty;gp_dirty=0;cp(pg,sizeof pg,gp_pending_guild);cp(pc,sizeof pc,gp_pending_channel);sceKernelUnlockMutex(gw_commands,1);
 if(pd||cd){json_t *d=json_pack("{s:s,s:b}","status",status,"mobile",1);if(!d)return -1;if(cd)json_object_set_new(d,"custom_status",*custom?json_pack("{s:s}","text",custom):json_null());if(ws_json(w,json_pack("{s:i,s:o}","op",3,"d",d))<0)return -1;}
 if(vf_voice_drain(w)<0)return -1;
 if(md)gw_member_fetch(gid,cid);
 if(!gpd&&pg[0]&&pc[0]&&gw_now()-gp_last_refresh>=60000)gpd=1;
 if(gpd&&gp_subscribe(w,pg,pc)<0)return -1;
 gp_cache_flush();
 return 0;
}
static int gateway_worker(SceSize n,void *arg){
 (void)n;(void)arg;unsigned backoff=3;char url[600];
 if(!vf_secure_endpoint(session.gateway,"wss://")||snprintf(url,sizeof url,"%s%sv=1&encoding=json",session.gateway,strchr(session.gateway+6,'/')?"?":"/?")>=(int)sizeof url)return 0;
 while(__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE)){
  if(!net_is_connected()){sceKernelDelayThread(2000000);continue;}
  __atomic_store_n(&gw_state,1,__ATOMIC_RELEASE);ws_client *w=ws_open(url,gw_ca,NULL,"VitaFlux/0.1");
  if(w){char *buf=NULL;size_t cap=0;json_int_t seq=-1;unsigned interval=0;unsigned long long start=gw_now(),next=0,hb_sent=0;int identified=0,awaiting=0,ready=0,hb_request=0;
   while(__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE)){
    unsigned long long now=gw_now();if(!ready&&now-start>45000)break;
    int bytes=ws_recv(w,&buf,&cap);if(bytes<0){console_logf("[gateway] receive failed rc=%d",bytes);break;}
    if(bytes>0){
     json_t *j=json_loadb(buf,bytes,JSON_REJECT_DUPLICATES,NULL);if(!j)break;
     int op=(int)json_integer_value(json_object_get(j,"op"));json_t *d=json_object_get(j,"d");int close=0;
     if(op==10&&!identified){json_int_t iv=json_integer_value(json_object_get(d,"heartbeat_interval"));if(iv<1000||iv>120000)close=1;else{interval=(unsigned)iv;next=now+interval;json_t *id=json_pack("{s:i,s:{s:s,s:i,s:{s:s,s:s,s:s}}}","op",2,"d","token",session.token,"flags",4,"properties","os","PlayStation Vita","browser","VitaFlux","device","PS Vita");if(ws_json(w,id)<0)close=1;identified=1;}}
     else if(op==0){json_t *s=json_object_get(j,"s");if(json_is_integer(s))seq=json_integer_value(s);const char *ev=str(j,"t");gw_dispatch(ev,d);if(!strcmp(ev,"READY")){ready=1;backoff=3;__atomic_store_n(&gw_ready,1,__ATOMIC_RELEASE);__atomic_store_n(&gw_state,2,__ATOMIC_RELEASE);console_logf("[gateway] ready");}}
     else if(op==11){awaiting=0;console_logf("[gateway] heartbeat ack ms=%u",(unsigned)(gw_now()-hb_sent));}
     else if(op==1)hb_request=1;
     else if(op==7||op==9){console_logf("[gateway] server reconnect op=%d",op);close=1;}
     else if(op==12){vf_voice_error(d);}
     json_decref(j);if(close)break;
    }
    now=gw_now();
    if(interval&&awaiting&&now-hb_sent>=interval+5000ull){console_logf("[gateway] heartbeat timeout ms=%u",(unsigned)(now-hb_sent));break;}
    if(interval&&(hb_request||(!awaiting&&now>=next))){json_t *hb=json_object();if(!hb)break;json_object_set_new(hb,"op",json_integer(1));json_object_set_new(hb,"d",seq<0?json_null():json_integer(seq));if(ws_json(w,hb)<0){console_logf("[gateway] heartbeat send failed");break;}if(!awaiting)hb_sent=now;awaiting=1;hb_request=0;next=now+interval;}
    if(ready){unsigned long long drain=gw_now();int rc=gw_drain(w);unsigned elapsed=(unsigned)(gw_now()-drain);if(elapsed>1500)console_logf("[gateway] drain delayed ms=%u",elapsed);if(rc<0){console_logf("[gateway] drain failed rc=%d",rc);break;}}
    if(!bytes)sceKernelDelayThread(40000);
   }
   int code=ws_last_close_code(w);if(code==4004)__atomic_store_n(&gw_auth_bad,1,__ATOMIC_RELEASE);vf_voice_disconnect();ws_close(w);if(buf){vf_clear(buf,cap);free(buf);}console_logf("[gateway] closed code=%d",code);
   if(code==4004){__atomic_store_n(&gw_auth_bad,1,__ATOMIC_RELEASE);break;}
  }
  __atomic_store_n(&gw_ready,0,__ATOMIC_RELEASE);__atomic_store_n(&gw_state,0,__ATOMIC_RELEASE);
  for(unsigned t=0;t<backoff*10&&__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE);t++)sceKernelDelayThread(100000);
  if(backoff<60){backoff*=2;if(backoff>60)backoff=60;}
 }
 __atomic_store_n(&gw_ready,0,__ATOMIC_RELEASE);__atomic_store_n(&gw_state,0,__ATOMIC_RELEASE);return 0;
}
int gateway_start(const char *token,const char *ca){if(gw_thread>=0)return 0;if(!vf_token(token)||strcmp(token,session.token))return -1;gw_commands=sceKernelCreateMutex("vf_gw_cmd",0,0,NULL);if(gw_commands<0)return -1;__atomic_store_n(&gw_run,1,__ATOMIC_RELEASE);gw_thread=sceKernelCreateThread("vf_gateway",gateway_worker,0x65,0x100000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);if(gw_thread<0||sceKernelStartThread(gw_thread,0,NULL)<0){if(gw_thread>=0)sceKernelDeleteThread(gw_thread);gw_thread=-1;__atomic_store_n(&gw_run,0,__ATOMIC_RELEASE);return -1;}gw_members_thread=sceKernelCreateThread("vf_members_rest",gw_members_worker,0x75,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);if(gw_members_thread>=0&&sceKernelStartThread(gw_members_thread,0,NULL)<0){sceKernelDeleteThread(gw_members_thread);gw_members_thread=-1;}return 0;}
void gateway_stop(void){__atomic_store_n(&gw_run,0,__ATOMIC_RELEASE);if(gw_thread>=0){sceKernelWaitThreadEnd(gw_thread,NULL,NULL);sceKernelDeleteThread(gw_thread);gw_thread=-1;}if(gw_members_thread>=0){sceKernelWaitThreadEnd(gw_members_thread,NULL,NULL);sceKernelDeleteThread(gw_members_thread);gw_members_thread=-1;}if(gp_roles){json_decref(gp_roles);gp_roles=NULL;}gp_roles_at=0;gp_roles_guild[0]=0;gw_members_dirty=0;gw_member_guild[0]=gw_member_channel[0]=0;store_lock();gp_ready=0;gp_user[0]=gp_guild[0]=gp_channel[0]=0;memset(gp_rows,0,sizeof gp_rows);store_unlock();gp_dirty=0;}
bool gateway_auth_failed(void){return __atomic_load_n(&gw_auth_bad,__ATOMIC_ACQUIRE)!=0;}
const char *gateway_status(void){int s=__atomic_load_n(&gw_state,__ATOMIC_ACQUIRE);return s==2?"Fluxer Gateway connected":s==1?"Connecting Gateway":"REST fallback";}
void gateway_request_members(const char *gid,const char *cid){if(gw_commands<0||!vf_id(gid)||!vf_id(cid))return;sceKernelLockMutex(gw_commands,1,NULL);if(strcmp(gid,gw_member_guild)||strcmp(cid,gw_member_channel)){cp(gw_member_guild,sizeof gw_member_guild,gid);cp(gw_member_channel,sizeof gw_member_channel,cid);gw_members_dirty=1;}sceKernelUnlockMutex(gw_commands,1);}
void gateway_set_status(const char *s){if(gw_commands<0||!s||(strcmp(s,"online")&&strcmp(s,"idle")&&strcmp(s,"dnd")&&strcmp(s,"invisible")))return;sceKernelLockMutex(gw_commands,1,NULL);cp(gw_status_value,sizeof gw_status_value,s);gw_presence_dirty=1;sceKernelUnlockMutex(gw_commands,1);}
void gateway_set_custom_status(const char *s){if(gw_commands<0||!s||strlen(s)>128)return;sceKernelLockMutex(gw_commands,1,NULL);cp(gw_custom,sizeof gw_custom,s);gw_custom_dirty=1;sceKernelUnlockMutex(gw_commands,1);}

int discord_set_guild_muted(const char *gid,int muted,const char *t,const char *c){if(!vf_id(gid))return -1;char path[128];snprintf(path,sizeof path,"/v1/users/@me/guilds/%s/settings",gid);return owned_body("PATCH",path,json_pack("{s:b,s:n}","muted",!!muted,"mute_config"));}
int discord_crosspost(const char *cid,const char *mid,const char *t,const char *c){if(!vf_id(cid)||!vf_id(mid))return -1;char path[140];snprintf(path,sizeof path,"/v1/channels/%s/messages/%s/crosspost",cid,mid);return owned_body("POST",path,json_object());}
int discord_forward_message(const char *to,const char *from,const char *mid,const char *t,const char *c){if(!vf_id(to)||!vf_id(from)||!vf_id(mid))return -1;char path[100];snprintf(path,sizeof path,"/v1/channels/%s/messages",to);return owned_body("POST",path,json_pack("{s:{s:i,s:s,s:s},s:{s:[]}}","message_reference","type",1,"channel_id",from,"message_id",mid,"allowed_mentions","parse"));}
int discord_create_thread(const char *cid,const char *mid,const char *name,const char *t,const char *c){if(!vf_id(cid)||!vf_id(mid)||!name||!*name)return -1;char path[150];snprintf(path,sizeof path,"/v1/channels/%s/messages/%s/threads",cid,mid);return owned_body("POST",path,json_pack("{s:s}","name",name));}
int discord_create_forum_post(const char *fid,const char *title,const char *content,const char *tag,const char *t,const char *c){
 if(!vf_id(fid)||!title||!*title||!content||!*content||(tag&&*tag&&!vf_id(tag)))return -1;char path[100];snprintf(path,sizeof path,"/v1/channels/%s/threads",fid);
 json_t *b=json_pack("{s:s,s:{s:s,s:{s:[]}}}","name",title,"message","content",content,"allowed_mentions","parse");if(!b)return -1;if(tag&&*tag)json_object_set_new(b,"applied_tags",json_pack("[s]",tag));return owned_body("POST",path,b);
}
int discord_get_forum_tags(const char *fid,char ids[][24],char names[][40],int max,const char *t,const char *c){
 if(!vf_id(fid)||!ids||!names||max<1)return -1;char path[100];snprintf(path,sizeof path,"/v1/channels/%s",fid);int rc,n=0;json_t *j=call("GET",path,NULL,&rc);if(!j)return -1;
 size_t i;json_t *v;json_array_foreach(json_object_get(j,"available_tags"),i,v){if(n>=max)break;if(vf_id(str(v,"id"))){cp(ids[n],24,str(v,"id"));cp(names[n],40,str(v,"name"));n++;}}json_decref(j);return n;
}
int discord_get_active_threads(const char *gid,const char *parent,channel *out,int max,const char *t,const char *c){
 if(!vf_id(parent)||!out||max<1)return -1;int n=0;
 for(int offset=0;offset<100&&n<max;offset+=25){
  char path[160];snprintf(path,sizeof path,"/v1/channels/%s/threads/search?archived=false&limit=25&offset=%d",parent,offset);int rc;json_t *j=call("GET",path,NULL,&rc);
  if(!j||rc!=200){if(j)json_decref(j);return n?n:-1;}
  json_t *a=json_object_get(j,"threads");size_t i;json_t *v;json_array_foreach(a,i,v){if(n>=max)break;if(!vf_id(str(v,"id")))continue;channel *ch=&out[n++];memset(ch,0,sizeof *ch);cp(ch->id,sizeof ch->id,str(v,"id"));cp(ch->name,sizeof ch->name,str(v,"name"));cp(ch->parent_id,sizeof ch->parent_id,parent);cp(ch->last_message_id,sizeof ch->last_message_id,str(v,"last_message_id"));ch->type=(int)json_integer_value(json_object_get(v,"type"));}
  int more=json_is_true(json_object_get(j,"has_more"));json_decref(j);if(!more)break;
 }return n;
}
int vf_discovery_join(const char *gid){
 char path[100];if(!vf_id(gid)||!vf_discovery_join_path(gid,path,sizeof path))return -1;
 int rc=request_status("POST",path,NULL);console_logf("[discovery] join HTTP=%d",rc);
 if(rc>=200&&rc<300){
  /* GUILD_CREATE is the main update; REST fallback if gateway is delayed. */
  int status=0;snprintf(path,sizeof path,"/v1/guilds/%s",gid);
  json_t *g=call("GET",path,NULL,&status);
  if(json_is_object(g)&&!strcmp(str(g,"id"),gid)){
   snprintf(path,sizeof path,"/v1/guilds/%s/channels",gid);
   json_t *a=call("GET",path,NULL,&status);store_lock();vf_merge_joined_guild(g,a);store_unlock();if(a)json_decref(a);
  }
  if(g)json_decref(g);
 }
 return rc;
}
int discord_discover(const char *query,discord_discovery_guild *out,int cap,const char *t,const char *c){
 if(!out||cap<=0)return -1;char enc[200]="",path[320];if(query&&*query&&!pct(query,enc,sizeof enc))return -1;snprintf(path,sizeof path,"/v1/discovery/guilds?limit=%d%s%s",cap>48?48:cap,*enc?"&query=":"",enc);
 int rc,n=0;json_t *j=call("GET",path,NULL,&rc);if(!j)return -1;size_t i;json_t *v;json_array_foreach(json_object_get(j,"guilds"),i,v){if(n>=cap)break;if(!vf_id(str(v,"id")))continue;discord_discovery_guild *g=&out[n++];memset(g,0,sizeof *g);cp(g->id,sizeof g->id,str(v,"id"));cp(g->name,sizeof g->name,str(v,"name"));cp(g->description,sizeof g->description,str(v,"description"));cp(g->icon,sizeof g->icon,str(v,"icon"));cp(g->splash,sizeof g->splash,str(v,"banner"));g->members=(int)json_integer_value(json_object_get(v,"member_count"));g->online=(int)json_integer_value(json_object_get(v,"online_count"));}json_decref(j);return n;
}

/* Calls lab 01.14: actual Fluxer membership and LiveKit signal probe.
 * No microphone capture or WebRTC media until the native media backend exists.
 * The gateway worker owns all call network operations. */
enum {VL_IDLE,VL_QUEUED,VL_JOINING,VL_PROBE,VL_SIGNAL_OK,VL_FAILED,VL_LEAVING};
static int vl_state,vl_pending,vl_outgoing,vl_ring_sent,vl_epoch,vl_probe_busy,vl_error,vl_flags_dirty,vl_last_mute,vl_last_deaf,vl_last_video;
static char vl_last_watch[192];
static unsigned long long vl_deadline,vl_incoming_until,vl_clock;
static char vl_guild[24],vl_channel[24],vl_conn[129],vl_incoming[24],vl_decline[24];
static char vl_me[24],vl_ignored[24];
static int vl_ring_answered;
static int vl_p2p,vl_mesh_granted;
static char vl_consent_cid[24],vl_rejoin_cid[24];
static unsigned long long vl_consent_until,vl_rejoin_until;
static int vl_rejoin_p2p;
static json_t *vl_mesh_in[VF_MESH_QUEUE],*vl_mesh_out[VF_MESH_QUEUE];
static unsigned vl_mesh_ni,vl_mesh_no;
static char vl_mesh_peer[129],vl_mesh_uid[24];
static void vl_mesh_clear(void){for(unsigned i=0;i<vl_mesh_ni;i++)json_decref(vl_mesh_in[i]);for(unsigned i=0;i<vl_mesh_no;i++)json_decref(vl_mesh_out[i]);vl_mesh_ni=vl_mesh_no=0;vl_mesh_peer[0]=vl_mesh_uid[0]=0;vl_mesh_granted=0;}
static vf_voice_roster gw_roster,lk_roster;
static struct {char cid[24],mid[24];int available;} vf_call_history[128];
static void vf_call_history_update(const char *cid,const char *mid,int available){
 int at=-1;for(int i=0;i<128;i++){if(!strcmp(cid,vf_call_history[i].cid)){at=i;break;}if(at<0&&!vf_call_history[i].cid[0])at=i;}
 if(at<0)return;if(mid&&vf_id(mid)){cp(vf_call_history[at].cid,24,cid);cp(vf_call_history[at].mid,24,mid);vf_call_history[at].available=available;}else if(!available)memset(&vf_call_history[at],0,sizeof vf_call_history[at]);
}
static vf_call_switch vl_switch;
static unsigned vl_retry_count;static unsigned long long vl_retry_at,vl_leave_guard;
static void vl_lock(void){sceKernelLockMutex(gw_commands,1,NULL);}
static void vl_unlock(void){sceKernelUnlockMutex(gw_commands,1);}
int vf_history_joinable(const char *cid,const char *mid){
 if(gw_commands<0||!vf_id(cid)||!vf_id(mid)||!__atomic_load_n(&gw_ready,__ATOMIC_ACQUIRE))return 0;
 int ok=0;vl_lock();for(int i=0;i<128;i++)if(vf_call_history[i].available&&!strcmp(cid,vf_call_history[i].cid)&&!strcmp(mid,vf_call_history[i].mid)){ok=1;break;}vl_unlock();return ok;
}
static void vl_reset(void){vl_mesh_clear();vl_p2p=0;vl_clock=0;vl_state=VL_IDLE;vl_pending=0;vl_flags_dirty=0;vl_last_mute=vl_last_deaf=1;vl_last_video=0;vl_last_watch[0]=0;vl_outgoing=vl_ring_sent=vl_ring_answered=0;vl_channel[0]=vl_guild[0]=vl_conn[0]=0;vf_roster_clear(&lk_roster);vl_epoch++;}
static int vl_is_ready(void){return gw_commands>=0&&__atomic_load_n(&gw_ready,__ATOMIC_ACQUIRE);}
/* Consent is a join requirement, not an incoming call notification. */
static int vl_remote_present(const char *cid,const char *me);
static int vl_consent_pending(const char *cid){return !strcmp(cid,vl_consent_cid)&&gw_now()<vl_consent_until;}
static int vl_rejoin_pending(const char *cid){return !strcmp(cid,vl_rejoin_cid)&&gw_now()<vl_rejoin_until;}
static int vl_dm_existing(const char *cid,const char *me){return vl_consent_pending(cid)||vl_rejoin_pending(cid)||vl_remote_present(cid,me);}
static int vl_dm_p2p_hint(const char *cid){
 if(vl_consent_pending(cid)||(vl_rejoin_pending(cid)&&vl_rejoin_p2p))return 1;
 for(unsigned i=0;i<gw_roster.count;i++){const vf_voice_entry *e=&gw_roster.entries[i];if(!strcmp(e->channel,cid)&&!*e->guild&&strcmp(e->uid,vl_me)&&e->p2p)return 1;}
 return 0;
}
static void vl_remember_rejoin(void){
 if(!*vl_guild&&vf_id(vl_channel)&&vl_remote_present(vl_channel,vl_me)){
  cp(vl_rejoin_cid,24,vl_channel);vl_rejoin_until=gw_now()+30000;vl_rejoin_p2p=vl_p2p;
 }
}
/* Only called with gateway mutex held and previous transport stopped. */
static void vl_begin(const vf_call_target *t){
 vl_clock=0;
 cp(vl_me,sizeof vl_me,t->me);cp(vl_channel,sizeof vl_channel,t->channel);cp(vl_guild,sizeof vl_guild,t->guild);vl_conn[0]=0;
 int existing=!*t->guild&&vl_dm_existing(t->channel,t->me);
 if(!strcmp(vl_incoming,t->channel)){cp(vl_ignored,24,t->channel);vl_incoming[0]=0;}
 if(!strcmp(vl_consent_cid,t->channel))vl_consent_cid[0]=0;
 vf_roster_clear(&lk_roster);vl_outgoing=vf_call_should_ring(!!*t->guild,t->outgoing,existing);vl_p2p=t->p2p;vl_ring_sent=vl_ring_answered=0;vl_error=0;vl_flags_dirty=0;vl_last_mute=vl_last_deaf=1;
 vl_epoch++;vl_state=VL_QUEUED;vl_pending=1;vl_deadline=gw_now()+35000;
}
static int vl_start_mode(const char *gid,const char *cid,int outgoing,int p2p){
 console_logf("[voice] start request outgoing=%d",outgoing);console_logf("[p2p] requested=%d outgoing=%d",p2p,outgoing);
#ifndef VF_BG_RECOVERY_ONLY
 if(vf_bg_ui_active()||vf_bg_busy()){console_logf("[voice] start rejected reason=%d",4);console_logf("[bg] foreground blocked by busy marker");return -1;}
#endif
 if(voice_mic_test_active()){console_logf("[voice] start rejected reason=%d",5);return -1;}
 if(!vl_is_ready()||!vf_id(cid)||(gid&&*gid&&!vf_id(gid))){console_logf("[voice] start rejected reason=%d",1);return -1;}
 vf_call_target t={0};store_lock();cp(t.me,sizeof t.me,store_me_id());store_unlock();
 if(!vf_id(t.me)){console_logf("[voice] start rejected reason=%d",2);return -1;}
 cp(t.channel,sizeof t.channel,cid);cp(t.guild,sizeof t.guild,gid?gid:"");t.outgoing=outgoing;t.p2p=p2p;
 vl_lock();
 /* Explicit P2P selection may queue behind teardown, never bypass consent. */
 vl_retry_count=0;vl_retry_at=0;
 if(vl_switch.blocked){vl_unlock();console_logf("[voice] switch blocked by cleanup");return -1;}
 if(vl_state!=VL_IDLE&&vl_state!=VL_LEAVING&&vl_state!=VL_FAILED&&!vl_switch.pending&&!strcmp(vl_channel,cid)&&!strcmp(vl_guild,t.guild)){vl_unlock();return 0;}
 if(vl_state!=VL_IDLE||vl_probe_busy||vl_switch.pending||gw_now()<vl_leave_guard){
  vf_switch_queue(&vl_switch,&t);
  if(vl_state!=VL_IDLE&&vl_state!=VL_LEAVING){vl_state=VL_LEAVING;vl_pending=2;vl_deadline=gw_now()+10000;}
  vf_native_voice_mute(1);vf_native_voice_deafen(1);
  vl_unlock();console_logf("[voice] switch queued outgoing=%d",outgoing);return 0;
 }
 vl_begin(&t);vl_unlock();console_logf("[voice] start queued");return 0;
}
static int vl_start(const char *gid,const char *cid,int outgoing){return vl_start_mode(gid,cid,outgoing,0);}
int vf_voice_private_p2p(const char *cid,int outgoing){
 store_lock();channel *ch=store_find_channel(cid);int ok=ch&&ch->type==CH_DM;store_unlock();
 if(!outgoing){vl_lock();int ringing=(!strcmp(vl_incoming,cid)&&gw_now()<vl_incoming_until)||vl_dm_p2p_hint(cid);vl_unlock();if(!ringing){console_logf("[p2p] rejected reason=%d",2);return -1;}}
 if(!ok)console_logf("[p2p] rejected reason=%d",3);return ok?vl_start_mode("",cid,outgoing,1):-1;
}
/* Called on the UI's join worker. Authoritative REST data, never the icon.
 * Do not queue a voice state change or disconnect another call until allowed. */
int voice_join(const char *gid,const char *cid,const char *t,const char *ca){
 (void)t;(void)ca;
 if(!vf_id(gid)||!vf_id(cid)||!vl_is_ready())return VF_JOIN_ERROR;
 char uid[24],path[120];store_lock();cp(uid,sizeof uid,store_me_id());store_unlock();
 if(!vf_id(uid))return VF_JOIN_UNVERIFIED;
 vl_lock();int epoch=vl_epoch,initial=vl_state;vl_unlock();
 int rc=0,result=VF_JOIN_UNVERIFIED;json_t *g=NULL,*m=NULL,*ch=NULL;
 snprintf(path,sizeof path,"/v1/channels/%s",cid);ch=call("GET",path,NULL,&rc);
 if(rc==403||rc==404){result=VF_JOIN_DENIED;goto done;}
 if(rc!=200||!json_is_object(ch)||strcmp(str(ch,"id"),cid)||strcmp(str(ch,"guild_id"),gid)||json_integer_value(json_object_get(ch,"type"))!=CH_VOICE)goto done;
 snprintf(path,sizeof path,"/v1/guilds/%s",gid);g=call("GET",path,NULL,&rc);
 if(rc==403||rc==404){result=VF_JOIN_DENIED;goto done;}
 if(rc!=200||!json_is_object(g)||strcmp(str(g,"id"),gid))goto done;
 if(strcmp(str(g,"owner_id"),uid)){
  snprintf(path,sizeof path,"/v1/guilds/%s/members/@me",gid);m=call("GET",path,NULL,&rc);
  if(rc==403||rc==404){result=VF_JOIN_DENIED;goto done;}
  if(rc!=200||!json_is_object(m))goto done;
 }
 int allowed=vf_voice_permission(g,m,ch,gid,uid,cid);
 if(allowed<0)goto done;
 if(!allowed){result=VF_JOIN_DENIED;goto done;}
 store_lock();int current=!strcmp(uid,store_me_id());store_unlock();
 vl_lock();int unchanged=epoch==vl_epoch&&!(initial!=VL_LEAVING&&vl_state==VL_LEAVING);vl_unlock();
 if(!current||!unchanged){result=VF_JOIN_CANCELLED;goto done;}
 result=vl_start(gid,cid,0);
done:
 if(g)json_decref(g);if(m)json_decref(m);if(ch)json_decref(ch);
 console_logf("[voice] permission preflight result=%d",result);
 return result;
}
int vf_dm_call_state(const char *cid);
int voice_join_private(const char *cid,const char *t,const char *ca){(void)t;(void)ca;int state=vf_dm_call_state(cid);return vl_start("",cid,state==0);}
int voice_accept(const char *cid,const char *t,const char *ca){return vl_start("",cid,0);}
void voice_leave(void){if(vf_bg_ui_active()){vf_bg_ui_stop();return;}if(vf_native_voice_ready())sounds_play(SOUND_DISCONNECT);vf_native_voice_mute(1);vf_native_voice_deafen(1);console_logf("[voice] leave requested");if(gw_commands<0)return;vl_lock();vl_retry_count=0;vl_retry_at=0;vf_switch_cancel(&vl_switch);if(vl_state!=VL_IDLE){vl_remember_rejoin();if(!strcmp(vl_consent_cid,vl_channel))vl_consent_cid[0]=0;vl_pending=2;vl_state=VL_LEAVING;vl_deadline=gw_now()+10000;}vl_unlock();}
int voice_active(void){if(vf_bg_ui_active())return 1;if(gw_commands<0)return 0;vl_lock();int v=vl_state!=VL_IDLE||vl_switch.pending;vl_unlock();return v;}
int voice_connected(void){if(vf_bg_ui_active())return vf_bg_ui_ready();if(gw_commands<0)return 0;vl_lock();int ready=vl_state==VL_SIGNAL_OK&&!vl_switch.pending&&vf_native_voice_ready();vl_unlock();return ready;}
int voice_media_ready(void){return voice_connected();}
/* A call invite is one-shot. A participant leaving must never re-arm it. */
static int vl_remote_present(const char *cid,const char *me){
 for(unsigned i=0;i<gw_roster.count;i++)if(!strcmp(gw_roster.entries[i].channel,cid)&&strcmp(gw_roster.entries[i].uid,me))return 1;
 for(unsigned i=0;i<lk_roster.count;i++)if(!strcmp(lk_roster.entries[i].channel,cid)&&strcmp(lk_roster.entries[i].uid,me))return 1;
 return 0;
}
static void vl_observe_remote(void){
 if(vl_outgoing&&!vl_ring_answered&&vl_remote_present(vl_channel,vl_me)){vl_ring_answered=1;console_logf("[voice] outgoing invite answered");}
}
int voice_outgoing_waiting(void){
 if(gw_commands<0)return 0;vl_lock();vl_observe_remote();
 int wait=vl_outgoing&&vl_ring_sent&&!vl_ring_answered&&(vl_state==VL_JOINING||vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK);
 vl_unlock();return wait;
}
/* 0 none, 1 incoming invite, 2 existing call to join, 3 our active call. */
int vf_dm_call_state(const char *cid){
 if(gw_commands<0||!vf_id(cid))return 0;
 char bgcid[24];if(vf_bg_ui_channel(bgcid)&&!strcmp(cid,bgcid))return 3;
 char me[24];store_lock();cp(me,sizeof me,store_me_id());store_unlock();
 vl_lock();int state=vf_call_card(vl_state!=VL_IDLE&&!strcmp(cid,vl_channel),vl_consent_pending(cid),
  !strcmp(cid,vl_incoming)&&gw_now()<vl_incoming_until,!strcmp(cid,vl_ignored),vl_dm_existing(cid,me));
 vl_unlock();return state;
}
void vf_voice_ignore(const char *cid){
 if(gw_commands<0||!vf_id(cid))return;vl_lock();
 if(!strcmp(cid,vl_incoming)){cp(vl_ignored,sizeof vl_ignored,cid);console_logf("[voice] incoming ignored locally");}
 vl_unlock();
}
const char *voice_channel_id(void){static char snapshot[24];if(vf_bg_ui_channel(snapshot))return snapshot;if(gw_commands<0)return "";vl_lock();cp(snapshot,sizeof snapshot,vl_state==VL_IDLE&&vl_switch.pending?vl_switch.next.channel:vl_channel);vl_unlock();return snapshot;}
const char *voice_status(void){if(vf_bg_ui_active())return vf_bg_ui_ready()?(vf_bg_ui_p2p()?TR("P2P in background","P2P em segundo plano"):TR("LiveKit in background","LiveKit em segundo plano")):(vf_bg_ui_p2p()?TR("Transferring P2P...","Transferindo P2P..."):TR("Transferring LiveKit...","Transferindo LiveKit..."));if(gw_commands<0)return "Gateway unavailable";vl_lock();int state=vl_state,error=vl_error,p2p=vl_p2p,switching=vl_switch.pending,blocked=vl_switch.blocked,retrying=vl_retry_count&&vl_switch.pending;vl_unlock();
 if(retrying)return TR("Reconnecting (mic muted)...","Reconectando (microfone mudo)...");
 if(switching)return TR("Switching call...","Trocando de chamada...");
 if(blocked)return TR("Restart required: voice cleanup failed","Reinicie: falha ao liberar chamada");
 switch(state){
 case VL_QUEUED:return TR("Preparing call...","Preparando chamada...");
 case VL_JOINING:return TR("Connecting to voice...","Conectando à chamada...");
 case VL_PROBE:return p2p?TR("Waiting for P2P peer...","Aguardando conexão P2P..."):TR("Connecting audio...","Conectando áudio...");
 case VL_SIGNAL_OK:return p2p?TR("P2P call connected","Chamada P2P conectada"):TR("Voice connected","Chamada conectada");
 case VL_FAILED:return error==1?TR("Voice permission denied","Sem permissão para chamada"):error==2?TR("Channel full","Canal cheio"):error==3?TR("P2P connection unavailable","Conexão P2P indisponível"):error==4?TR("Encryption required","Criptografia obrigatória"):error==5?TR("Voice authorization failed","Falha na autorização da chamada"):error==7?TR("Call ended","Chamada encerrada"):error==8?TR("Connection interrupted","Conexão interrompida"):error==9?TR("P2P consent required","Confirme a chamada P2P"):TR("Could not connect call","Não foi possível conectar a chamada");
 case VL_LEAVING:return TR("Ending call...","Encerrando chamada...");
 default:return TR("No active call","Nenhuma chamada ativa");
 }
}
int voice_clock_started(void){if(vf_bg_ui_active())return vf_bg_ui_ready();if(gw_commands<0)return 0;vl_lock();int yes=vl_clock!=0&&vl_state==VL_SIGNAL_OK;vl_unlock();return yes;}
unsigned voice_elapsed_seconds(void){if(vf_bg_ui_active())return vf_bg_ui_elapsed();if(gw_commands<0)return 0;vl_lock();unsigned sec=vl_clock&&vl_state==VL_SIGNAL_OK?(unsigned)((gw_now()-vl_clock)/1000):0;vl_unlock();return sec;}
int voice_ping_ms(void){return vf_bg_ui_active()?-1:vf_native_voice_ping();}
void voice_set_muted(int muted){if(vf_bg_ui_active()){vf_bg_ui_set_mute(muted);return;}if(gw_commands<0)return;vl_lock();int ready=vl_state==VL_SIGNAL_OK&&!vl_switch.pending&&vf_native_voice_ready();if(ready){if(!muted&&vf_native_voice_deafened())vf_native_voice_deafen(0);vf_native_voice_mute(muted);}vl_unlock();console_logf("[rtc] mute control value=%d ready=%d",!!muted,ready);if(ready)sounds_play(muted?SOUND_MUTE:SOUND_UNMUTE);}
void voice_set_deafened(int deafened){if(vf_bg_ui_active()){vf_bg_ui_set_deaf(deafened);return;}if(gw_commands<0)return;vl_lock();int ready=vl_state==VL_SIGNAL_OK&&!vl_switch.pending&&vf_native_voice_ready();if(ready)vf_native_voice_deafen(deafened);vl_unlock();if(ready)sounds_play(deafened?SOUND_DEAF:SOUND_UNDEAF);}
int voice_deafened(void){return vf_bg_ui_active()?vf_bg_ui_deafened():vf_native_voice_deafened();}
int voice_audio_muted(void){return vf_bg_ui_active()?vf_bg_ui_muted():vf_native_voice_muted();}
int voice_audio_deafened(void){return vf_bg_ui_active()?vf_bg_ui_deafened():vf_native_voice_deafened();}
/* Only a hint from authenticated gateway roster or an explicit consent refusal.
 * Never joins a peer connection automatically. */
int vf_incoming_p2p(const char *cid){
 char bgcid[24];if(vf_bg_ui_channel(bgcid)&&!strcmp(cid,bgcid))return vf_bg_ui_p2p();
 if(gw_commands<0||!vf_id(cid))return 0;vl_lock();int on=0;
 on=vl_dm_p2p_hint(cid);
 vl_unlock();return on;
}
int voice_incoming(char *cid){if(gw_commands<0)return 0;vl_lock();int on=vl_state==VL_IDLE&&vl_incoming[0]&&strcmp(vl_incoming,vl_ignored)&&gw_now()<vl_incoming_until;if(on&&cid)cp(cid,24,vl_incoming);vl_unlock();return on;}
void voice_incoming_update(const char *cid,int ringing){if(gw_commands<0||!vf_id(cid))return;vl_lock();if(ringing){if(vf_call_ring_event(0,1,1,vl_state!=VL_IDLE&&!strcmp(cid,vl_channel),!strcmp(cid,vl_ignored))){cp(vl_incoming,24,cid);vl_incoming_until=gw_now()+30000;}}else if(!strcmp(cid,vl_incoming)){cp(vl_decline,24,cid);cp(vl_ignored,24,cid);vl_incoming[0]=0;}vl_unlock();}
/* Retain gateway voice states outside calls and supplement them with an
 * epoch-scoped LiveKit roster. Caller owns the gateway mutex. */
void voice_peer_update(const char *id,const char *cid,int stream,int video,int muted,int deaf){
 if(gw_commands<0||!vf_id(id)||!cid)return;vl_lock();
 if(vf_id(cid)&&!strcmp(cid,vl_channel))vf_roster_update(&gw_roster,id,vl_guild,cid,"",stream,video,muted,deaf);
 vl_unlock();
}
static int roster_collect(const vf_voice_roster *r,const char *cid,voice_peer *out,int n,int max,int fallback){
 for(unsigned i=0;i<r->count;i++){const vf_voice_entry *e=&r->entries[i];if(strcmp(e->channel,cid))continue;
  int j=0;while(j<n&&strcmp(out[j].id,e->uid))j++;
  if(j<n){if(!fallback){out[j].streaming|=e->streaming;out[j].video|=e->video;out[j].muted&=e->muted;out[j].deafened&=e->deaf;}continue;}
  if(n>=max)continue;voice_peer *x=&out[n++];memset(x,0,sizeof *x);cp(x->id,sizeof x->id,e->uid);cp(x->channel,sizeof x->channel,e->channel);x->streaming=e->streaming;x->video=e->video;x->muted=e->muted;x->deafened=e->deaf;
 }return n;
}
int voice_peers(const char *cid,voice_peer *out,int max){if(gw_commands<0||!out||max<=0||!vf_id(cid))return 0;vl_lock();int n=roster_collect(&gw_roster,cid,out,0,max,0);if(!strcmp(cid,vl_channel))n=roster_collect(&lk_roster,cid,out,n,max,1);vl_unlock();return n;}

/* Private, RAM-only thumbnails. Keys come from active gateway membership,
 * never from message URLs; credentials stay on the discovered API origin. */
static int vf_preview_conn(const char *s){return s&&*s&&strlen(s)<129&&strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(s);}
int vf_stream_preview_key(const char *uid,char *out,size_t cap){
 if(!out||!cap)return 0;out[0]=0;if(gw_commands<0||!vf_id(uid))return 0;
 vl_lock();int n=0;const vf_voice_entry *e=NULL;
 if(vl_state==VL_SIGNAL_OK&&strcmp(uid,vl_me))for(unsigned i=0;i<gw_roster.count;i++){
  const vf_voice_entry *v=&gw_roster.entries[i];if(!strcmp(v->uid,uid)&&!strcmp(v->channel,vl_channel)&&v->streaming&&vf_preview_conn(v->conn)){e=v;n++;}
 }
 int ok=0;if(n==1&&e){int z=snprintf(out,cap,"vf-stream:%d:%s:%s:%s:%llu",vl_epoch,*vl_guild?vl_guild:"dm",vl_channel,e->conn,gw_now()/60000ull);ok=z>0&&(size_t)z<cap;}
 vl_unlock();if(!ok)out[0]=0;return ok;
}
int vf_stream_preview_fetch(const char *key,unsigned char **out,int *outn){
 *out=NULL;*outn=0;if(gw_commands<0||mux<0||!key||strncmp(key,"vf-stream:",10))return -1;
 int ep=0,used=0;char gid[24],cid[24],conn[129];unsigned long long bucket=0;
 if(sscanf(key+10,"%d:%23[A-Za-z0-9]:%23[0-9]:%128[A-Za-z0-9_-]:%llu%n",&ep,gid,cid,conn,&bucket,&used)!=5||key[10+used]||!vf_id(cid)||(!vf_id(gid)&&strcmp(gid,"dm"))||!vf_preview_conn(conn))return -1;
 vl_lock();int allowed=vl_state==VL_SIGNAL_OK&&ep==vl_epoch&&!strcmp(cid,vl_channel)&&!strcmp(gid,*vl_guild?vl_guild:"dm");int member=0;
 if(allowed)for(unsigned i=0;i<gw_roster.count;i++){const vf_voice_entry *v=&gw_roster.entries[i];if(!strcmp(v->channel,cid)&&!strcmp(v->conn,conn)&&v->streaming&&strcmp(v->uid,vl_me))member=1;}
 vl_unlock();if(!member)return -1;
 char url[1024],auth[540],ca[256];
 sceKernelLockMutex(mux,1,NULL);
 int ok=vf_secure_endpoint(session.api,"https://")&&vf_token(session.token);
 size_t len=strlen(session.api);while(len&&session.api[len-1]=='/')len--;
 int z=snprintf(url,sizeof url,"%.*s/v1/streams/%s:%s:%s/preview",(int)len,session.api,gid,cid,conn);
 snprintf(auth,sizeof auth,"Authorization: %s",session.token);cp(ca,sizeof ca,gw_ca);
 sceKernelUnlockMutex(mux,1);
 if(!ok||z<=0||z>=(int)sizeof url){vf_clear(auth,sizeof auth);return -1;}
 const char *headers[]={"User-Agent: VitaFlux/0.1 (PlayStation Vita)","Accept: image/jpeg",auth,NULL};
 long http=0;net_lock();int rc=https_request("GET",url,ca,headers,NULL,0,out,outn,&http,1010000);net_unlock();vf_clear(auth,sizeof auth);
 vl_lock();allowed=vl_epoch==ep&&vl_state==VL_SIGNAL_OK;vl_unlock();
 console_logf("[video] thumbnail HTTP=%ld bytes=%d",http,*outn);
 if(!allowed||rc||http!=200||*outn<4||*outn>1000000||!(*out)||(*out)[0]!=0xff||(*out)[1]!=0xd8){free(*out);*out=NULL;*outn=0;return -1;}
 return 0;
}

static void roster_user(json_t *member){
 json_t *u=json_object_get(member,"user");const char *uid=str(u,"id");if(vf_id(uid))store_user_cache(uid,name(u),str(u,"avatar"));
}
static void roster_state(json_t *v,const char *guild,const char *channel){
 if(!json_is_object(v))return;const char *uid=str(v,"user_id"),*conn=str(v,"connection_id");
 if(!vf_id(uid))return;const char *gid=str(v,"guild_id"),*cid=str(v,"channel_id");
 if(!*gid&&guild)gid=guild;
 if(!json_object_get(v,"channel_id")&&channel)cid=channel;
 if((*gid&&!vf_id(gid))||(*cid&&!vf_id(cid)))return;
 roster_user(json_object_get(v,"member"));
 int direct=json_is_true(json_object_get(v,"p2p"));
 if(!json_object_get(v,"p2p")&&*conn&&*cid)for(unsigned i=0;i<gw_roster.count;i++){const vf_voice_entry *e=&gw_roster.entries[i];if(!strcmp(e->uid,uid)&&!strcmp(e->guild,gid)&&!strcmp(e->channel,cid)&&!strcmp(e->conn,conn)){direct=e->p2p;break;}}
 if(*conn&&strcmp(cid,vl_channel)&&!strcmp(gid,vl_guild))vf_roster_update(&lk_roster,uid,gid,"",conn,0,0,0,0);
 vf_roster_update(&gw_roster,uid,gid,cid,conn,json_is_true(json_object_get(v,"self_stream")),json_is_true(json_object_get(v,"self_video")),json_is_true(json_object_get(v,"self_mute"))||json_is_true(json_object_get(v,"mute"))||json_is_true(json_object_get(v,"suppress")),json_is_true(json_object_get(v,"self_deaf"))||json_is_true(json_object_get(v,"deaf")));
 for(unsigned i=0;i<gw_roster.count;i++){vf_voice_entry *e=&gw_roster.entries[i];if(!strcmp(e->uid,uid)&&!strcmp(e->conn,conn)&&!strcmp(e->guild,gid)){e->p2p=direct;break;}}
}
static void roster_guild(json_t *g){
 const char *gid=str(g,"id");if(!vf_id(gid))return;
 vf_roster_remove_scope(&gw_roster,gid,NULL);size_t i;json_t *v;
 json_array_foreach(json_object_get(g,"members"),i,v)roster_user(v);
 json_array_foreach(json_object_get(g,"voice_states"),i,v)roster_state(v,gid,NULL);
}
static void roster_event(const char *event,json_t *d){
 size_t i;json_t *v;const char *cid=str(d,"channel_id"),*gid=str(d,"guild_id");
 if(!strcmp(event,"READY")){vf_roster_clear(&gw_roster);json_array_foreach(json_object_get(d,"guilds"),i,v)roster_guild(v);}
 else if(!strcmp(event,"GUILD_CREATE")||!strcmp(event,"GUILD_SYNC"))roster_guild(d);
 else if(!strcmp(event,"GUILD_DELETE")){const char *id=str(d,"id");if(vf_id(id))vf_roster_remove_scope(&gw_roster,id,NULL);}
 else if(!strcmp(event,"PASSIVE_UPDATES")){if(vf_id(gid))json_array_foreach(json_object_get(d,"voice_states"),i,v)roster_state(v,gid,NULL);}
 else if(!strcmp(event,"VOICE_STATE_UPDATE"))roster_state(d,NULL,NULL);
 else if((!strcmp(event,"CALL_CREATE")||!strcmp(event,"CALL_UPDATE"))&&vf_id(cid)&&json_is_array(json_object_get(d,"voice_states"))){json_t *states=json_object_get(d,"voice_states");json_array_foreach(states,i,v)roster_state(v,"",cid);
  for(unsigned k=0;k<gw_roster.count;){vf_voice_entry *e=&gw_roster.entries[k];if(*e->guild||strcmp(e->channel,cid)){k++;continue;}int present=0;size_t z;json_t *entry;json_array_foreach(states,z,entry){if(!strcmp(e->uid,str(entry,"user_id"))&&!strcmp(e->conn,str(entry,"connection_id"))){present=1;break;}}if(present)k++;else gw_roster.entries[k]=gw_roster.entries[--gw_roster.count];}}
 else if(!strcmp(event,"CALL_DELETE")&&vf_id(cid))vf_roster_remove_scope(&gw_roster,"",cid);
 else if(!strcmp(event,"CHANNEL_DELETE")){const char *id=str(d,"id");if(vf_id(id))vf_roster_remove_scope(&gw_roster,NULL,id);}
}
int voice_peer_volume(const char *id){return vf_native_peer_volume(id);}
static int vl_ring(const char *cid,int stop,int self_only){
 if(!vf_id(cid))return -1;char path[128],me[24]="";snprintf(path,sizeof path,"/v1/channels/%s/call/%s",cid,stop?"stop-ringing":"ring");
 if(self_only){store_lock();cp(me,sizeof me,store_me_id());store_unlock();if(!vf_id(me))return -1;}
 return owned_body("POST",path,self_only?json_pack("{s:[s]}","recipients",me):json_object());
}
int discord_ring_call(const char *cid,const char *t,const char *c){return vl_ring(cid,0,0);}
typedef struct {int epoch;char url[4096],ca[256];json_t *ice;} vl_probe_job;
/* The authenticated roster is authoritative. One distinct remote connection only. */
static int vl_mesh_member(char peer[129],char uid[24]){
 unsigned count=0;for(unsigned i=0;i<gw_roster.count;i++){vf_voice_entry *e=&gw_roster.entries[i];
  if(strcmp(e->channel,vl_channel)||*e->guild||!strcmp(e->conn,vl_conn))continue;
  if(!e->p2p||!vf_mesh_conn_ok(e->conn)||!vf_id(e->uid)||!strcmp(e->uid,vl_me)||++count>1)return -1;
  cp(peer,129,e->conn);cp(uid,24,e->uid);
 }return (int)count;
}
static int vl_mesh_alive(void *arg){
 vl_probe_job *j=arg;char peer[129]="",uid[24]="";vl_lock();
 int count=vl_mesh_member(peer,uid);
 int reason=vl_epoch!=j->epoch?1:!vl_p2p||!vl_mesh_granted?2:vl_state!=VL_PROBE&&vl_state!=VL_SIGNAL_OK?3:count!=1?4:strcmp(peer,vl_mesh_peer)||strcmp(uid,vl_mesh_uid)?5:0;
 if(reason)console_logf("[p2p] session ended reason=%d state=%d roster=%d",reason,vl_state,count);
 vl_unlock();return !reason;
}
static int vl_mesh_send(void *arg,json_t *data){
 vl_probe_job *j=arg;if(!vf_mesh_signal_ok(data))return 0;vl_lock();
 char peer[129]="",uid[24]="";int ok=vl_epoch==j->epoch&&vl_mesh_granted&&vl_mesh_peer[0]&&vl_mesh_no<VF_MESH_QUEUE&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)&&vl_mesh_member(peer,uid)==1&&!strcmp(peer,vl_mesh_peer)&&!strcmp(uid,vl_mesh_uid);
 if(ok){json_t *out=json_pack("{s:i,s:{s:n,s:s,s:s,s:O}}","op",13,"d","guild_id","channel_id",vl_channel,"to",vl_mesh_peer,"data",data);if(out)vl_mesh_out[vl_mesh_no++]=out;else ok=0;}
 vl_unlock();return ok;
}
static json_t *vl_mesh_recv(void *arg){
 vl_probe_job *j=arg;vl_lock();json_t *v=NULL;
 char peer[129]="",uid[24]="";
 if(vl_epoch==j->epoch&&vl_mesh_granted&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)&&vl_mesh_ni&&vl_mesh_member(peer,uid)==1&&!strcmp(peer,vl_mesh_peer)&&!strcmp(uid,vl_mesh_uid)){v=vl_mesh_in[0];memmove(vl_mesh_in,vl_mesh_in+1,(--vl_mesh_ni)*sizeof *vl_mesh_in);}
 vl_unlock();return v;
}
static void vl_mesh_signal(json_t *d){
 const char *peer=str(d,"from"),*uid=str(d,"user_id");
 if(!vl_mesh_granted||!vl_p2p||strcmp(str(d,"channel_id"),vl_channel)||*str(d,"guild_id")||!vf_mesh_conn_ok(peer)){console_logf("[p2p] signal ignored reason=%d",1);return;}
 char p[129]="",u[24]="";if(vl_mesh_member(p,u)!=1||strcmp(peer,p)||strcmp(uid,u)){console_logf("[p2p] signal ignored reason=%d",2);return;}
 if(vl_mesh_peer[0]&&strcmp(peer,vl_mesh_peer))return;
 json_t *data=json_object_get(d,"data");if(!vf_mesh_signal_ok(data)){console_logf("[p2p] signal ignored reason=%d",3);return;}
 if(vl_mesh_ni>=VF_MESH_QUEUE){vl_state=VL_FAILED;vl_deadline=gw_now()+1000;return;}
 vl_mesh_in[vl_mesh_ni++]=json_incref(data);
}
static int vl_native_alive(void *arg){
 vl_probe_job *job=arg;vl_lock();int ok=vl_epoch==job->epoch&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK);vl_unlock();return ok;
}
static void vl_native_ready(void *arg){
 vl_probe_job *job=arg;vl_lock();
 if(vl_epoch==job->epoch&&vl_state==VL_PROBE){vl_state=VL_SIGNAL_OK;vl_clock=gw_now();vl_deadline=~0ull;vl_flags_dirty=1;sounds_play(SOUND_JOIN);}
 vl_unlock();
}
static void vl_native_participant(void *arg,const char *uid,const char *conn,int active,int muted){
 vl_probe_job *job=arg;vl_lock();
 if(vl_epoch==job->epoch&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)&&vf_id(uid)){
  vf_roster_update(&lk_roster,uid,vl_guild,active?vl_channel:"",conn,0,0,muted,0);
  /* LiveKit disconnect events are transport-specific, not authoritative Gateway membership. */
  vl_observe_remote();
  console_logf("[voice] roster gateway=%u livekit=%u",gw_roster.count,lk_roster.count);
 }
 vl_unlock();
}
static void *vl_mesh_worker(void *arg){
 vl_probe_job *j=arg;char self[129]="",peer[129]="",uid[24]="";int result=-3;
 unsigned long long limit=gw_now()+65000;unsigned rejoin_used=0;char expected_uid[24]="";
 while(gw_now()<limit){
  vl_lock();int alive=vl_epoch==j->epoch&&vl_p2p&&vl_mesh_granted&&vl_state==VL_PROBE;
  int count=alive?vl_mesh_member(peer,uid):-1;
  if(count==1&&*expected_uid&&strcmp(expected_uid,uid))count=-1;
  if(count==1){cp(self,129,vl_conn);cp(vl_mesh_peer,129,peer);cp(vl_mesh_uid,24,uid);}
  vl_unlock();if(!alive)break; /* peer may still be accepting explicit consent */
  if(count<0){sceKernelDelayThread(100000);continue;}
  if(count==1){console_logf("[p2p] peer consent confirmed");vf_mesh_io io={.opaque=j,.alive=vl_mesh_alive,.ready=vl_native_ready,.send=vl_mesh_send,.recv=vl_mesh_recv};unsigned long long started=gw_now();result=vf_native_mesh_run(&io,self,peer,uid,j->ice);
   /* If the authenticated remote connection disappears, stop all media
      first, but retain our own grant briefly to allow that same peer back.
      Explicit leave, revoked grant, changed epoch or call deletion win. */
   vl_lock();char np[129]="",nu[24]="";int nr=vl_mesh_member(np,nu);
   if(gw_now()-started>=30000)rejoin_used=0;
   int wait=vf_mesh_rejoin_budget(rejoin_used,gw_now()-started)&&(result==0||result==-8||result==-4||result==-6)&&vl_epoch==j->epoch&&vl_p2p&&vl_mesh_granted&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)&&(nr==0||(nr==1&&!strcmp(uid,nu)&&strcmp(peer,np)));
   if(wait){rejoin_used++;cp(expected_uid,24,uid);
    for(unsigned i=0;i<vl_mesh_ni;i++)json_decref(vl_mesh_in[i]);for(unsigned i=0;i<vl_mesh_no;i++)json_decref(vl_mesh_out[i]);
    vl_mesh_ni=vl_mesh_no=0;vl_mesh_peer[0]=vl_mesh_uid[0]=0;vl_state=VL_PROBE;vl_clock=0;limit=gw_now()+30000;vl_deadline=limit+45000;result=-3;
    console_logf("[p2p] waiting for same peer rejoin");console_logf("[p2p] rejoin attempt=%u",rejoin_used);}
   vl_unlock();if(wait)continue;break;}
  sceKernelDelayThread(50000);
 }
 vl_lock();vl_probe_busy=0;
 if(result==-9)vf_switch_cleanup_failed(&vl_switch);
 if(vl_epoch==j->epoch&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)){
  /* Only retry an already consented, established direct call, with the same
   * authenticated peer still in its roster. Never ring or fall back silently. */
  char current_peer[129]="",current_uid[24]="";
  int retry=vf_mesh_retryable_transport(result)&&(vl_state==VL_SIGNAL_OK||vl_state==VL_PROBE)&&vl_mesh_granted&&vl_retry_count<2&&!vl_switch.pending&&!vl_switch.blocked&&vl_mesh_member(current_peer,current_uid)==1&&!strcmp(peer,current_peer)&&!strcmp(uid,current_uid);
  if(retry){vf_call_target target={0};cp(target.channel,24,vl_channel);cp(target.guild,24,vl_guild);cp(target.me,24,vl_me);target.p2p=1;target.outgoing=0;
   retry=vf_switch_queue(&vl_switch,&target);
   if(retry){vl_retry_at=gw_now()+(2000ull<<vl_retry_count++);vl_state=VL_LEAVING;vl_pending=2;vl_deadline=gw_now()+10000;console_logf("[voice] reconnect queued attempt=%u",vl_retry_count);}
  }
  if(!retry){vl_error=result==0?7:vl_state==VL_SIGNAL_OK?8:3;vl_state=VL_FAILED;vl_deadline=gw_now()+5000;}
 }
 vl_unlock();console_logf("[p2p] worker result=%d",result);if(j->ice)json_decref(j->ice);vf_clear(j,sizeof *j);free(j);return NULL;
}
static void *vl_probe_worker(void *arg){
 vl_probe_job *job=arg;
 int result=-1;ws_client *w=ws_open(job->url,job->ca,NULL,"VitaFlux/0.1");
 vf_clear(job->url,sizeof job->url);
 if(w){result=vf_native_voice_run(w,vl_native_alive,vl_native_ready,vl_native_participant,job);ws_close(w);}
 console_logf("[voice] livekit signal result=%d",result);
 vl_lock();vl_probe_busy=0;
 if(result==-9){vf_switch_cleanup_failed(&vl_switch);console_logf("[voice] switch blocked by cleanup");}
 if(vl_epoch==job->epoch&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)){
  if((result==-3||result==-4||result==-5||result==-7||result==-8||result==-10)&&!vl_switch.pending&&!vl_switch.blocked&&vl_retry_count<3){
   vf_call_target target={0};cp(target.channel,24,vl_channel);cp(target.guild,24,vl_guild);cp(target.me,24,vl_me);target.outgoing=0;
   if(vf_switch_queue(&vl_switch,&target)){vl_retry_at=gw_now()+(2000ull<<vl_retry_count++);vl_state=VL_LEAVING;vl_pending=2;vl_deadline=gw_now()+10000;console_logf("[voice] reconnect queued attempt=%u",vl_retry_count);}
  }else{vl_state=VL_FAILED;vl_deadline=gw_now()+5000;}
 }
 vl_unlock();vf_clear(job,sizeof *job);free(job);return NULL;
}
static void vf_voice_event(const char *event,json_t *d){
 /* Called under store lock; never perform network I/O here. */
 if(gw_commands<0)return;
 const char *cid=str(d,"channel_id"),*uid=str(d,"user_id"),*me=store_me_id();
 vl_lock();
 roster_event(event,d);vl_observe_remote();
 if(!strcmp(event,"READY"))memset(vf_call_history,0,sizeof vf_call_history);
 if((!strcmp(event,"CALL_CREATE")||!strcmp(event,"CALL_UPDATE"))&&vf_id(cid)&&!*str(d,"guild_id"))vf_call_history_update(cid,str(d,"message_id"),1);
 if(!strcmp(event,"CALL_DELETE")&&vf_id(cid))vf_call_history_update(cid,NULL,0);
 if(!strcmp(event,"VOICE_SIGNAL")){vl_mesh_signal(d);vl_unlock();return;}
 if(!strcmp(event,"VOICE_SERVER_UPDATE")&&vl_mesh_granted&&!strcmp(cid,vl_channel)&&!strcmp(str(d,"connection_id"),vl_conn)&&!json_is_true(json_object_get(d,"p2p"))){console_logf("[p2p] server revoked direct grant");vl_error=3;vl_state=VL_FAILED;vl_deadline=gw_now()+1000;vl_unlock();return;}
 if(!strcmp(event,"CALL_CREATE")||!strcmp(event,"CALL_UPDATE")){
  if(vf_id(cid)&&!*str(d,"guild_id")){
   int has_list=json_is_array(json_object_get(d,"ringing")),active=vl_state!=VL_IDLE&&!strcmp(cid,vl_channel)&&!*vl_guild;
   int ring=0;size_t i;json_t *v;json_array_foreach(json_object_get(d,"ringing"),i,v)if(json_is_string(v)&&!strcmp(json_string_value(v),me))ring=1;
   if(json_is_array(json_object_get(d,"voice_states"))&&!strcmp(cid,vl_rejoin_cid)&&!vl_remote_present(cid,me))vl_rejoin_cid[0]=0;
   if(has_list&&ring&&active){cp(vl_ignored,24,cid);if(!strcmp(vl_incoming,cid))vl_incoming[0]=0;}
   else if(vf_call_ring_event(0,has_list,ring,active,!strcmp(cid,vl_ignored))){if(strcmp(cid,vl_incoming)){cp(vl_incoming,24,cid);vl_incoming_until=gw_now()+30000;console_logf("[voice] incoming ring");}}
   else if(has_list&&!ring){if(!strcmp(vl_incoming,cid))vl_incoming[0]=0;if(!strcmp(vl_ignored,cid))vl_ignored[0]=0;}
   /* Explicit empty recipient list ends the outgoing ringing phase, even if nobody answered. */
   json_t *ringing=json_object_get(d,"ringing");
   if(vl_outgoing&&vl_ring_sent&&!strcmp(cid,vl_channel)&&json_is_array(ringing)&&json_array_size(ringing)==0)vl_ring_answered=1;
   
  }
 }else if(!strcmp(event,"CALL_DELETE")&&!*str(d,"guild_id")){
  if(!strcmp(vl_rejoin_cid,cid))vl_rejoin_cid[0]=0;
  if(!strcmp(vl_consent_cid,cid))vl_consent_cid[0]=0;
  if(!strcmp(vl_ignored,cid))vl_ignored[0]=0;
  if(!strcmp(vl_incoming,cid))vl_incoming[0]=0;
  if(vl_state!=VL_IDLE&&!*vl_guild&&!strcmp(cid,vl_channel)){if(vl_p2p)console_logf("[p2p] gateway call deleted");vl_pending=2;vl_state=VL_LEAVING;}
 }else if(!strcmp(event,"VOICE_STATE_UPDATE")){
  const char *conn=str(d,"connection_id");
  if(vl_state!=VL_IDLE&&vf_id(uid)&&!strcmp(str(d,"guild_id"),vl_guild)){
   if(!strcmp(cid,vl_channel)){
    if(!strcmp(uid,vl_me)&&*vl_conn&&!strcmp(conn,vl_conn))console_logf("[voice] membership confirmed");
   }else if(!strcmp(uid,vl_me)&&*vl_conn&&!strcmp(conn,vl_conn)){if(vl_p2p)console_logf("[p2p] gateway removed own membership");vl_reset();}
   
  }
 }else if(!strcmp(event,"VOICE_SERVER_UPDATE")&&vl_state==VL_JOINING&&!strcmp(cid,vl_channel)&&!strcmp(str(d,"guild_id"),vl_guild)){
  const char *conn=str(d,"connection_id"),*endpoint=str(d,"endpoint"),*token=str(d,"token");
  if(*conn&&strlen(conn)<sizeof vl_conn)cp(vl_conn,sizeof vl_conn,conn);
  console_logf("[voice] grant p2p=%d encrypted=%d",json_is_true(json_object_get(d,"p2p")),*str(d,"e2ee_key")!=0);
  /* Current wire schema: only the explicit LiveKit grant may enter this backend.
     Future QUIC/DAVE grants must go to a separate adapter and never be downgraded. */
  int has_key=json_object_get(d,"e2ee_key")&&!json_is_null(json_object_get(d,"e2ee_key"))&&(!json_is_string(json_object_get(d,"e2ee_key"))||*str(d,"e2ee_key"));
  int granted=json_is_true(json_object_get(d,"p2p"));console_logf("[p2p] grant requested=%d granted=%d ice=%d",vl_p2p,granted,json_is_array(json_object_get(d,"ice_servers")));
  if(vl_p2p){
   /* Never automatically fall back to server voice or expose IP without
      an explicit per-call choice. */
   if(!granted||has_key||*vl_guild||!vf_mesh_conn_ok(vl_conn)||vl_probe_busy||!json_is_array(json_object_get(d,"ice_servers"))){console_logf("[p2p] grant rejected reason=%d",has_key?4:!granted?3:5);vl_error=has_key?4:3;vl_state=VL_FAILED;vl_deadline=gw_now()+5000;vl_unlock();return;}
   vl_probe_job *j=calloc(1,sizeof *j);if(j){
    j->epoch=vl_epoch;j->ice=json_incref(json_object_get(d,"ice_servers"));vl_mesh_granted=1;vl_state=VL_PROBE;vl_deadline=gw_now()+115000;vl_probe_busy=1;
    pthread_t t;pthread_attr_t a;int rc=vf_rtc_pthread_ready()?pthread_attr_init(&a):-1;
    if(!rc){rc=pthread_attr_setstacksize(&a,512*1024);if(!rc)rc=pthread_attr_setdetachstate(&a,PTHREAD_CREATE_DETACHED);if(!rc)rc=pthread_create(&t,&a,vl_mesh_worker,j);pthread_attr_destroy(&a);}
    if(!rc){vl_unlock();return;}
    vl_probe_busy=0;json_decref(j->ice);free(j);
   }
   vl_error=3;vl_state=VL_FAILED;vl_deadline=gw_now()+5000;vl_unlock();return;
  }
  int admit=vf_voice_admit(VF_VOICE_LIVEKIT,granted,has_key);
  if(!*vl_conn||admit||vl_probe_busy){vl_error=admit?admit:5;vl_state=VL_FAILED;vl_deadline=gw_now()+5000;}
  else{
   vl_probe_job *j=calloc(1,sizeof *j);
   if(j&&vf_lk_url(endpoint,token,j->url,sizeof j->url)){
    j->epoch=vl_epoch;cp(j->ca,sizeof j->ca,gw_ca);
    vl_state=VL_PROBE;vl_deadline=gw_now()+85000;vl_probe_busy=1;
    pthread_t t;pthread_attr_t a;int rc=vf_rtc_pthread_ready()?pthread_attr_init(&a):-1;
    if(!rc){rc=pthread_attr_setstacksize(&a,512*1024);if(!rc)rc=pthread_attr_setdetachstate(&a,PTHREAD_CREATE_DETACHED);if(!rc)rc=pthread_create(&t,&a,vl_probe_worker,j);pthread_attr_destroy(&a);}
    console_logf("[rtc] signaling thread rc=%d",rc);
    if(!rc){vl_unlock();return;}
    vl_probe_busy=0;
   }
   if(j){vf_clear(j,sizeof *j);free(j);}vl_state=VL_FAILED;vl_deadline=gw_now()+5000;console_logf("[voice] grant endpoint rejected or worker failed");
  }
 }
 vl_unlock();
}
static int vf_voice_drain(ws_client *w){
 char cid[24],gid[24],conn[129],decline[24],watch[192]="",watch_uid[24]="";int cmd,ring,epoch,p2p,flags=0,m=1,d=1,v=0;
 vf_video_stream_audio_user(watch_uid);
 vl_lock();
 vf_call_target next={0};
 if(vf_switch_take(&vl_switch,vl_state==VL_IDLE,!vl_is_ready()||vl_probe_busy||gw_now()<vl_retry_at||gw_now()<vl_leave_guard,&next)){vl_begin(&next);console_logf("[voice] switch starting outgoing=%d",next.outgoing);}
 if(vl_state!=VL_IDLE&&gw_now()>=vl_deadline){if(vl_state==VL_JOINING||vl_state==VL_PROBE)console_logf("[voice] lab timeout");vl_pending=2;vl_state=VL_LEAVING;}
 if(vl_state==VL_SIGNAL_OK&&vf_native_voice_ready()){m=vf_native_voice_muted();d=vf_native_voice_deafened();v=vf_video_camera_active();if(*watch_uid){unsigned matches=0;for(unsigned i=0;i<gw_roster.count;i++){const vf_voice_entry *e=&gw_roster.entries[i];if(!strcmp(e->uid,watch_uid)&&!strcmp(e->channel,vl_channel)&&!strcmp(e->guild,vl_guild)&&e->streaming&&vf_preview_conn(e->conn)){snprintf(watch,sizeof watch,"%s:%s:%s",*vl_guild?vl_guild:"dm",vl_channel,e->conn);matches++;}}if(matches!=1)watch[0]=0;}
 flags=vl_flags_dirty||m!=vl_last_mute||d!=vl_last_deaf||v!=vl_last_video||strcmp(watch,vl_last_watch);cp(vl_last_watch,sizeof vl_last_watch,watch);vl_flags_dirty=0;vl_last_mute=m;vl_last_deaf=d;vl_last_video=v;}
 cmd=vl_pending;vl_pending=0;epoch=vl_epoch;ring=vl_outgoing;p2p=vl_p2p;cp(cid,sizeof cid,vl_channel);cp(gid,sizeof gid,vl_guild);cp(conn,sizeof conn,vl_conn);cp(decline,sizeof decline,vl_decline);vl_decline[0]=0;vl_unlock();
 if(*decline){int rc=vl_ring(decline,1,1);console_logf("[voice] decline HTTP=%d",rc);}
 if(cmd==1){
  if(ring&&!*gid){int rc=vl_ring(cid,0,0);console_logf("[voice] ring HTTP=%d",rc);vl_lock();if(vl_epoch==epoch){vl_ring_sent=rc>=200&&rc<300;if(!vl_ring_sent&&vl_state!=VL_LEAVING){vl_state=VL_FAILED;vl_deadline=gw_now()+5000;}}int valid=vl_epoch==epoch&&vl_state==VL_QUEUED;vl_unlock();if(!valid)return 0;}
  vl_lock();if(vl_epoch!=epoch||vl_state!=VL_QUEUED){vl_unlock();return 0;}vl_state=VL_JOINING;vl_deadline=gw_now()+25000;vl_unlock();
  json_t *d=json_pack("{s:o,s:s,s:b,s:b,s:b,s:b,s:b}","guild_id",*gid?json_string(gid):json_null(),"channel_id",cid,"self_mute",1,"self_deaf",0,"self_video",0,"self_stream",0,"p2p",p2p);
  console_logf("[p2p] join requested=%d",p2p);console_logf("[voice] join command");return ws_json(w,json_pack("{s:i,s:o}","op",4,"d",d));
 }
 if(flags&&!cmd&&*conn){json_t *f=json_pack("{s:o,s:s,s:s,s:b,s:b,s:b,s:b,s:b}","guild_id",*gid?json_string(gid):json_null(),"channel_id",cid,"connection_id",conn,"self_mute",m,"self_deaf",d,"self_video",v,"self_stream",0,"p2p",p2p);if(!f)return -1;json_t *keys=json_array();if(!keys){json_decref(f);return -1;}if(*watch)json_array_append_new(keys,json_string(watch));json_object_set_new(f,"viewer_stream_keys",keys);
 if(ws_json(w,json_pack("{s:i,s:o}","op",4,"d",f))<0)return -1;console_logf("[voice] flags mute=%d deaf=%d",m,d);console_logf("[video] gateway viewer intent=%d",!!*watch);}
 if(!cmd&&p2p){for(unsigned i=0;i<VF_MESH_QUEUE;i++){
  vl_lock();json_t *out=NULL;
  char peer[129]="",uid[24]="";
  if(vl_epoch==epoch&&vl_mesh_granted&&(vl_state==VL_PROBE||vl_state==VL_SIGNAL_OK)&&vl_mesh_no&&vl_mesh_member(peer,uid)==1&&!strcmp(peer,vl_mesh_peer)&&!strcmp(uid,vl_mesh_uid)){out=vl_mesh_out[0];memmove(vl_mesh_out,vl_mesh_out+1,(--vl_mesh_no)*sizeof *vl_mesh_out);}
  vl_unlock();if(!out)break;int sent=ws_json(w,out);console_logf("[p2p] gateway signal send rc=%d",sent);if(sent<0)return -1;
 }}
 if(cmd==2){
  vf_native_voice_mute(1);vf_native_voice_deafen(1);
  /* Without a grant, only disconnect this gateway session's pending voice membership. */
  json_t *d=json_pack("{s:o,s:n,s:b,s:b}","guild_id",*conn&&*gid?json_string(gid):json_null(),"channel_id","self_mute",1,"self_deaf",1);
  if(d&&*conn)json_object_set_new(d,"connection_id",json_string(conn));
  int rc=ws_json(w,json_pack("{s:i,s:o}","op",4,"d",d));console_logf("[voice] leave command rc=%d",rc);
  vl_lock();int stop=!*gid&&vl_ring_sent&&!vl_ring_answered&&vl_epoch==epoch;if(vl_epoch==epoch){if(rc<0)vf_switch_cancel(&vl_switch);vl_leave_guard=gw_now()+750;vl_reset();}vl_unlock();
  if(stop){int h=vl_ring(cid,1,0);if(h==404)console_logf("[voice] ring already ended");else console_logf("[voice] stop ring HTTP=%d",h);}return rc;
 }
 return 0;
}
static void vf_voice_disconnect(void){vf_native_voice_mute(1);vf_native_voice_deafen(1);console_logf("[voice] gateway reset");if(gw_commands<0)return;vl_lock();
 if(__atomic_load_n(&gw_auth_bad,__ATOMIC_ACQUIRE)||!__atomic_load_n(&gw_run,__ATOMIC_ACQUIRE)){vf_switch_cancel(&vl_switch);vl_retry_count=0;vl_retry_at=0;}
 else if(vl_state==VL_SIGNAL_OK&&!vl_p2p&&!vl_switch.pending&&!vl_switch.blocked&&vl_retry_count<3){
  vf_call_target target={0};cp(target.channel,24,vl_channel);cp(target.guild,24,vl_guild);cp(target.me,24,vl_me);
  if(vf_switch_queue(&vl_switch,&target)){vl_retry_at=gw_now()+(2000ull<<vl_retry_count++);console_logf("[voice] reconnect queued attempt=%u",vl_retry_count);}
 }else if(!vl_retry_count)vf_switch_cancel(&vl_switch);
 vl_reset();vf_roster_clear(&gw_roster);memset(vf_call_history,0,sizeof vf_call_history);vl_incoming[0]=vl_decline[0]=vl_ignored[0]=vl_consent_cid[0]=vl_rejoin_cid[0]=0;vl_unlock();}

static void vf_voice_error(json_t *d){
 const char *code=str(d,"code");int e=6;
 if(!strcmp(code,"VOICE_PERMISSION_DENIED"))e=1;
 else if(!strcmp(code,"VOICE_CHANNEL_FULL")||!strcmp(code,"VOICE_CONNECTION_LIMIT_REACHED"))e=2;
 else if(!strcmp(code,"VOICE_P2P_CONSENT_REQUIRED")||!strcmp(code,"VOICE_P2P_UNAVAILABLE"))e=3;
 else if(!strcmp(code,"VOICE_E2EE_REQUIRED"))e=4;
 else if(!strcmp(code,"VOICE_TOKEN_FAILED"))e=5;
 int consent=!strcmp(code,"VOICE_P2P_CONSENT_REQUIRED"),unavailable=!strcmp(code,"VOICE_P2P_UNAVAILABLE");
 console_logf("[voice] gateway refusal class=%d",e);
 if(e==3)console_logf("[p2p] refusal consent=%d unavailable=%d",consent,unavailable);
 vl_lock();if(vl_state==VL_JOINING){
  vl_error=consent?9:e;vl_state=VL_FAILED;vl_deadline=gw_now()+8000;
  /* Restore the incoming choice after leaving the refused normal join.
   * User must still confirm the direct IP disclosure prompt. */
  if(consent&&!vl_p2p&&!vl_outgoing&&!*vl_guild&&vf_id(vl_channel)){
   cp(vl_consent_cid,24,vl_channel);vl_consent_until=gw_now()+45000;
    if(!strcmp(vl_incoming,vl_channel))vl_incoming[0]=0;
    cp(vl_ignored,24,vl_channel);
   vl_deadline=gw_now()+1000;console_logf("[p2p] incoming consent choice restored");
  }
 }vl_unlock();
}

typedef struct {SceUID fd;int index,count;discord_download_progress progress;} attachment_sink;
static int attachment_write(void *ctx,const unsigned char *p,int n){
    attachment_sink *s=ctx;
    while(n){int r=sceIoWrite(s->fd,p,n);if(r<=0)return 0;p+=r;n-=r;}return 1;
}
static int attachment_progress(void *ctx,int received,int total){
    attachment_sink *s=ctx;return s->progress(s->index,s->count,received,total);
}
static int ensure_download_dir(const char *path){
    sceIoMkdir(path,0777);SceIoStat st={0};
    return sceIoGetstat(path,&st)>=0&&SCE_S_ISDIR(st.st_mode);
}

static json_t *attachment_message(const char *cid,const char *mid,const char *token,const char *ca){
 (void)ca;if(!vf_id(cid)||!vf_id(mid)||!token||strcmp(token,session.token))return NULL;
 char path[160];int rc;snprintf(path,sizeof path,"/v1/channels/%s/messages/%s",cid,mid);
 json_t *root=call("GET",path,NULL,&rc);console_logf("[attachment] metadata HTTP=%ld",(long)rc);
 if(rc==200&&root&&!strcmp(str(root,"id"),mid))return root;
 if(root)json_decref(root);
 if(rc!=403&&rc!=404&&rc!=405)return NULL;
 snprintf(path,sizeof path,"/v1/channels/%s/messages?limit=25&around=%s",cid,mid);
 json_t *list=call("GET",path,NULL,&rc),*entry,*match=NULL;size_t i;
 console_logf("[attachment] history lookup HTTP=%ld",(long)rc);
 if(rc==200)json_array_foreach(list,i,entry)if(!strcmp(str(entry,"id"),mid)){match=json_incref(entry);break;}
 if(list)json_decref(list);return match;
}
static json_t *attachment_find(json_t *root,const char *aid){
    json_t *atts=json_object_get(root,"attachments"),*a;size_t i;
    json_array_foreach(atts,i,a){const char *id=json_string_value(json_object_get(a,"id"));if(id&&!strcmp(id,aid))return a;}
    return NULL;
}
int discord_refresh_attachment(const char *cid,const char *mid,const char *aid,const char *token,const char *ca,message_attachment *out){
    if(!out||!vf_id(aid))return 0;
    json_t *root=attachment_message(cid,mid,token,ca);
    if(!root)return 0;
    json_t *a=attachment_find(root,aid);
    if(a)vf_parse_attachment(a,out);
    json_decref(root);
    return a&&out->id[0]&&out->original[0];
}

static int save_attachment(const char *url,const char *name,int size,const char *ca,attachment_sink *s,long *status){
    if(status)*status=0;
    if(!download_url_ok(url)||size<0||size>TPC_DOWNLOAD_LIMIT)return 0;
    char safe[144],dest[256],tmp[256];download_safe_name(name,safe,sizeof safe);
    unsigned long long tick=(unsigned long long)sceKernelGetSystemTimeWide();
    SceIoStat st={0};
    int found=0;
    for(unsigned i=0;i<1000;i++){
        if(!i)snprintf(dest,sizeof dest,TPC_DOWNLOAD_DIR "/%s",safe);
        else snprintf(dest,sizeof dest,TPC_DOWNLOAD_DIR "/%03u_%s",i,safe);
        if(sceIoGetstat(dest,&st)<0){found=1;break;}
    }
    if(!found)return 0;
    snprintf(tmp,sizeof tmp,TPC_DOWNLOAD_DIR "/.vf-%016llx-%d.part",tick,s->index);
    s->fd=sceIoOpen(tmp,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);
    if(s->fd<0)return 0;
    long http=0;
    /* Dedicated TLS connection, no Discord authorization on CDN requests.
     * The UI pauses image traffic but voice/gateway workers keep running. */
    int rc=https_get_attachment(url,ca,size,attachment_write,attachment_progress,s,&http);
    if(status)*status=http;
    int sync=rc==0?sceIoSyncByFd(s->fd,0):-1;
    int cl=sceIoClose(s->fd);s->fd=-1;
    if(rc==0&&sync>=0&&cl>=0&&sceIoGetstat(tmp,&st)>=0&&st.st_size==size&&
       sceIoGetstat(dest,&st)<0&&sceIoRename(tmp,dest)>=0){
        console_logf("[download] saved bytes=%d",size);return 1;
    }
    sceIoRemove(tmp);console_logf("[download] failed rc=%d http=%ld sync=%d",rc,http,sync);return 0;
}

static int download_selected(const char *cid,const char *mid,const char *aid,const char *token,const char *ca,discord_download_progress progress,int *failed){
    if(failed)*failed=0;
    if(!progress||!vf_id(cid)||!vf_id(mid)||(aid&&*aid&&!vf_id(aid)))return -1;
    if(!ensure_download_dir("ux0:Downloads")||!ensure_download_dir(TPC_DOWNLOAD_DIR))return -2;
    json_t *root=attachment_message(cid,mid,token,ca);if(!root)return -3;
    json_t *atts=json_object_get(root,"attachments"),*entry;size_t i;char ids[TPC_DOWNLOAD_MAX_FILES][24];int n=0;
    json_array_foreach(atts,i,entry){
        const char *id=json_string_value(json_object_get(entry,"id"));
        if(vf_id(id)&&(!aid||!*aid||!strcmp(aid,id))&&n<TPC_DOWNLOAD_MAX_FILES)snprintf(ids[n++],24,"%s",id);
    }
    json_decref(root);
    if(!n)return -4;
    int saved=0,miss=0;
    for(int k=0;k<n;k++){
        if(!progress(k+1,n,0,0)){miss+=n-k;break;}
        int ok=0;
        for(int attempt=0;attempt<2;attempt++){
            root=attachment_message(cid,mid,token,ca);if(!root)break;
            json_t *a=attachment_find(root,ids[k]),*sz=json_object_get(a,"size");
            const char *url=json_string_value(json_object_get(a,"url")),*name=json_string_value(json_object_get(a,"filename"));
            json_int_t size=json_integer_value(sz);long http=0;
            attachment_sink sink={-1,k+1,n,progress};
            if(json_is_integer(sz)&&size>=0&&size<=TPC_DOWNLOAD_LIMIT)ok=save_attachment(url,name,(int)size,ca,&sink,&http);
            json_decref(root);
            if(ok||!(http==403||http==404)||!progress(k+1,n,0,0))break;
            console_logf("[download] signed URL refresh retry HTTP=%ld",http);
        }
        if(ok)saved++;else miss++;
    }
    if(failed)*failed=miss;return saved;
}
int discord_download_attachments(const char *cid,const char *mid,const char *token,const char *ca,discord_download_progress progress,int *failed){
    return download_selected(cid,mid,NULL,token,ca,progress,failed);
}
int discord_download_one(const char *cid,const char *mid,const char *aid,const char *token,const char *ca,discord_download_progress progress,int *failed){
    if(!vf_id(aid))return -1;
    return download_selected(cid,mid,aid,token,ca,progress,failed);
}

/* Account extras. URL path components are encoded and type allowlisted. */
int vf_connection_fetch(vf_connection_row *rows,int cap){
 if(!rows||cap<1||cap>32)return -1;
 int rc;json_t *j=call("GET","/v1/users/@me/connections",NULL,&rc);
 if(rc!=200||!json_is_array(j)){if(j)json_decref(j);return -1;}
 int n=0;size_t i;json_t *v;json_array_foreach(j,i,v){
  if(n>=cap)break;const char *type=str(v,"type"),*id=str(v,"id");
  if((strcmp(type,"domain")&&strcmp(type,"bsky")&&strcmp(type,"oauth"))||!*id||strlen(id)>255)continue;
  vf_connection_row *r=&rows[n++];memset(r,0,sizeof *r);cp(r->id,sizeof r->id,id);cp(r->type,sizeof r->type,type);cp(r->name,sizeof r->name,str(v,"name"));
  r->verified=json_is_true(json_object_get(v,"verified"));r->visibility=(int)json_integer_value(json_object_get(v,"visibility_flags"));
 }
 json_decref(j);return n;
}
int vf_connection_change(const vf_connection_row *row,int op,int visibility){
 if(!row||(strcmp(row->type,"domain")&&strcmp(row->type,"bsky")&&strcmp(row->type,"oauth")))return -1;
 char encoded[770],path[850];if(!vf_query_encode(row->id,encoded,sizeof encoded))return -1;
 snprintf(path,sizeof path,"/v1/users/@me/connections/%s/%s",row->type,encoded);
 if(op==2)return request_status("DELETE",path,NULL);
 if(op==1&&(visibility==0||visibility==1||visibility==2||visibility==6))return owned_body("PATCH",path,json_pack("{s:i}","visibility_flags",visibility));
 return -1;
}
int vf_account_service_get(int service,int request,vf_account_service *out){
 if(!out)return -1;memset(out,0,sizeof *out);int rc;json_t *j=NULL;
 if(service==0){j=call("GET","/v1/users/@me/gifts",NULL,&rc);if(rc==200&&json_is_array(j)){out->available=1;out->total=(int)json_array_size(j);size_t i;json_t *v;json_array_foreach(j,i,v)if(!json_is_string(json_object_get(v,"redeemed_at")))out->unredeemed++;}}
 else if(service==1){
  if(request){j=call("POST","/v1/users/@me/harvest",NULL,&rc);if(j)json_decref(j);if(rc!=200)return rc;}
  j=call("GET","/v1/users/@me/harvest/latest",NULL,&rc);
  if(rc==200){out->available=1;cp(out->status,sizeof out->status,json_is_object(j)?str(j,"status"):"none");if(!out->status[0])cp(out->status,sizeof out->status,"unknown");}
 }else return -1;
 if(j)json_decref(j);return rc;
}

int vf_account_rows(int kind,vf_account_row *rows,int cap){
 if(!rows||cap<1||cap>64||kind<0||kind>2)return -1;
 int rc;json_t *j;
 if(kind==0){json_t *b=json_object();if(!b)return -1;j=call("POST","/v1/users/@me/profile-badges/preview",b,&rc);json_decref(b);}
 else j=call("GET",kind==1?"/v1/auth/sessions":"/v1/oauth2/@me/authorizations",NULL,&rc);
 json_t *list=kind==0?json_object_get(j,"own_badges"):j;
 if(rc!=200||!json_is_array(list)){if(j)json_decref(j);return -1;}
 int n=0;size_t i;json_t *v;json_array_foreach(list,i,v){
  if(n>=cap)break;vf_account_row *r=&rows[n];memset(r,0,sizeof *r);
  if(kind==0){
   const char *k=str(v,"key");if(!*k||strlen(k)>=sizeof r->id||!json_is_boolean(json_object_get(v,"hidden")))continue;
   cp(r->id,sizeof r->id,k);cp(r->name,sizeof r->name,str(v,"label"));if(!r->name[0])cp(r->name,sizeof r->name,k);r->marked=json_is_true(json_object_get(v,"hidden"));
  }else if(kind==1){
   json_t *ci=json_object_get(v,"client_info");const char *os=str(ci,"os"),*browser=str(ci,"browser"),*platform=str(ci,"platform");
   snprintf(r->name,sizeof r->name,"%s%s%s",*os?os:*platform?platform:"Unknown device",*browser?" / ":"",browser);
   cp(r->detail,sizeof r->detail,str(v,"approx_last_used_at"));r->marked=json_is_true(json_object_get(v,"current"));
  }else{
   json_t *app=json_object_get(v,"application");const char *id=str(app,"id");if(!vf_id(id))continue;
   cp(r->id,sizeof r->id,id);cp(r->name,sizeof r->name,str(app,"name"));
   size_t k;json_t *scope;json_array_foreach(json_object_get(v,"scopes"),k,scope){
    const char *value=json_string_value(scope);if(!value)continue;size_t len=strlen(r->detail);if(len+strlen(value)+3>=sizeof r->detail)break;
    snprintf(r->detail+len,sizeof r->detail-len,"%s%s",len?", ":"",value);
   }
  }n++;
 }
 json_decref(j);return n;
}
int vf_account_row_change(int kind,const vf_account_row *row){
 if(!row)return -1;
 if(kind==2){if(!vf_id(row->id))return -1;char path[128];snprintf(path,sizeof path,"/v1/oauth2/@me/authorizations/%s",row->id);return request_status("DELETE",path,NULL);}
 if(kind!=0||!row->id[0])return -1;
 int rc;json_t *j=call("GET","/v1/users/@me",NULL,&rc);if(rc!=200||!json_is_object(j)){if(j)json_decref(j);return -1;}
 json_t *old=json_object_get(j,"hidden_profile_badges");if(!json_is_array(old)||json_array_size(old)>1008){json_decref(j);return -1;}
 json_t *arr=json_array();if(!arr){json_decref(j);return -1;}
 int found=0;size_t i;json_t *v;json_array_foreach(old,i,v){const char *key=json_string_value(v);if(!key){json_decref(arr);json_decref(j);return -1;}if(!strcmp(key,row->id)){found=1;if(row->marked)continue;}if(json_array_append(arr,v)<0){json_decref(arr);json_decref(j);return -1;}}
 if(!row->marked&&!found&&json_array_append_new(arr,json_string(row->id))<0){json_decref(arr);json_decref(j);return -1;}
 json_decref(j);json_t *b=json_object();if(!b){json_decref(arr);return -1;}if(json_object_set_new(b,"hidden_profile_badges",arr)<0){json_decref(b);return -1;}
 return owned_body("PATCH","/v1/users/@me",b);
}

/* Recent mentions endpoint returns actual messages and applies access rules.
 * Scope using the loaded guild channels, not arbitrary message guild metadata. */
int vf_guild_mentions(const char *uid,const char *gid,vf_guild_mention *rows,int *partial){
 if(!vf_id(uid)||!vf_id(gid)||!rows||!partial)return -1;
 int n=0;char before[24]="";*partial=0;
 for(int page=0;page<4;page++){
  store_lock();int valid=!strcmp(uid,store_me_id())&&store_find_guild(gid)!=NULL;store_unlock();if(!valid)return -1;
  char path[180];snprintf(path,sizeof path,"/v1/users/@me/mentions?limit=100&roles=true&everyone=true&guilds=true%s%s",before[0]?"&before=":"",before);
  int rc;json_t *j=call("GET",path,NULL,&rc);if(rc!=200||!json_is_array(j)){if(j)json_decref(j);return -1;}
  size_t len=json_array_size(j);if(!len){json_decref(j);return n;}
  store_lock();if(strcmp(uid,store_me_id())){store_unlock();json_decref(j);return -1;}
  guild *g=store_find_guild(gid);
  size_t i;json_t *m;json_array_foreach(j,i,m){
   const char *cid=str(m,"channel_id"),*id=str(m,"id");if(!vf_id(cid)||!vf_id(id)||!g)continue;
   channel *c=NULL;for(int k=0;k<g->channel_count;k++)if(!strcmp(g->channels[k].id,cid)&&!g->channels[k].hidden){c=&g->channels[k];break;}
   if(!c)continue;
   int dup=0;for(int k=0;k<n;k++)if(!strcmp(rows[k].id,id)){dup=1;break;}if(dup)continue;
   if(n>=VF_MENTION_ROWS){*partial=1;break;}
   vf_guild_mention *r=&rows[n++];memset(r,0,sizeof *r);cp(r->id,sizeof r->id,id);cp(r->cid,sizeof r->cid,cid);cp(r->author,sizeof r->author,name(json_object_get(m,"author")));cp(r->channel,sizeof r->channel,c->name);cp(r->text,sizeof r->text,str(m,"content"));
  }store_unlock();
  const char *last=str(json_array_get(j,len-1),"id");int more=vf_id(last)&&(!before[0]||idcmp(last,before)<0);if(more)cp(before,sizeof before,last);json_decref(j);
  if(n>=VF_MENTION_ROWS){*partial=1;return n;}if(!more)return n;
 }
 *partial=1;return n;
}


/* Social tools use the same authenticated REST adapter. */
int vf_saved_list(const char *before,vf_saved_row *rows,int cap){
 if(!rows||cap<1||cap>25||(before&&*before&&!vf_id(before)))return -1;
 char path[128];snprintf(path,sizeof path,"/v1/users/@me/saved-messages?limit=%d%s%s",cap,before&&*before?"&before=":"",before?before:"");
 int rc,n=0;json_t *j=call("GET",path,NULL,&rc);if(rc!=200||!json_is_array(j)){console_logf("[saved] list HTTP=%d rows=-1",rc);if(j)json_decref(j);return -1;}
 int raw=(int)json_array_size(j);size_t i;json_t *v;json_array_foreach(j,i,v){
  if(n>=cap)break;const char *mid=str(v,"message_id"),*cid=str(v,"channel_id");if(!vf_id(mid)||!vf_id(cid))continue;
  vf_saved_row *r=&rows[n++];memset(r,0,sizeof *r);cp(r->cid,24,cid);cp(r->mid,24,mid);
  json_t *m=json_object_get(v,"message");r->available=!strcmp(str(v,"status"),"available")&&json_is_object(m)&&!strcmp(str(m,"id"),mid)&&!strcmp(str(m,"channel_id"),cid);
  if(r->available){cp(r->author,sizeof r->author,name(json_object_get(m,"author")));cp(r->preview,sizeof r->preview,str(m,"content"));}
 }
 console_logf("[saved] list HTTP=%d rows=%d",rc,n);console_logf("[saved] raw rows=%d",raw);json_decref(j);return n;
}
/* Query once per menu opening; do not infer absence from a short page.
 * Official saved-message pagination uses the message snowflake as before. */
int vf_saved_contains(const char *cid,const char *mid){
 if(!vf_id(cid)||!vf_id(mid))return -1;
 char before[24]="";for(unsigned page=0;page<16;page++){
  char path[128];snprintf(path,sizeof path,"/v1/users/@me/saved-messages?limit=100%s%s",before[0]?"&before=":"",before);
  int rc=0;json_t *j=call("GET",path,NULL,&rc);
  if(rc!=200||!json_is_array(j)||json_array_size(j)>100){if(j)json_decref(j);return -1;}
  if(!json_array_size(j)){json_decref(j);return 0;}
  char oldest[24]="";size_t i;json_t *v;json_array_foreach(j,i,v){
   const char *id=str(v,"message_id"),*ch=str(v,"channel_id");
   if(!vf_id(id)||!vf_id(ch)||(before[0]&&idcmp(id,before)>=0)){json_decref(j);return -1;}
   if(!strcmp(id,mid)){int found=!strcmp(cid,ch);json_decref(j);return found?1:-1;}
   if(!oldest[0]||idcmp(id,oldest)<0)cp(oldest,24,id);
  }
  json_decref(j);if(!oldest[0])return -1;if(idcmp(oldest,mid)<0)return 0;cp(before,24,oldest);
 }
 return -1;
}
int vf_saved_change(const char *cid,const char *mid,int save){
 if(!vf_id(mid)||(save&&!vf_id(cid)))return -1;
 if(save){int rc=owned_body("POST","/v1/users/@me/saved-messages",json_pack("{s:s,s:s}","channel_id",cid,"message_id",mid));console_logf("[saved] change save=1 HTTP=%d",rc);return rc;}
 char path[112];snprintf(path,sizeof path,"/v1/users/@me/saved-messages/%s",mid);return request_status("DELETE",path,NULL);
}
int vf_slowmode_state(const char *cid,int *seconds,int *retry_ms,int *bypass){
 if(!vf_id(cid)||!seconds||!retry_ms||!bypass)return -1;
 char path[112];snprintf(path,sizeof path,"/v1/channels/%s/slowmode",cid);
 int rc=0;json_t *j=call("GET",path,NULL,&rc);
 if(rc!=200||!json_is_object(j)){if(j)json_decref(j);return -1;}
 json_t *a=json_object_get(j,"rate_limit_per_user"),*b=json_object_get(j,"retry_after_ms"),*c=json_object_get(j,"can_bypass");
 json_int_t sec=json_integer_value(a),ms=json_integer_value(b);
 int ok=json_is_integer(a)&&json_is_integer(b)&&json_is_boolean(c)&&sec>=0&&sec<=21600&&ms>=0&&ms<=21600000;
 if(ok){*seconds=(int)sec;*bypass=json_is_true(c);*retry_ms=*bypass?0:(int)ms;}
 json_decref(j);return ok?0:-1;
}
static int vf_report_target(const char *t){return t&&(!strcmp(t,"message")||!strcmp(t,"user")||!strcmp(t,"guild"));}
static int vf_report_locale(const char *l){return l&&(!strcmp(l,"en-US")||!strcmp(l,"pt-BR"));}
json_t *vf_report_flow(const char *target,const char *locale,int *status){
 if(!vf_report_target(target)||!vf_report_locale(locale)){*status=-1;return NULL;}
 char path[128];snprintf(path,sizeof path,"/v1/reports/flows/%s?surface=in_app&locale=%s",target,locale);
 json_t *j=call("GET",path,NULL,status);
 if(*status!=200||!json_is_object(j)||strcmp(str(j,"target_type"),target)||strcmp(str(j,"surface"),"in_app")||!*str(j,"revision_hash")||strlen(str(j,"revision_hash"))>64||!json_is_array(json_object_get(j,"screens"))||json_array_size(json_object_get(j,"screens"))>128){if(j)json_decref(j);return NULL;}return j;
}
int vf_report_submit(const char *target,const char *cid,const char *id,const char *revision,const char *locale,json_t *steps){
 if(!vf_report_target(target)||!vf_report_locale(locale)||!vf_id(id)||!revision||!*revision||strlen(revision)>64||!json_is_array(steps)||!json_array_size(steps)||json_array_size(steps)>16)return -1;
 if(!strcmp(target,"message")&&!vf_id(cid))return -1;
 char path[112];snprintf(path,sizeof path,"/v1/reports/flows/%s/submissions",target);
 json_t *b=json_pack("{s:s,s:s,s:s,s:O}",!strcmp(target,"message")?"message_id":!strcmp(target,"user")?"user_id":"guild_id",id,"revision_hash",revision,"locale",locale,"steps",steps);
 if(!b)return -1;
 if(!strcmp(target,"message"))json_object_set_new(b,"channel_id",json_string(cid));
 else if(!strcmp(target,"user")&&vf_id(cid))json_object_set_new(b,"guild_id",json_string(cid));
 return owned_body("POST",path,b);
}
int vf_p2p_warning_hidden(void){json_t *j=vf_cache_read(VF_CACHE_PREFS,"1");int v=json_is_true(j);if(j)json_decref(j);return v;}
int vf_p2p_warning_set(int hidden){vf_cache_write(VF_CACHE_PREFS,"1",hidden?json_true():json_false());return vf_p2p_warning_hidden()==!!hidden;}
static int vf_typing_busy;
static int vf_typing_worker(SceSize n,void *arg){
 (void)n;char cid[24];memcpy(cid,arg,24);if(vf_id(cid)){char path[100];snprintf(path,sizeof path,"/v1/channels/%s/typing",cid);request_status("POST",path,NULL);}
 __atomic_store_n(&vf_typing_busy,0,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
void vf_typing_send(const char *cid){
 if(!vf_id(cid)||!__atomic_load_n(&gw_ready,__ATOMIC_ACQUIRE)||__atomic_exchange_n(&vf_typing_busy,1,__ATOMIC_ACQ_REL))return;
 char arg[24]={0};cp(arg,24,cid);SceUID t=sceKernelCreateThread("vf_typing",vf_typing_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0||sceKernelStartThread(t,sizeof arg,arg)<0){if(t>=0)sceKernelDeleteThread(t);__atomic_store_n(&vf_typing_busy,0,__ATOMIC_RELEASE);}
}

/* Fluxer synchronized preferences: edit only official field 40 and send the
 * required base SHA-256 to avoid overwriting another client's changes. */
#define VF_PREF_MAX 524288u
static unsigned char *vf_pref_fetch(size_t *size){
 *size=0;int rc;json_t *j=call("GET","/v1/users/@me/settings",NULL,&rc);
 if(rc!=200||!json_is_object(j)){if(j)json_decref(j);return NULL;}
 json_t *v=json_object_get(j,"synced_preferences");const char *enc=json_string_value(v);
 if(!enc&&!json_is_null(v)){json_decref(j);return NULL;}
 size_t len=enc?strlen(enc):0;if(len>((VF_PREF_MAX+2)/3)*4){json_decref(j);return NULL;}
 size_t cap=len?len/4*3+3:1;unsigned char *raw=malloc(cap);if(!raw){json_decref(j);return NULL;}
 if(len&&(mbedtls_base64_decode(raw,cap,size,(const unsigned char *)enc,len)||*size>VF_PREF_MAX)){free(raw);raw=NULL;}
 json_decref(j);return raw;
}
int vf_favorite_list(vf_favorite_row *rows,int cap){
 if(!rows||cap<1||cap>128)return -1;
 size_t n;unsigned char *raw=vf_pref_fetch(&n);if(!raw)return -1;vf_pb_field f;
 int found=vf_favorites_find(raw,n,&f);int count=found<0?-1:found?vf_favorites_rows(raw+f.body,f.len,rows,cap):0;
 vf_clear(raw,n);free(raw);return count;
}
int vf_favorite_change(const char *cid,const char *gid,int add){
 if(!vf_id(cid)||(!vf_id(gid)&&strcmp(gid,"@me")))return -1;
 size_t n;unsigned char *raw=vf_pref_fetch(&n);if(!raw)return -1;vf_pb_field f;int found=vf_favorites_find(raw,n,&f),rc=-1;
 unsigned char *inner=NULL,*next=NULL,*enc=NULL;size_t total=0;
 if(found<0)goto done;
 inner=malloc(f.len+128);next=malloc(n+160);if(!inner||!next)goto done;
 int len=vf_favorites_edit(raw+f.body,f.len,cid,gid,add,inner,f.len+128);
 if(len==-2){rc=200;goto done;}if(len<0)goto done;
 size_t before=found?f.start:n,after=found?f.end:n;
 memcpy(next,raw,before);total=before+vf_pb_blob(next+before,40,inner,(size_t)len);
 memcpy(next+total,raw+after,n-after);total+=n-after;if(total>VF_PREF_MAX)goto done;
 unsigned char hash[32];const mbedtls_md_info_t *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 if(!md||mbedtls_md(md,raw,n,hash))goto done;
 char hex[65];for(unsigned i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",hash[i]);
 size_t cap=((total+2)/3)*4+1,olen=0;enc=malloc(cap);if(!enc||mbedtls_base64_encode(enc,cap,&olen,next,total)||olen>=cap)goto done;enc[olen]=0;
 rc=owned_body("PATCH","/v1/users/@me/settings",json_pack("{s:s,s:s}","synced_preferences",(char *)enc,"synced_preferences_base_hash",hex));
done:
 if(inner){vf_clear(inner,f.len+128);free(inner);}if(next){vf_clear(next,n+160);free(next);}if(enc){vf_clear(enc,((total+2)/3)*4+1);free(enc);}vf_clear(raw,n);free(raw);return rc;
}

/* Only an existing conventional one-to-one DM with a currently present peer.
 * The background process gets no raw token or LiveKit grant through IPC. */
/* Roster ownership: ignore our own entry, require the selected transport and reject third participants. */
static int bg_pair(const vf_voice_roster *roster,const char *me,const char *cid,const char *peer,int p2p){
 int found=0;
 for(unsigned i=0;i<roster->count;i++){const vf_voice_entry *e=&roster->entries[i];
  if(*e->guild||strcmp(e->channel,cid)||!strcmp(e->uid,me))continue;
  if(strcmp(e->uid,peer))return -7;
  if(!!e->p2p!=!!p2p)return -6;
  found=1;
 }
 return found?1:-5;
}
/* For automatic transfer use the currently connected DM, even when chat changed.
 * For the explicit diagnostic panel, use the currently opened DM. */
int vf_bg_target(char me[24],char cid[24],char peer[24],int automatic){
 if(!vl_is_ready())return -1;
 if(vf_bg_busy()||voice_mic_test_active())return -2;
 if(automatic){vl_lock();cp(cid,24,vl_channel);vl_unlock();}
 store_lock();cp(me,24,store_me_id());if(!automatic)cp(cid,24,store_open_channel());
 channel *ch=store_find_channel(cid);
 int ok=ch&&ch->type==CH_DM&&vf_id(ch->recipient_id);if(ok)cp(peer,24,ch->recipient_id);store_unlock();
 if(!ok||!vf_id(me)||!vf_id(cid)||!strcmp(me,peer))return -3;
 vl_lock();int rc=-4;
 if(vl_switch.pending||vl_switch.blocked)goto done;
 if(vl_state==VL_IDLE&&!vl_probe_busy&&gw_now()>=vl_leave_guard){rc=automatic?-4:bg_pair(&gw_roster,me,cid,peer,0);goto done;}
 if(vl_state==VL_SIGNAL_OK&&vf_native_voice_ready()&&!strcmp(vl_me,me)&&!strcmp(vl_channel,cid)&&!*vl_guild){
  int gw=bg_pair(&gw_roster,me,cid,peer,vl_p2p),lk=bg_pair(&lk_roster,me,cid,peer,0);
  if(vl_p2p){char c[129]="",u[24]="";rc=gw==1&&vl_mesh_granted&&vl_mesh_member(c,u)==1&&!strcmp(u,peer)?3:gw<0?gw:-5;}
  else rc=gw==-7||lk==-7?-7:gw==-6||lk==-6?-6:lk==1?2:-5;
 }
done:vl_unlock();return rc;
}
/* Recheck the target under the gateway lock and request clean teardown.
 * No other transport starts until the voice worker has finished cleanup. */
int vf_bg_handoff_begin(const vf_bg_request *r){
 if(!vl_is_ready()||vf_bg_busy()||voice_mic_test_active())return 0;
 vl_lock();
 int p2p=!!(r->mic&VF_BG_P2P),gw=bg_pair(&gw_roster,r->me,r->cid,r->peer,p2p),lk=bg_pair(&lk_roster,r->me,r->cid,r->peer,0);
 char c[129]="",u[24]="";int match=p2p?(gw==1&&vl_mesh_granted&&vl_mesh_member(c,u)==1&&!strcmp(u,r->peer)):(lk==1&&gw!=-6&&gw!=-7);
 int ok=vl_state==VL_SIGNAL_OK&&!!vl_p2p==p2p&&!vl_switch.pending&&!vl_switch.blocked&&vf_native_voice_ready()&&!strcmp(vl_me,r->me)&&!strcmp(vl_channel,r->cid)&&!*vl_guild&&match;
 if(ok){vl_retry_count=0;vl_retry_at=0;vf_switch_cancel(&vl_switch);vl_remember_rejoin();vf_native_voice_mute(1);vf_native_voice_deafen(1);vl_pending=2;vl_state=VL_LEAVING;vl_deadline=gw_now()+10000;}
 vl_unlock();return ok;
}
int vf_bg_handoff_poll(const vf_bg_request *r){
 if(!vl_is_ready())return 0;
 char me[24];store_lock();cp(me,24,store_me_id());channel *ch=store_find_channel(r->cid);int same=ch&&ch->type==CH_DM&&!strcmp(ch->recipient_id,r->peer)&&!strcmp(me,r->me);store_unlock();
 if(!same)return -3;
 vl_lock();int rc=0;
 if(vl_switch.blocked||vl_switch.pending)rc=-4;
 else if(vl_state==VL_IDLE&&!vl_probe_busy&&gw_now()>=vl_leave_guard){
  int pair=bg_pair(&gw_roster,r->me,r->cid,r->peer,!!(r->mic&VF_BG_P2P));
  rc=pair==1?1:pair==-5?0:pair;
 }
 vl_unlock();return rc;
}

/* Failed native launch: only restore same authenticated DM and selected
 * transport; never ring or switch to server voice on behalf of P2P. */
int vf_bg_reconnect_same(const vf_bg_request *r){
 if(vf_bg_busy()||!vl_is_ready())return 0;
 char me[24];store_lock();cp(me,24,store_me_id());channel *ch=store_find_channel(r->cid);
 int same=ch&&ch->type==CH_DM&&!strcmp(ch->recipient_id,r->peer)&&!strcmp(me,r->me);store_unlock();
 if(!same)return 0;
 int p2p=!!(r->mic&VF_BG_P2P);vl_lock();int ok=vl_state==VL_IDLE&&!vl_probe_busy&&!vl_switch.pending&&!vl_switch.blocked&&bg_pair(&gw_roster,r->me,r->cid,r->peer,p2p)==1;vl_unlock();
 return ok&&vl_start_mode("",r->cid,0,p2p)==0;
}
