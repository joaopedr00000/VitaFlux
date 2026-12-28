/* Native background one-to-one voice: independent LiveKit and P2P grants. */
#include "background_voice.h"
#include "native_voice.h"
#include "voice_security.h"
#include "mesh_signal.h"
#include "livekit_probe.h"
#include "model/settings.h"
#include "net_common.h"
#include "tls/ca_bundle.h"
#include "console.h"
#include <psp2/appmgr.h>
#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <stdlib.h>
#include <malloc.h>
unsigned int _newlib_heap_size_user=8*1024*1024;
extern void vf_log_init(void),vf_rtc_pthread_boot(void);
extern int vf_rtc_pthread_ready(void);
#ifdef VF_BG_PREFLIGHT_ONLY
extern int vf_bg_rtc_preflight(void);
#endif
static vf_bg_request req;
static vf_session session;
static char ca[256],media_url[4096],conn[129];
static uint64_t deadline,control_at;
static unsigned char control_key[32];
static int wanted_mute=1,wanted_deaf=0,control_dirty=0;
static int run,worker_done,worker_rc,ready,peer_present,peer_seen,media_started,stop_requested;
#define GET(x) __atomic_load_n(&(x),__ATOMIC_ACQUIRE)
#define SET(x,v) __atomic_store_n(&(x),(v),__ATOMIC_RELEASE)
static const char *str(json_t *j,const char *k){const char *s=json_string_value(json_object_get(j,k));return s?s:"";}
static void state(unsigned stage,int rc){
 vf_bg_state s={0};s.tick=sceKernelGetSystemTimeWide();s.stage=stage;s.rc=rc;s.rx=vf_native_voice_received();s.mic=vf_native_voice_ready()&&!vf_native_voice_muted()&&vf_native_voice_mic_available();memcpy(s.nonce,req.nonce,sizeof s.nonce);
 vf_bg_publish(VF_BG_STATE_TMP,VF_BG_STATE,&s,sizeof s);
}
static int alive(void *p){(void)p;int ok=GET(run)&&!vf_bg_stopped()&&sceKernelGetSystemTimeWide()<deadline;
 if(!ok){vf_native_voice_mute(1);vf_native_voice_deafen(1);}return ok;}
static void control_poll(void){
 vf_bg_control ctl={0};
 if(vf_bg_read(VF_BG_CONTROL,&ctl,sizeof ctl)&&vf_bg_control_valid(&ctl,&req,control_key,control_at,sceKernelGetSystemTimeWide())){
  control_at=ctl.tick;wanted_mute=ctl.mute||ctl.deaf;wanted_deaf=ctl.deaf;control_dirty=1;
  console_logf("[bg] authenticated audio control mute=%d deaf=%d",wanted_mute,wanted_deaf);
 }
}
static void media_ready(void *p){(void)p;SET(ready,1);}
static void participant(void *p,const char *uid,const char *c,int active,int muted){
 (void)p;(void)c;(void)muted;
 if(strcmp(uid,req.peer)){if(active){SET(stop_requested,1);SET(run,0);vf_native_voice_mute(1);}return;}
 SET(peer_present,!!active);if(active)SET(peer_seen,1);else if(GET(peer_seen)){SET(run,0);vf_native_voice_mute(1);}
}
static void *voice_worker(void *p){
 (void)p;ws_client *w=ws_open(media_url,ca,NULL,"VitaFluxer/0.1");vf_clear(media_url,sizeof media_url);
 int rc=w?vf_native_voice_run(w,alive,media_ready,participant,NULL):-1;
 if(w)ws_close(w);vf_native_voice_mute(1);SET(ready,0);SET(worker_rc,rc);SET(worker_done,1);SET(run,0);console_logf("[bg] worker result=%d",rc);return NULL;
}

