/* Native background conventional DM voice. No ring, P2P, renderer or token IPC. */
#include "background_voice.h"
#include "native_voice.h"
#include "voice_security.h"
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
static uint64_t deadline;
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
static int send(ws_client *w,json_t *j){if(!j)return 0;char *s=json_dumps(j,JSON_COMPACT);json_decref(j);if(!s)return 0;int n=strlen(s),rc=ws_send_text(w,s,n);vf_clear(s,n);free(s);return rc==0;}
static int voice_state(ws_client *w,int leave,int mute){
 json_t *d=json_pack("{s:n,s:o,s:b,s:b,s:b,s:b,s:b}","guild_id","channel_id",leave?json_null():json_string(req.cid),"self_mute",mute,"self_deaf",leave,"self_video",0,"self_stream",0,"p2p",0);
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
 if(!vf_bg_valid(&req,start,resumed)||!tokenstore_load(session.token,sizeof session.token)||!vf_token(session.token)||(req.mic&&g_settings.push_to_talk)){rc=-5;goto end;}
 tokenstore_lock();state(1,0);console_logf("[bg] authenticated lease resumed=%d",resumed);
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
 SET(run,1);json_int_t seq=-1;unsigned interval=0;uint64_t next=0,hb=0,last=0,join_until=0;int identified=0,awaiting=0,last_mute=1,opened=0;
 while(alive(NULL)&&!GET(worker_done)){
  uint64_t now=sceKernelGetSystemTimeWide();if(!joined&&now-start>60000000ULL){rc=-11;break;}if(joined&&!opened&&now>=join_until){rc=-12;break;}
  int n=ws_recv(gw,&buf,&cap);if(n<0){rc=-13;break;}
  if(n>0){
   json_t *j=json_loadb(buf,n,JSON_REJECT_DUPLICATES,NULL);vf_clear(buf,n);if(!j){rc=-14;break;}
   int op=json_integer_value(json_object_get(j,"op"));json_t *d=json_object_get(j,"d");const char *ev=str(j,"t");int fail=0;
   if(op==10&&!identified){json_int_t iv=json_integer_value(json_object_get(d,"heartbeat_interval"));if(iv<1000||iv>120000)fail=1;else{interval=iv;next=now+interval*1000ULL;identified=send(gw,json_pack("{s:i,s:{s:s,s:i,s:{s:s,s:s,s:s}}}","op",2,"d","token",session.token,"flags",4,"properties","os","PlayStation Vita","browser","VitaFluxer","device","PS Vita"));if(!identified)fail=1;vf_clear(session.token,sizeof session.token);}}
   else if(op==0){
    json_t *s=json_object_get(j,"s");if(json_is_integer(s))seq=json_integer_value(s);
    if(!strcmp(ev,"READY")&&!joined){joined=voice_state(gw,0,1);join_until=now+85000000ULL;if(!joined)fail=1;state(2,0);}
    else if(!strcmp(ev,"VOICE_SERVER_UPDATE")&&joined&&!started&&!strcmp(str(d,"channel_id"),req.cid)&&!*str(d,"guild_id")){
     json_t *key=json_object_get(d,"e2ee_key");int encrypted=key&&!json_is_null(key)&&(!json_is_string(key)||*str(d,"e2ee_key"));
     const char *c=str(d,"connection_id");if(vf_voice_admit(VF_VOICE_LIVEKIT,json_is_true(json_object_get(d,"p2p")),encrypted)||!*c||strlen(c)>=sizeof conn||!vf_lk_url(str(d,"endpoint"),str(d,"token"),media_url,sizeof media_url))fail=1;
     else{snprintf(conn,sizeof conn,"%s",c);pthread_attr_t at;if(pthread_attr_init(&at))fail=1;else{int er=pthread_attr_setstacksize(&at,512*1024);if(!er)er=pthread_create(&th,&at,voice_worker,NULL);pthread_attr_destroy(&at);if(er)fail=1;else started=1;}}
    }else if(!strcmp(ev,"CALL_DELETE")&&!strcmp(str(d,"channel_id"),req.cid))fail=1;
    else if(!strcmp(ev,"VOICE_STATE_UPDATE")&&*conn&&!strcmp(str(d,"user_id"),req.me)&&!strcmp(str(d,"connection_id"),conn)&&strcmp(str(d,"channel_id"),req.cid))fail=1;
   }else if(op==11)awaiting=0;
   else if(op==1)next=now;
   else if(op==7||op==9||op==12)fail=1;
   json_decref(j);if(fail){console_logf("[bg] gateway op=%d",op);rc=-15;break;}
  }
  now=sceKernelGetSystemTimeWide();if(awaiting&&now-hb>(interval+5000ULL)*1000ULL){rc=-16;break;}
  if(interval&&now>=next&&!awaiting){if(!send(gw,json_pack("{s:i,s:o}","op",1,"d",seq<0?json_null():json_integer(seq)))){rc=-17;break;}awaiting=1;hb=now;next=now+interval*1000ULL;}
  if(GET(ready)&&GET(peer_present)&&!opened){
   opened=1;SET(media_started,1);
   if(req.mic&&!vf_bg_stopped())vf_native_voice_mute(0);
   state(3,0);
   if(!vf_bg_stopped()&&vf_bg_publish(VF_BG_KEEP_TMP,VF_BG_KEEP,&req,sizeof req))console_logf("[bg] recovery armed");
   else console_logf("[bg] recovery not armed");
  }
  int m=vf_native_voice_muted();if(opened&&m!=last_mute){last_mute=m;if(!voice_state(gw,0,m)){rc=-18;break;}}
  if(now-last>=1000000ULL){last=now;state(opened?3:joined?2:1,0);console_logf("[bg] tick rx=%u mic=%d",vf_native_voice_received(),!m);}
  if(!n)sceKernelDelayThread(40000);
 }
 if(opened&&(vf_bg_stopped()||sceKernelGetSystemTimeWide()>=deadline||(!GET(peer_present)&&!GET(stop_requested))))rc=0;
 else if(rc==-1&&GET(worker_done))rc=GET(worker_rc);
end:
 /* Clean exits, including failure and remote leave, must not restart. */
 sceIoRemove(VF_BG_KEEP);sceIoRemove(VF_BG_KEEP_TMP);
 SET(run,0);vf_native_voice_mute(1);vf_native_voice_deafen(1);state(4,rc);
 if(gw&&joined&&*conn)voice_state(gw,1,1);
 if(gw)ws_close(gw);if(buf){vf_clear(buf,cap);free(buf);}
 /* Never free networking while RTC threads may still reference it. Process teardown owns it. */
 if(started){uint64_t until=sceKernelGetSystemTimeWide()+20000000ULL;while(!GET(worker_done)&&sceKernelGetSystemTimeWide()<until)sceKernelDelayThread(100000);if(GET(worker_done))pthread_join(th,NULL);else{state(5,-19);sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);return sceAppMgrDestroyAppByAppId(-2);}}
 /* Do not terminate the network module underneath RTC global worker threads.
  * Process destruction releases this process's network resources. */
 (void)net;tokenstore_lock();vf_clear(&session,sizeof session);vf_clear(media_url,sizeof media_url);
 state(5,rc);console_logf("[bg] state=%u rc=%d",5u,rc);
 sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);
 return sceAppMgrDestroyAppByAppId(-2);
}