#define BG_MESH_QUEUE 32
static SceUID mesh_mux=-1;
static json_t *mesh_ice,*mesh_in[BG_MESH_QUEUE],*mesh_out[BG_MESH_QUEUE];
static unsigned mesh_ni,mesh_no;
static char mesh_observed[129],mesh_peer[129];
static int mesh_alive(void *p){return alive(p)&&GET(peer_present);}
static int mesh_push(json_t **q,unsigned *n,json_t *v){
 if(!v||mesh_mux<0||sceKernelLockMutex(mesh_mux,1,NULL)<0)return 0;
 int ok=*n<BG_MESH_QUEUE;if(ok)q[(*n)++]=json_incref(v);
 sceKernelUnlockMutex(mesh_mux,1);return ok;
}
static json_t *mesh_pop(json_t **q,unsigned *n){
 if(mesh_mux<0||sceKernelLockMutex(mesh_mux,1,NULL)<0)return NULL;
 json_t *v=NULL;if(*n){v=q[0];memmove(q,q+1,(--*n)*sizeof *q);}
 sceKernelUnlockMutex(mesh_mux,1);return v;
}
static int mesh_send_bg(void *p,json_t *data){
 (void)p;return mesh_alive(NULL)&&vf_mesh_signal_ok(data)&&mesh_push(mesh_out,&mesh_no,data);
}
static json_t *mesh_recv_bg(void *p){(void)p;return mesh_alive(NULL)?mesh_pop(mesh_in,&mesh_ni):NULL;}
static void *mesh_worker(void *p){
 (void)p;vf_mesh_io io={.opaque=NULL,.alive=mesh_alive,.ready=media_ready,.send=mesh_send_bg,.recv=mesh_recv_bg};
 int rc=vf_native_mesh_run(&io,conn,mesh_peer,req.peer,mesh_ice);
 vf_native_voice_mute(1);SET(ready,0);SET(worker_rc,rc);SET(worker_done,1);SET(run,0);console_logf("[bg] P2P worker result=%d",rc);return NULL;
}
static int mesh_start(pthread_t *th,void *(*worker)(void*)){
 pthread_attr_t at;if(pthread_attr_init(&at))return 0;
 int er=pthread_attr_setstacksize(&at,512*1024);if(!er)er=pthread_create(th,&at,worker,NULL);pthread_attr_destroy(&at);return !er;
}
/* Only authenticated gateway roster entries can authorize the direct peer. */
static int mesh_roster_one(json_t *v,const char *fallback,int started){
 const char *uid=str(v,"user_id"),*ch=str(v,"channel_id"),*c=str(v,"connection_id");
 if(!json_object_get(v,"channel_id")&&fallback)ch=fallback;
 if(!strcmp(uid,req.me))return 1;
 if(strcmp(ch,req.cid)||*str(v,"guild_id")){
  if(!strcmp(uid,req.peer)&&*mesh_observed&&!strcmp(c,mesh_observed)){mesh_observed[0]=0;SET(peer_present,0);return !started;}
  return 1;
 }
 if(strcmp(uid,req.peer)||!vf_mesh_conn_ok(c))return 0;
 json_t *direct=json_object_get(v,"p2p");if(direct&&!json_is_true(direct))return 0;
 if(!direct&&strcmp(c,mesh_observed)&&strcmp(c,mesh_peer))return 1;
 if((*mesh_observed&&strcmp(c,mesh_observed))||(started&&strcmp(c,mesh_peer)))return 0;
 snprintf(mesh_observed,sizeof mesh_observed,"%s",c);SET(peer_present,1);SET(peer_seen,1);return 1;
}
static int mesh_roster_event(const char *ev,json_t *d,int started){
 if(!strcmp(ev,"VOICE_STATE_UPDATE"))return mesh_roster_one(d,NULL,started);
 if((!strcmp(ev,"CALL_CREATE")||!strcmp(ev,"CALL_UPDATE"))&&!strcmp(str(d,"channel_id"),req.cid)&&json_is_array(json_object_get(d,"voice_states"))){
  int present=0;size_t i;json_t *v;json_array_foreach(json_object_get(d,"voice_states"),i,v){
   if(!mesh_roster_one(v,req.cid,started))return 0;
   if(!strcmp(str(v,"user_id"),req.peer)&&*mesh_observed&&!strcmp(str(v,"connection_id"),mesh_observed)&&(!json_object_get(v,"channel_id")||!strcmp(str(v,"channel_id"),req.cid)))present=1;
  }
  if(!present)mesh_observed[0]=0;SET(peer_present,present);return !started||present;
 }
 return 1;
}

static int send(ws_client *w,json_t *j){if(!j)return 0;char *s=json_dumps(j,JSON_COMPACT);json_decref(j);if(!s)return 0;int n=strlen(s),rc=ws_send_text(w,s,n);vf_clear(s,n);free(s);return rc==0;}
static int voice_state(ws_client *w,int leave,int mute,int deaf){
 json_t *d=json_pack("{s:n,s:o,s:b,s:b,s:b,s:b,s:b}","guild_id","channel_id",leave?json_null():json_string(req.cid),"self_mute",mute,"self_deaf",leave||deaf,"self_video",0,"self_stream",0,"p2p",!!(req.mic&VF_BG_P2P));
 if(!d)return 0;if(*conn)json_object_set_new(d,"connection_id",json_string(conn));return send(w,json_pack("{s:i,s:o}","op",4,"d",d));
}
static int check_identity(void){
 json_t *j=vf_request(&session,"GET","/v1/users/@me",NULL,1);int ok=j&&!strcmp(str(j,"id"),req.me);if(j)json_decref(j);if(!ok)return 0;
 char path[80];snprintf(path,sizeof path,"/v1/channels/%s",req.cid);j=vf_request(&session,"GET",path,NULL,1);
 ok=j&&!strcmp(str(j,"id"),req.cid)&&json_integer_value(json_object_get(j,"type"))==1;size_t i;json_t *u;unsigned peers=0;
 if(ok)json_array_foreach(json_object_get(j,"recipients"),i,u){const char *id=str(u,"id");if(!strcmp(id,req.peer))peers++;else if(strcmp(id,req.me))ok=0;}
 if(j)json_decref(j);return ok&&peers==1;
}
int main(void){
#ifdef VF_BG_RECOVERY_ONLY
 /* This package cannot start media, authenticate or consume requests in the secondary process. */
 return sceAppMgrDestroyAppByAppId(-2);
#endif
 uint64_t start=sceKernelGetSystemTimeWide();int rc=-1,net=0,joined=0,started=0,resumed=0;pthread_t th;ws_client *gw=NULL;char *buf=NULL;size_t cap=0;
 int dir_step=0;if(vf_bg_prepare(&dir_step)<0)return sceAppMgrDestroyAppByAppId(-2);vf_log_init();
 SceAppMgrBudgetInfo b={0};b.size=sizeof b;int br=sceAppMgrGetBudgetInfo(&b);console_logf("[bg] budget rc=%d total=%u free=%u heap=%u",br,b.total_user_rw_mem/1024,b.free_user_rw/1024,8192u);
 if(br<0||b.total_user_rw_mem==0||b.total_user_rw_mem/1024>16384){rc=-2;goto end;}
 uint64_t busy=0;vf_bg_request keep={0};vf_bg_state previous={0};
 if(!vf_bg_read(VF_BG_REQ,&req,sizeof req)||sceIoRemove(VF_BG_REQ)<0||!vf_bg_read(VF_BG_BUSY,&busy,sizeof busy)||busy!=req.issued||!vf_bg_lease_live(req.issued,start)||vf_bg_stopped()){rc=-3;goto end;}
 if(vf_bg_exists(VF_BG_KEEP)){
  resumed=vf_bg_read(VF_BG_KEEP,&keep,sizeof keep)&&vf_bg_same(&keep,&req,sizeof req)&&vf_bg_read(VF_BG_STATE,&previous,sizeof previous)&&vf_bg_resume_allowed(&req,&previous,busy,start);
  vf_clear(&keep,sizeof keep);
  if(!resumed){rc=-3;goto end;}
 }
 deadline=req.issued+VF_BG_MAX_US;
 settings_load();
 if(settings_locked()||tokenstore_protection()!=TOKENSTORE_AUTOMATIC||!tokenstore_open(NULL,false)){rc=-4;goto end;}
 if(!vf_bg_valid(&req,start,resumed)||!tokenstore_load(session.token,sizeof session.token)||!vf_token(session.token)||g_settings.push_to_talk){rc=-5;goto end;}
 if(!vf_bg_control_key(req.me,control_key)){rc=-5;goto end;}
 wanted_mute=!(req.mic&VF_BG_MIC);control_poll();tokenstore_lock();state(1,0);console_logf("[bg] authenticated lease resumed=%d p2p=%d",resumed,!!(req.mic&VF_BG_P2P));
 if(net_init()<0){rc=-6;goto end;}net=1;
 net_app_path(ca,sizeof ca,"data/cacert.pem");ca_bundle_init(ca);
 if(!ca_bundle_get()||!net_wait_for_connection(10000)||!vf_discover(&session)||!check_identity()){rc=-7;goto end;}
 vf_rtc_pthread_boot();vf_native_voice_init_controls();if(!vf_rtc_pthread_ready()){rc=-8;goto end;}
 #ifdef VF_BG_PREFLIGHT_ONLY
 /* Validate the reduced budget with TLS/auth resources present, without joining
  * the call or starting remote ICE/DTLS negotiation. */
 state(6,0);
 rc=vf_bg_rtc_preflight();
 goto end;
#endif
 char url[600];if(!vf_secure_endpoint(session.gateway,"wss://")||snprintf(url,sizeof url,"%s%sv=1&encoding=json",session.gateway,strchr(session.gateway+6,'/')?"?":"/?")>=(int)sizeof url){rc=-9;goto end;}
 gw=ws_open(url,ca,NULL,"VitaFluxer/0.1");if(!gw){rc=-10;goto end;}
 if(req.mic&VF_BG_P2P){mesh_mux=sceKernelCreateMutex("bg_mesh",0,0,NULL);if(mesh_mux<0){rc=-20;goto end;}}
 SET(run,1);json_int_t seq=-1;unsigned interval=0;uint64_t next=0,hb=0,last=0,join_until=0;int identified=0,awaiting=0,last_mute=1,last_deaf=0,opened=0;uint64_t control_next=0;
 while(alive(NULL)&&!GET(worker_done)){
  uint64_t now=sceKernelGetSystemTimeWide();if(!joined&&now-start>60000000ULL){rc=-11;break;}if(joined&&!opened&&now>=join_until){rc=-12;break;}
  int n=ws_recv(gw,&buf,&cap);if(n<0){rc=-13;break;}
  if(n>0){
   json_t *j=json_loadb(buf,n,JSON_REJECT_DUPLICATES,NULL);vf_clear(buf,n);if(!j){rc=-14;break;}
   int op=json_integer_value(json_object_get(j,"op"));json_t *d=json_object_get(j,"d");const char *ev=str(j,"t");int fail=0;
   if(op==10&&!identified){json_int_t iv=json_integer_value(json_object_get(d,"heartbeat_interval"));if(iv<1000||iv>120000)fail=1;else{interval=iv;next=now+interval*1000ULL;identified=send(gw,json_pack("{s:i,s:{s:s,s:i,s:{s:s,s:s,s:s}}}","op",2,"d","token",session.token,"flags",4,"properties","os","PlayStation Vita","browser","VitaFluxer","device","PS Vita"));if(!identified)fail=1;vf_clear(session.token,sizeof session.token);}}
   else if(op==0){
    json_t *s=json_object_get(j,"s");if(json_is_integer(s))seq=json_integer_value(s);
    if(!strcmp(ev,"READY")&&!joined){joined=voice_state(gw,0,1,0);join_until=now+85000000ULL;if(!joined)fail=1;state(2,0);}
    else if(!strcmp(ev,"VOICE_SERVER_UPDATE")&&joined&&!strcmp(str(d,"channel_id"),req.cid)&&!*str(d,"guild_id")){
     json_t *key=json_object_get(d,"e2ee_key");int encrypted=key&&!json_is_null(key)&&(!json_is_string(key)||*str(d,"e2ee_key"));
     const char *c=str(d,"connection_id");int p2p=json_is_true(json_object_get(d,"p2p"));
     if(req.mic&VF_BG_P2P){
      json_t *ice=json_object_get(d,"ice_servers");
      if(!p2p||encrypted||!vf_mesh_conn_ok(c)||(*conn&&strcmp(conn,c)))fail=1;
      else if(!mesh_ice){if(!json_is_array(ice))fail=1;else{mesh_ice=json_incref(ice);snprintf(conn,sizeof conn,"%s",c);}}
     }else if(!started){
      if(vf_voice_admit(VF_VOICE_LIVEKIT,p2p,encrypted)||!*c||strlen(c)>=sizeof conn||!vf_lk_url(str(d,"endpoint"),str(d,"token"),media_url,sizeof media_url))fail=1;
      else{snprintf(conn,sizeof conn,"%s",c);started=mesh_start(&th,voice_worker);if(!started)fail=1;}
     }else if(p2p||encrypted)fail=1;
    }else if(!strcmp(ev,"CALL_DELETE")&&!strcmp(str(d,"channel_id"),req.cid))fail=1;
    else if(!strcmp(ev,"VOICE_STATE_UPDATE")&&*conn&&!strcmp(str(d,"user_id"),req.me)&&!strcmp(str(d,"connection_id"),conn)&&strcmp(str(d,"channel_id"),req.cid))fail=1;
    else if((req.mic&VF_BG_P2P)&&joined){
     if(!mesh_roster_event(ev,d,started))fail=1;
     if(!strcmp(ev,"VOICE_SIGNAL")&&mesh_ice&&GET(peer_present)&&!strcmp(str(d,"channel_id"),req.cid)&&!*str(d,"guild_id")&&!strcmp(str(d,"user_id"),req.peer)&&!strcmp(str(d,"from"),mesh_observed)){
      json_t *data=json_object_get(d,"data");if(vf_mesh_signal_ok(data)&&!mesh_push(mesh_in,&mesh_ni,data))fail=1;
     }
    }
   }else if(op==11)awaiting=0;
   else if(op==1)next=now;
   else if(op==7||op==9||op==12)fail=1;
   json_decref(j);if(fail){console_logf("[bg] gateway op=%d",op);rc=-15;break;}
  }
  if((req.mic&VF_BG_P2P)&&mesh_ice&&GET(peer_present)){
   if(!started){snprintf(mesh_peer,sizeof mesh_peer,"%s",mesh_observed);started=mesh_start(&th,mesh_worker);if(!started){rc=-21;break;}}
   json_t *out;int failed=0;while((out=mesh_pop(mesh_out,&mesh_no))){if(!send(gw,json_pack("{s:i,s:{s:n,s:s,s:s,s:o}}","op",13,"d","guild_id","channel_id",req.cid,"to",mesh_peer,"data",out))){failed=1;break;}}
   if(failed){rc=-22;break;}
  }
  now=sceKernelGetSystemTimeWide();if(awaiting&&now-hb>(interval+5000ULL)*1000ULL){rc=-16;break;}
  if(interval&&now>=next&&!awaiting){if(!send(gw,json_pack("{s:i,s:o}","op",1,"d",seq<0?json_null():json_integer(seq)))){rc=-17;break;}awaiting=1;hb=now;next=now+interval*1000ULL;}
  if(now>=control_next){control_poll();control_next=now+200000ULL;}
  if(GET(ready)&&GET(peer_present)&&!opened){
   opened=1;SET(media_started,1);
   if(!vf_bg_stopped()){vf_native_voice_deafen(wanted_deaf);vf_native_voice_mute(wanted_mute);control_dirty=0;}
   state(3,0);
   if(!vf_bg_stopped()&&vf_bg_publish(VF_BG_KEEP_TMP,VF_BG_KEEP,&req,sizeof req))console_logf("[bg] recovery armed");
   else console_logf("[bg] recovery not armed");
  }
  if(opened&&GET(ready)&&GET(peer_present)&&control_dirty&&!vf_bg_stopped()){
   control_dirty=0;
   if(vf_native_voice_deafened()!=wanted_deaf)vf_native_voice_deafen(wanted_deaf);
   if(vf_native_voice_muted()!=wanted_mute)vf_native_voice_mute(wanted_mute);
  }
  int m=vf_native_voice_muted(),d=vf_native_voice_deafened();if(opened&&(m!=last_mute||d!=last_deaf)){last_mute=m;last_deaf=d;if(!voice_state(gw,0,m,d)){rc=-18;break;}}
  if(now-last>=1000000ULL){last=now;state(opened?3:joined?2:1,0);console_logf("[bg] tick rx=%u mic=%d",vf_native_voice_received(),!m);}
  if(!n)sceKernelDelayThread(40000);
 }
 if(opened&&(vf_bg_stopped()||sceKernelGetSystemTimeWide()>=deadline||(!GET(peer_present)&&!GET(stop_requested))))rc=0;
 else if(rc==-1&&GET(worker_done))rc=GET(worker_rc);
end:
 /* Clean exits, including failure and remote leave, must not restart. */
 sceIoRemove(VF_BG_KEEP);sceIoRemove(VF_BG_KEEP_TMP);sceIoRemove(VF_BG_CONTROL);sceIoRemove(VF_BG_CONTROL_TMP);vf_clear(control_key,sizeof control_key);
 SET(run,0);vf_native_voice_mute(1);vf_native_voice_deafen(1);state(4,rc);
 if(gw&&joined&&*conn)voice_state(gw,1,1,1);
 if(gw)ws_close(gw);if(buf){vf_clear(buf,cap);free(buf);}
 /* Never free networking while RTC threads may still reference it. Process teardown owns it. */
 if(started){uint64_t until=sceKernelGetSystemTimeWide()+20000000ULL;while(!GET(worker_done)&&sceKernelGetSystemTimeWide()<until)sceKernelDelayThread(100000);if(GET(worker_done))pthread_join(th,NULL);else{state(5,-19);sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);return sceAppMgrDestroyAppByAppId(-2);}}
 if(mesh_ice)json_decref(mesh_ice);if(mesh_mux>=0){json_t *v;while((v=mesh_pop(mesh_in,&mesh_ni)))json_decref(v);while((v=mesh_pop(mesh_out,&mesh_no)))json_decref(v);sceKernelDeleteMutex(mesh_mux);}
 /* Do not terminate the network module underneath RTC global worker threads.
  * Process destruction releases this process's network resources. */
 (void)net;tokenstore_lock();vf_clear(&session,sizeof session);vf_clear(media_url,sizeof media_url);
 state(5,rc);console_logf("[bg] state=%u rc=%d",5u,rc);
 sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);
 return sceAppMgrDestroyAppByAppId(-2);
}
