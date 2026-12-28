#include "native_voice.h"
#include "native_video.h"
#include "video_360.h"
#include "rtc_signal.h"
#include "video_sdp_preference.h"
#include "voice_pcm.h"
#include "echo_lab.h"
#include "voice_dsp.h"
#include "fluxer.h"
#include "console.h"
#include "model/settings.h"
#include <rtc/rtc.h>
#include <jansson.h>
#include <opus/opus.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/audioin.h>
#include <psp2/audioout.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define EVENT_MAX 48
#define SDP_MAX 32768
#define TRACK_MAX 8
#define PACKET_MAX 4096
#define QMAX 12
#define FRAME 960
#define LOAD(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define SAVE(p,v) __atomic_store_n((p),(v),__ATOMIC_RELEASE)
typedef struct {int field,target;uint32_t sdp_id;char *sdp;char mid[80],cand[512];} event;
typedef struct {uint16_t seq;uint32_t ts;unsigned n,samples;unsigned char data[PACKET_MAX];} packet;
typedef struct {int id,pt,red_pt;unsigned count;int started;uint16_t next;uint32_t next_ts;unsigned losses,last_samples,observed;packet q[QMAX];vf_voice_pcm pcm;OpusDecoder *dec;unsigned activity;char remote_sid[128],uid[24],mid[80];int source;unsigned retired,last_inbound;} speaker;
typedef struct {
 SceUID mux,tx,rx;
 int pc[2],track,st[2],described[2],remote[2],offer_seen,stop,overflow;uint32_t answer_id;
 int remote_count;event remote_q[EVENT_MAX];
 unsigned head,count;event events[EVENT_MAX];
 speaker sp[TRACK_MAX];unsigned nsp;
 int mesh,mesh_want,mesh_failure,mesh_tx_ready;
 int joined,added,media,rx_port,tx_port,workers_started,rtc_started,rtc_init_ok;unsigned audio_late[2],audio_full[2],audio_trim[2],audio_plc[2],audio_refill[2],audio_played[2];unsigned sent,decoded,captured,rtp_in,rtp_rejected,rtp_header,rtp_type,rtp_red,rtp_size,rtp_opus,rtp_decode,rtp_red_ok; unsigned long long ping_sent;
 struct {char sid[128],uid[24],participant[128];int requested,type,source,muted;} remote_tracks[32];unsigned remote_n;
 struct {int id;vf_video_pts pts;char sid[128];} videos[32];unsigned nv,last_video_roster;char viewing[128];int video_quality,video_fps,video_track,video_requested,video_mute,video_answered;char video_cid[40],video_sid[128];uint32_t video_ssrc;unsigned long long video_pli,video_remb_at;int video_remb_track;unsigned video_remb_bps;
 char self_sid[128],stream_uid[24];int subscribe_permission,subscription_dirty,leave_retry,server_leave,receiver_dirty;char *subscriber_sdp;
 void (*participant)(void *,const char *,const char *,int,int);void *opaque;
 vf_echo_history echo;unsigned aec_frames,ns_frames,dsp_max_us;
 char ice[8][768];const char *ice_ptr[8];int ice_n;
 char trackid[40],sid[128];uint32_t ssrc;int last_mute;
} call;
extern int vf_rtc_close_session_checked(void);
extern int vf_rtc_preload_checked(void);
extern int vf_rtc_runtime_selftest(void);
int vf_rtc_pool_size(void){
#ifdef VF_BG_SERVICE
 return 2;
#else
 return 4;
#endif
}
#ifdef VF_BG_SERVICE
extern int vf_rtc_cleanup_checked(void);
/* Offline-only preflight. No remote SDP, ICE gathering, DTLS or audio device. */
int vf_bg_rtc_preflight(void){
 int ids[2]={-1,-1},rc=vf_rtc_runtime_selftest();
 console_logf("[bg] preflight step=%d rc=%d",1,rc);
 if(rc<0)return -101;
 rc=vf_rtc_preload_checked();
 console_logf("[bg] preflight step=%d rc=%d",2,rc);
 if(rc<0)return -102;
 rtcConfiguration cfg={0};cfg.certificateType=RTC_CERTIFICATE_ECDSA;cfg.disableAutoNegotiation=true;cfg.forceMediaTransport=true;cfg.mtu=1200;cfg.bindAddress="0.0.0.0";
 for(int i=0;i<2;i++){
  console_logf("[bg] preflight step=%d rc=%d",3+i,0);
  ids[i]=rtcCreatePeerConnection(&cfg);
  console_logf("[bg] preflight step=%d rc=%d",5+i,ids[i]);
  if(ids[i]<0){rc=-103-i;break;}
 }
 for(int i=0;i<2;i++)if(ids[i]>=0)rtcDeletePeerConnection(ids[i]);
 console_logf("[bg] preflight step=%d rc=%d",7,0);
 int cleanup=vf_rtc_cleanup_checked();
 console_logf("[bg] preflight step=%d rc=%d",8,cleanup);
 if(cleanup<0)return -105;
 return rc<0?rc:100;
}
#endif
void vf_rtc_diag(int stage,int code){console_logf("[rtc] internal stage=%d code=%d",stage,code);}
static int quarantined,rtc_preloaded;
static int media_ready,muted=1,deafened=1,ptt,local_speaking,mic_available;
static unsigned received;
static int signal_rtt=-1;
int vf_native_voice_ping(void){return LOAD(&signal_rtt);}
static SceUID peer_mux=-1;
static struct {char uid[24];int gain,local_muted;unsigned long long speaking_until;} peers[32];
void vf_native_voice_init_controls(void){if(peer_mux<0)peer_mux=sceKernelCreateMutex("vf_peer_gain",0,0,NULL);}
static int peer_index(const char *uid,int create){if(!vf_id(uid))return -1;int empty=-1;for(int i=0;i<32;i++){if(!strcmp(peers[i].uid,uid))return i;if(!peers[i].uid[0]&&empty<0)empty=i;}if(create&&empty>=0){snprintf(peers[empty].uid,24,"%s",uid);peers[empty].gain=100;return empty;}return -1;}
int vf_native_peer_volume(const char *uid){int gain=100;if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,0);if(i>=0)gain=peers[i].gain;sceKernelUnlockMutex(peer_mux,1);}return gain;}
int voice_peer_is_muted(const char *uid){int v=0;if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,0);if(i>=0)v=peers[i].local_muted;sceKernelUnlockMutex(peer_mux,1);}return v;}
int voice_peer_toggle_mute(const char *uid){int v=-1;if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,1);if(i>=0){peers[i].local_muted=!peers[i].local_muted;v=peers[i].local_muted;}sceKernelUnlockMutex(peer_mux,1);}return v;}
void vf_native_peer_set_volume(const char *uid,int gain){if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,1);if(i>=0)peers[i].gain=gain<0?0:gain>200?200:gain;sceKernelUnlockMutex(peer_mux,1);}}
int vf_native_peer_speaking(const char *uid){int v=0;if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,0);if(i>=0)v=peers[i].speaking_until>sceKernelGetProcessTimeWide()/1000ull;sceKernelUnlockMutex(peer_mux,1);}return v;}
static void peer_activity(const char *uid,int active){if(!active)return;if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){int i=peer_index(uid,1);if(i>=0)peers[i].speaking_until=sceKernelGetProcessTimeWide()/1000ull+250;sceKernelUnlockMutex(peer_mux,1);}}
static void peer_reset(void){if(peer_mux>=0&&sceKernelLockMutex(peer_mux,1,NULL)>=0){memset(peers,0,sizeof peers);sceKernelUnlockMutex(peer_mux,1);}}
static int gain_sample(int v,int gain){if(gain<0)gain=0;if(gain>200)gain=200;v=v*gain/100;return v>32767?32767:v<-32768?-32768:v;}
int vf_native_voice_ready(void){return LOAD(&media_ready);}
void vf_native_voice_mute(int v){SAVE(&muted,!!v);}
int vf_native_voice_muted(void){return LOAD(&muted);}
void vf_native_voice_deafen(int v){SAVE(&deafened,!!v);if(v)SAVE(&muted,1);}
int vf_native_voice_deafened(void){return LOAD(&deafened);}
void vf_native_voice_ptt(int held){SAVE(&ptt,!!held);}
int vf_native_voice_ptt_blocked(void){return __atomic_load_n(&g_settings.push_to_talk,__ATOMIC_RELAXED)&&!LOAD(&ptt);}
unsigned vf_native_voice_received(void){return LOAD(&received);}
int vf_native_voice_mic_available(void){return LOAD(&mic_available);}
int vf_native_voice_local_speaking(void){return LOAD(&local_speaking)&&!LOAD(&muted)&&!LOAD(&deafened)&&!vf_native_voice_ptt_blocked();}
static int lock(call *c){return c->mux>=0&&sceKernelLockMutex(c->mux,1,NULL)>=0;}
static void unlock(call *c){sceKernelUnlockMutex(c->mux,1);}
static unsigned long long now(void){return sceKernelGetProcessTimeWide()/1000ull;}
static int rng(void *p,size_t n){return sceKernelGetRandomNumber(p,n)>=0;}
static int push(call *c,event *e){
 if(!lock(c))return 0;
 int ok=!LOAD(&c->stop)&&c->count<EVENT_MAX;
 if(ok){c->events[(c->head+c->count)%EVENT_MAX]=*e;c->count++;}
 else if(!LOAD(&c->stop))SAVE(&c->overflow,1);
 unlock(c);return ok;
}
static int pop(call *c,event *e){
 if(!lock(c))return 0;
 int ok=c->count!=0;
 if(ok){*e=c->events[c->head];memset(&c->events[c->head],0,sizeof *e);c->head=(c->head+1)%EVENT_MAX;c->count--;}
 unlock(c);return ok;
}
static void clear_event(event *e){if(e->sdp){vf_clear(e->sdp,strlen(e->sdp));free(e->sdp);}memset(e,0,sizeof *e);}
static int target(call *c,int pc){return pc==c->pc[0]?0:pc==c->pc[1]?1:-1;}
static void on_description(int pc,const char *sdp,const char *type,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop))return;
 int t=target(c,pc);size_t n=strlen(sdp);
 if(t<0||n>=SDP_MAX||!n||strcmp(type,t?"answer":"offer")){SAVE(&c->overflow,1);return;}
 event e={.field=t?2:1,.target=t,.sdp_id=t?LOAD(&c->answer_id):0};e.sdp=malloc(n+1);
 if(!e.sdp){SAVE(&c->overflow,1);return;}memcpy(e.sdp,sdp,n+1);if(t&&!c->mesh)vf_sdp_prefer_h264(e.sdp,n+1);if(!push(c,&e))clear_event(&e);
}
static void on_candidate(int pc,const char *cand,const char *mid,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop))return;int t=target(c,pc);
 if(t<0||strlen(cand)>=512||strlen(mid)>=80){SAVE(&c->overflow,1);return;}
 event e={.field=3,.target=t};strcpy(e.mid,mid);strcpy(e.cand,cand);push(c,&e);
}
static void on_ice_state(int pc,rtcIceState state,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop))return;
 console_logf("[rtc] ice target=%d state=%d",target(c,pc),(int)state);
}
static void on_gather_state(int pc,rtcGatheringState state,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop))return;
 console_logf("[rtc] gathering target=%d state=%d",target(c,pc),(int)state);
}
static int candidate_count(const char *s){
 int n=0;while((s=strstr(s,"a=candidate:"))){n++;s+=12;}return n;
}
static void on_state(int pc,rtcState state,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop))return;int t=target(c,pc);if(t<0)return;
 SAVE(&c->st[t],(int)state);console_logf("[rtc] peer=%d state=%d",t,(int)state);
}
static void on_rtp(int id,const char *message,int n,void *ptr){
 call *c=ptr;if(!c||n<=0||LOAD(&c->stop)||!lock(c))return;
 for(unsigned i=0;i<c->nsp;i++){
  speaker *s=&c->sp[i];if(s->id!=id)continue;
  if(!c->mesh&&s->retired)break;
  /* Do not decode an unrequested mesh screenshare audio track. Some peers
   * send audio on both negotiated sections even with no active share. */
  if(c->mesh&&s->source==4&&!c->stream_uid[0])break;
  __atomic_add_fetch(&c->rtp_in,1,__ATOMIC_RELAXED);s->last_inbound=(unsigned)now();
  vf_span b;uint16_t seq;uint32_t ts;
  const unsigned char *raw=(const unsigned char*)message;int pt=n>=2?raw[1]&127:-1;
  if(!s->observed++){console_logf("[rtc] first RTP size=%d version=%d pt=%d opus=%d red=%d",n,n>0?raw[0]>>6:-1,pt,s->pt,s->red_pt);}
  int rc=vf_rtp_audio(raw,(size_t)n,(unsigned)s->pt,s->red_pt,&b,&seq,&ts);
  if(rc!=VF_RTP_OK){
   unsigned *counter=rc==VF_RTP_HEADER?&c->rtp_header:rc==VF_RTP_TYPE?&c->rtp_type:&c->rtp_red;
   __atomic_add_fetch(counter,1,__ATOMIC_RELAXED);__atomic_add_fetch(&c->rtp_rejected,1,__ATOMIC_RELAXED);break;
  }
  if(b.n>PACKET_MAX){__atomic_add_fetch(&c->rtp_size,1,__ATOMIC_RELAXED);__atomic_add_fetch(&c->rtp_rejected,1,__ATOMIC_RELAXED);break;}
  int samples=opus_packet_get_nb_samples(b.p,(opus_int32)b.n,48000);
  if(!vf_voice_samples_valid(samples)){__atomic_add_fetch(&c->rtp_opus,1,__ATOMIC_RELAXED);__atomic_add_fetch(&c->rtp_rejected,1,__ATOMIC_RELAXED);break;}
  if(pt==s->red_pt)__atomic_add_fetch(&c->rtp_red_ok,1,__ATOMIC_RELAXED);
  if(s->started&&(int16_t)(seq-s->next)<0){__atomic_add_fetch(&c->audio_late[s->source==4],1,__ATOMIC_RELAXED);break;}
  unsigned k=0;while(k<s->count&&(int16_t)(s->q[k].seq-seq)<0)k++;
  if(k<s->count&&s->q[k].seq==seq)break;
  unsigned cap=QMAX;
  if(s->count>=cap){__atomic_add_fetch(&c->audio_full[s->source==4],1,__ATOMIC_RELAXED);
   if(k>0){s->count--;memmove(s->q,s->q+1,s->count*sizeof(packet));k--;s->started=0;if(c->mesh)vf_voice_pcm_set(&s->pcm,0);}
   else{if(k>=cap)break;s->count--;}
  }
  memmove(s->q+k+1,s->q+k,(s->count-k)*sizeof(packet));s->count++;
  s->q[k].seq=seq;s->q[k].ts=ts;s->q[k].samples=(unsigned)samples;s->q[k].n=(unsigned)b.n;memcpy(s->q[k].data,b.p,b.n);
  if(c->mesh){
   int share=s->source==4;unsigned buffered=0,trimmed=0;
   for(unsigned q=0;q<s->count;q++)buffered+=s->q[q].samples;
   if(vf_mesh_audio_overdue(buffered,share)){
    while(vf_mesh_audio_trim(buffered,s->count,share)){buffered-=s->q[0].samples;s->count--;memmove(s->q,s->q+1,s->count*sizeof(packet));trimmed++;}
    if(trimmed){s->started=0;vf_voice_pcm_set(&s->pcm,0);__atomic_add_fetch(&c->audio_trim[share],trimmed,__ATOMIC_RELAXED);}
   }
  }
  break;
 }unlock(c);
}
static void speaker_reset(speaker *s){
 s->count=0;s->started=0;s->next=0;s->next_ts=0;s->losses=0;s->last_samples=0;s->observed=0;s->last_inbound=0;vf_voice_pcm_set(&s->pcm,0);
 if(s->dec){opus_decoder_destroy(s->dec);s->dec=NULL;}
}
static void map_speaker(call *c,speaker *s){
 s->uid[0]=0;s->source=0;if(!s->remote_sid[0])return;
 for(unsigned i=0;i<c->remote_n;i++)if(!strcmp(s->remote_sid,c->remote_tracks[i].sid)){snprintf(s->uid,sizeof s->uid,"%s",c->remote_tracks[i].uid);s->source=c->remote_tracks[i].source;return;}
}
static void track_sid(int tr,char *out,size_t cap){
 int need=rtcGetTrackDescription(tr,NULL,0);if(need<=0||need>SDP_MAX)return;
 char *sdp=malloc((size_t)need);if(!sdp)return;
 int rc=rtcGetTrackDescription(tr,sdp,need);
 if(rc>0&&rc<=need)for(const char *p=sdp;(p=strstr(p,"TR_"));p+=3){
  if(p!=sdp&&p[-1]!=' '&&p[-1]!='|'&&p[-1]!=':')continue;
  size_t n=strspn(p,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-");
  if(n>3&&n<cap&&(p[n]==' '||p[n]=='\r'||p[n]=='\n'||p[n]=='|'||p[n]==0)){memcpy(out,p,n);out[n]=0;break;}
 }
 vf_clear(sdp,(size_t)need);free(sdp);
}
static unsigned video_pts(int tr,const char *codec,uint32_t mask[4]){
 int pts[128];int n=rtcGetTrackPayloadTypesForCodec(tr,codec,pts,128);
 if(n<=0||n>128)return 0;
 unsigned count=0;for(int i=0;i<n;i++)if(pts[i]>=0&&pts[i]<128){vf_pt_add(mask,(unsigned)pts[i]);count++;}
 return count;
}
static void video_rtx_pts(int tr,vf_video_pts *pts){
 int need=rtcGetTrackDescription(tr,NULL,0);if(need<=0||need>SDP_MAX)return;
 char *sdp=calloc(1,(size_t)need+1);if(!sdp)return;
 if(rtcGetTrackDescription(tr,sdp,need)>0)vf_rtx_sdp(pts,sdp);
 vf_clear(sdp,(size_t)need+1);free(sdp);
}
/* Log only negotiated numeric codec and payload mappings, never SDP or IDs.
 * Codec IDs: H264=1, VP8=2, VP9=3, H265=4, AV1=5, RTX=6, RED=7. */
static void video_payload_diag(int tr){
 static const char *names[]={"H264","VP8","VP9","H265","AV1","rtx","red"};
 int pts[128];
 for(unsigned c=0;c<sizeof names/sizeof names[0];c++){
  int n=rtcGetTrackPayloadTypesForCodec(tr,names[c],pts,128);
  if(n>0&&n<=128)for(int i=0;i<n;i++)if(pts[i]>=0&&pts[i]<128)console_logf("[video] negotiated codec=%u pt=%d",c+1,pts[i]);
 }
}
static void on_track(int pc,int tr,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop)||target(c,pc)!=1)return;
 vf_video_pts pts={0};unsigned hp=video_pts(tr,"H264",pts.h264),vp=video_pts(tr,"VP8",pts.vp8),v9=video_pts(tr,"VP9",pts.vp9);
 if(hp||vp||v9){
  if(v9)video_rtx_pts(tr,&pts);
  video_payload_diag(tr);
  if(!lock(c))return;
  for(unsigned j=0;j<c->nv;j++)if(c->videos[j].id==tr){unlock(c);return;}
  if(c->nv>=32){unlock(c);return;}unsigned i=c->nv++;c->videos[i].id=tr;c->videos[i].pts=pts;c->videos[i].sid[0]=0;track_sid(tr,c->videos[i].sid,sizeof c->videos[i].sid);int mapped=!!c->videos[i].sid[0];unlock(c);
  int rtcp=rtcChainRtcpReceivingSession(tr),cb=rtcSetMessageCallback(tr,vf_video_packet);
  console_logf("[video] remote track H264=%u VP8=%u VP9=%u sid=%d rtcp=%d callback=%d",hp,vp,v9,mapped,rtcp,cb);return;
 }
 int pt=-1,red=-1;int codecs=rtcGetTrackPayloadTypesForCodec(tr,"opus",&pt,1);if(codecs<=0)video_payload_diag(tr);console_logf("[rtc] inbound track opus=%d pt=%d",codecs,pt);if(codecs<=0||pt<0||pt>127){int other=-1;if(rtcGetTrackPayloadTypesForCodec(tr,"VP8",&other,1)>0)console_logf("[video] unsupported codec VP8");else if(rtcGetTrackPayloadTypesForCodec(tr,"VP9",&other,1)>0)console_logf("[video] unsupported codec VP9");else if(rtcGetTrackPayloadTypesForCodec(tr,"H265",&other,1)>0)console_logf("[video] unsupported codec H265");else if(rtcGetTrackPayloadTypesForCodec(tr,"AV1",&other,1)>0)console_logf("[video] unsupported codec AV1");return;}
 if(rtcGetTrackPayloadTypesForCodec(tr,"red",&red,1)<=0||red<0||red>127||red==pt)red=-1;
 console_logf("[rtc] negotiated audio opus=%d red=%d",pt,red);
 char mid[80]={0},sid[128]={0};
 if(rtcGetTrackMid(tr,mid,sizeof mid)<=0)mid[0]=0;
 track_sid(tr,sid,sizeof sid);
 if(!lock(c))return;
 if(LOAD(&c->stop)){unlock(c);return;}
 for(unsigned j=0;j<c->nsp;j++)if(c->sp[j].id==tr){unlock(c);return;}
 if(c->nsp>=TRACK_MAX){unlock(c);console_logf("[rtc] audio receiver capacity reached");SAVE(&c->overflow,1);return;}
 unsigned i=c->nsp++;speaker *s=&c->sp[i];memset(s,0,sizeof *s);s->id=tr;s->pt=pt;s->red_pt=red;snprintf(s->remote_sid,sizeof s->remote_sid,"%s",sid);snprintf(s->mid,sizeof s->mid,"%s",mid);map_speaker(c,s);SAVE(&c->receiver_dirty,1);
 unlock(c);
 if(rtcChainRtcpReceivingSession(tr)<0||rtcSetMessageCallback(tr,on_rtp)<0)SAVE(&c->overflow,1);
 console_logf("[rtc] audio track received");
}
/* First failure wins. Logs contain only stage and numeric SDK/Opus result. */
static void mesh_fail(call *c,int stage,int rc){
 if(c->mesh){int zero=0;if(__atomic_compare_exchange_n(&c->mesh_failure,&zero,stage,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))console_logf("[p2p] failure stage=%d rc=%d",stage,rc);}
 SAVE(&c->overflow,1);
}
static int voice_speaker_open(call *c){
 int last=-1;
 for(int attempt=0;attempt<4&&!LOAD(&c->stop);attempt++){
  for(int type=0;type<2&&!LOAD(&c->stop);type++){
#ifdef VF_BG_SERVICE
   if(type)break;int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_VOICE,FRAME,48000,SCE_AUDIO_OUT_MODE_MONO);
#else
   int port=sceAudioOutOpenPort(type?SCE_AUDIO_OUT_PORT_TYPE_BGM:SCE_AUDIO_OUT_PORT_TYPE_MAIN,FRAME,48000,SCE_AUDIO_OUT_MODE_MONO);
#endif
   if(port<0){last=port;console_logf("[p2p] speaker attempt=%d type=%d rc=%d",attempt,type,port);continue;}
   int len=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_LEN),rate=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_FREQ);
   console_logf("[p2p] speaker config type=%d len=%d rate=%d",type,len,rate);
   if(len==FRAME&&rate==48000)return port;
   /* Some Vita configurations return zero for both getters despite a valid
      port. Explicitly configure our exact buffer contract before using it.
      Never accept a positive incompatible size/rate or negative SDK result. */
   if(len==0&&rate==0){
    int set=sceAudioOutSetConfig(port,FRAME,48000,SCE_AUDIO_OUT_MODE_MONO);
    int l=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_LEN),r=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_FREQ);
    console_logf("[rtc] speaker reconfig rc=%d len=%d rate=%d",set,l,r);
    if(set>=0&&((l==FRAME&&r==48000)||(l==0&&r==0)))return port;
    last=set<0?set:-1;
   }else last=len<0?len:rate<0?rate:-1;
   sceAudioOutReleasePort(port);
  }
  if(attempt<3)sceKernelDelayThread(100000);
 }
 if(!LOAD(&c->stop))mesh_fail(c,1,last);
 return -1;
}
#ifdef VF_BG_SERVICE
/* VitaSDK 2026.08 supplies this import in libSceAudio_stub.a, but its
 * audioout.h does not declare it. Match the later official header exactly.
 * SceAudio library 0x438BB957, function NID 0x26C82AF2 (also in the
 * pre-2026-09 vita-headers database). Compatible with newer declarations. */
extern int sceAudioOutSetAdopt_forUser(SceAudioOutPortType type, SceBool adopt,
                                      int ramp_length, SceBool wait_for_completion);
/* Adapted from rodingley's 49b8a6b. Never seize the game's MAIN/BGM port. */
static void bg_voice_focus(uint64_t *next){
 uint64_t now_us=sceKernelGetSystemTimeWide();
 if(now_us<*next)return;
 *next=now_us+1000000ULL;
 const SceAudioOutPortType type=SCE_AUDIO_OUT_PORT_TYPE_VOICE;
 int had=sceAudioOutGetAdopt(type);
 if(had==1)return;
 int rc=sceAudioOutSetAdopt_forUser(type,SCE_TRUE,10,SCE_FALSE);
 console_logf("[audio-focus] voice had=%d rc=%d now=%d",had,rc,sceAudioOutGetAdopt(type));
}
#endif
static int rx_worker(SceSize n,void *arg){
 (void)n;call *c=*(call**)arg;
 int port=voice_speaker_open(c);
 if(port<0){console_logf("[rtc] speaker open=%d",port);if(!LOAD(&c->stop))SAVE(&c->overflow,1);return 0;}
 console_logf("[rtc] speaker open=%d",port);SAVE(&c->rx_port,1);
 int16_t pcm[2][FRAME] __attribute__((aligned(64)));int index=0;
 int16_t frame[FRAME];int32_t mix[FRAME],stream_mix[FRAME];
#ifdef VF_BG_SERVICE
 uint64_t focus_next=0;
#endif
 while(!LOAD(&c->stop)){
  memset(mix,0,sizeof mix);memset(stream_mix,0,sizeof stream_mix);int active=0;
  if(lock(c)){
   for(unsigned i=0;i<c->nsp;i++){
    speaker *s=&c->sp[i];
    if(!c->mesh&&s->retired)continue;
    /* Idle tracks need no decoder or concealment work. Unselected screen
     * audio must not retain old packets when the viewer changes. */
    if(s->source==4&&(!c->stream_uid[0]||strcmp(c->stream_uid,s->uid))){s->count=0;s->started=0;vf_voice_pcm_set(&s->pcm,0);if(s->dec){opus_decoder_destroy(s->dec);s->dec=NULL;}continue;}
    if(!s->dec){if(!s->count)continue;int err;s->dec=opus_decoder_create(48000,1,&err);if(!s->dec)continue;}
    if(!s->started){
     if(!c->mesh){unsigned buffered=0;for(unsigned k=0;k<s->count;k++)buffered+=s->q[k].samples;if(!vf_audio_prefill(buffered,s->count,QMAX,s->source==4?3840u:1920u))continue;opus_decoder_ctl(s->dec,OPUS_RESET_STATE);vf_voice_pcm_set(&s->pcm,0);}
     else {unsigned buffered=0;for(unsigned k=0;k<s->count;k++)buffered+=s->q[k].samples;
      if(!vf_audio_prefill(buffered,s->count,QMAX,s->source==4?2880u:1920u))continue;
      opus_decoder_ctl(s->dec,OPUS_RESET_STATE);vf_voice_pcm_set(&s->pcm,0);}
     s->started=1;s->next=s->q[0].seq;s->next_ts=s->q[0].ts;s->last_samples=FRAME;s->losses=0;
    }
    unsigned filled=0;int audible=0;memset(frame,0,sizeof frame);
    while(filled<FRAME){
     unsigned took=vf_voice_pcm_take(&s->pcm,frame+filled,FRAME-filled);filled+=took;if(took)audible=1;
     if(filled==FRAME)break;
     while(s->count&&(int16_t)(s->q[0].seq-s->next)<0){s->count--;memmove(s->q,s->q+1,s->count*sizeof(packet));}
     int got=0;
     if(s->count&&s->q[0].seq==s->next){
      packet *p=&s->q[0];
      if(p->ts!=s->next_ts)opus_decoder_ctl(s->dec,OPUS_RESET_STATE);
      got=opus_decode(s->dec,p->data,p->n,s->pcm.data,VF_OPUS_MAX_SAMPLES,0);
      s->last_samples=p->samples;s->next_ts=p->ts+p->samples;s->next++;
      s->count--;memmove(s->q,s->q+1,s->count*sizeof(packet));s->losses=0;
      if(got>0){__atomic_add_fetch(&c->audio_played[s->source==4],1,__ATOMIC_RELAXED);c->decoded++;__atomic_add_fetch(&received,1,__ATOMIC_RELAXED);}
      else __atomic_add_fetch(&c->rtp_decode,1,__ATOMIC_RELAXED);
     }else if(!s->count){
      __atomic_add_fetch(&c->audio_refill[s->source==4],1,__ATOMIC_RELAXED);s->started=0;opus_decoder_ctl(s->dec,OPUS_RESET_STATE);break;
     }else if(s->losses++<3){
      __atomic_add_fetch(&c->audio_plc[s->source==4],1,__ATOMIC_RELAXED);
      unsigned missing=s->last_samples;
      if(s->count){int gap=(int32_t)(s->q[0].ts-s->next_ts);int delta=(int16_t)(s->q[0].seq-s->next);
       if(delta>0&&gap>0&&vf_voice_samples_valid(gap/delta))missing=(unsigned)(gap/delta);}
      if(!vf_voice_samples_valid((int)missing))missing=FRAME;
      got=opus_decode(s->dec,NULL,0,s->pcm.data,(int)missing,0);s->next++;s->next_ts+=missing;
     }else{__atomic_add_fetch(&c->audio_refill[s->source==4],1,__ATOMIC_RELAXED);s->started=0;opus_decoder_ctl(s->dec,OPUS_RESET_STATE);break;}
     if(got<=0)break;
     vf_voice_pcm_set(&s->pcm,(unsigned)got);
    }
    int stream=s->source==4;
    if(audible&&(stream?(c->stream_uid[0]&&!strcmp(c->stream_uid,s->uid)&&vf_video_stream_gain()>0):!voice_peer_is_muted(s->uid))){if(!stream)active++;int gain=stream?vf_video_stream_gain():vf_native_peer_volume(s->uid),peak=0;for(int j=0;j<FRAME;j++){int v=frame[j];int a=v<0?-v:v;if(a>peak)peak=a;if(stream)stream_mix[j]+=gain_sample(v,gain);else mix[j]+=gain_sample(v,gain);}if(!stream)peer_activity(s->uid,peak>500);}
   }unlock(c);
  }
  int16_t *out=pcm[index++&1];int d=LOAD(&deafened);
  for(int i=0;i<FRAME;i++){int v=d?0:mix[i]/(active>1?active:1)+stream_mix[i];out[i]=(int16_t)gain_sample(v,__atomic_load_n(&g_settings.output_gain,__ATOMIC_RELAXED));}
  if(lock(c)){vf_echo_push(&c->echo,out);unlock(c);}
  
#ifdef VF_BG_SERVICE
   bg_voice_focus(&focus_next);
#endif
   int output_rc=sceAudioOutOutput(port,out);if(output_rc<0){mesh_fail(c,2,output_rc);break;}
 }
 SAVE(&c->rx_port,0);sceAudioOutReleasePort(port);return 0;
}
static void playout_log(call *c){
 console_logf("[rtc] DSP frames echo=%u noise=%u max_us=%u",LOAD(&c->aec_frames),LOAD(&c->ns_frames),LOAD(&c->dsp_max_us));
 for(unsigned i=0;i<2;i++){console_logf("[rtc] playout stream=%u packets=%u late=%u full=%u plc=%u refill=%u",i,LOAD(&c->audio_played[i]),LOAD(&c->audio_late[i]),LOAD(&c->audio_full[i]),LOAD(&c->audio_plc[i]),LOAD(&c->audio_refill[i]));if(c->mesh)console_logf("[p2p] audio latency trim stream=%u packets=%u",i,LOAD(&c->audio_trim[i]));}
}
static int tx_worker(SceSize n,void *arg){
 (void)n;call *c=*(call**)arg;
 int err=0;OpusEncoder *enc=opus_encoder_create(16000,1,OPUS_APPLICATION_VOIP,&err);
 if(!enc){mesh_fail(c,3,err);return 0;}
 opus_encoder_ctl(enc,OPUS_SET_BITRATE(24000));opus_encoder_ctl(enc,OPUS_SET_COMPLEXITY(3));opus_encoder_ctl(enc,OPUS_SET_INBAND_FEC(1));opus_encoder_ctl(enc,OPUS_SET_PACKET_LOSS_PERC(5));
 vf_dsp dsp={0};int dsp_ok=0;int mic=-1,fill=0;uint32_t ts=0;if(!rng(&ts,sizeof ts)){opus_encoder_destroy(enc);mesh_fail(c,4,-1);return 0;}
 SAVE(&c->mesh_tx_ready,1);
 int16_t input[256] __attribute__((aligned(64))),frame[320];unsigned char bytes[PACKET_MAX];
 while(!LOAD(&c->stop)){
  if(LOAD(&muted)||LOAD(&deafened)||vf_native_voice_ptt_blocked()||!LOAD(&media_ready)||(c->mesh&&!LOAD(&c->mesh_want))){
   SAVE(&local_speaking,0);fill=0;
   if(mic>=0){sceAudioInReleasePort(mic);mic=-1;SAVE(&mic_available,0);vf_dsp_close(&dsp);dsp_ok=0;}
   sceKernelDelayThread(20000);continue;
  }
  if(mic<0){settings_apply_mic_source();mic=sceAudioInOpenPort(SCE_AUDIO_IN_PORT_TYPE_VOICE,256,16000,SCE_AUDIO_IN_PARAM_FORMAT_S16_MONO);console_logf("[rtc] mic open=%d",mic);if(mic<0){SAVE(&muted,1);continue;}SAVE(&mic_available,1);opus_encoder_ctl(enc,OPUS_RESET_STATE);dsp_ok=vf_dsp_open(&dsp);console_logf("[rtc] adaptive DSP ready=%d",dsp_ok);}
  int capture=sceAudioInInput(mic,input);if(capture<0){console_logf("[rtc] microphone capture rc=%d",capture);SAVE(&muted,1);continue;}__atomic_add_fetch(&c->captured,1,__ATOMIC_RELAXED);
  for(int i=0;i<256;i++){
   frame[fill++]=input[i];if(fill!=320)continue;fill=0;
   if(LOAD(&c->stop)||LOAD(&muted)||LOAD(&deafened))continue;
   int aec=!!__atomic_load_n(&g_settings.echo_cancel,__ATOMIC_RELAXED),ns=!!__atomic_load_n(&g_settings.noise_reduction,__ATOMIC_RELAXED);
   if(dsp_ok){int16_t far[320]={0};if(aec&&lock(c)){if(c->echo.used>=320)memcpy(far,c->echo.data+VF_ECHO_HISTORY-320,sizeof far);unlock(c);}
    uint64_t start=sceKernelGetProcessTimeWide();vf_dsp_process(&dsp,frame,far,aec,ns);
    unsigned elapsed=(unsigned)(sceKernelGetProcessTimeWide()-start);
    if(elapsed>LOAD(&c->dsp_max_us))SAVE(&c->dsp_max_us,elapsed);
    if(aec)__atomic_add_fetch(&c->aec_frames,1,__ATOMIC_RELAXED);
    if(ns)__atomic_add_fetch(&c->ns_frames,1,__ATOMIC_RELAXED);
   }else if(aec){vf_echo_history snapshot;if(lock(c)){snapshot=c->echo;unlock(c);vf_echo_reduce(&snapshot,frame);}}
   int mic_gain=__atomic_load_n(&g_settings.mic_gain,__ATOMIC_RELAXED);for(int k=0;k<320;k++)frame[k]=(int16_t)gain_sample(frame[k],mic_gain);
   int peak=0;for(int k=0;k<320;k++){int v=frame[k];if(v<0)v=-v;if(v>peak)peak=v;}
   int sensitivity=__atomic_load_n(&g_settings.mic_sensitivity,__ATOMIC_RELAXED);if(sensitivity<0)sensitivity=0;if(sensitivity>100)sensitivity=100;int threshold=160+(100-sensitivity)*16;
   SAVE(&local_speaking,peak>threshold);
   /* Sensitivity drives speaking indication only; denoise must not hard-mute quiet syllables. */
   int z=opus_encode(enc,frame,320,bytes,sizeof bytes);ts+=960;
   if(z>0&&!LOAD(&muted)&&!LOAD(&deafened)&&!vf_native_voice_ptt_blocked()&&(!c->mesh||LOAD(&c->mesh_want))&&rtcSetTrackRtpTimestamp(c->track,ts)>=0&&rtcSendMessage(c->track,(const char*)bytes,z)>=0)__atomic_add_fetch(&c->sent,1,__ATOMIC_RELAXED);
  }
 }
 SAVE(&mic_available,0);SAVE(&local_speaking,0);if(mic>=0)sceAudioInReleasePort(mic);vf_dsp_close(&dsp);opus_encoder_destroy(enc);vf_clear(frame,sizeof frame);vf_clear(input,sizeof input);return 0;
}
static int vf_rtc_send_signal(ws_client *w,unsigned field,const void *data,size_t n){
 if(n>SDP_MAX+512)return 0;
 unsigned char *out=malloc(n+16);if(!out)return 0;
 vf_writer x={out,0,n+16,1};vf_put_bytes(&x,field,data,n);int ok=x.ok&&ws_send_binary(w,out,(int)x.n)>=0;vf_clear(out,n+16);free(out);return ok;
}
static int send_event(ws_client *w,event *e){
 unsigned char *buf=malloc(SDP_MAX+512);if(!buf)return 0;
 vf_writer x={buf,0,SDP_MAX+512,1};
 if(e->field==1||e->field==2){vf_put_text(&x,1,e->field==1?"offer":"answer");vf_put_text(&x,2,e->sdp);if(e->sdp_id)vf_put_num(&x,3,e->sdp_id);}
 else{
  json_t *j=json_pack("{s:s,s:s}","candidate",e->cand,"sdpMid",e->mid);
  char *s=j?json_dumps(j,JSON_COMPACT):NULL;if(j)json_decref(j);if(!s){free(buf);return 0;}
  vf_put_text(&x,1,s);vf_put_num(&x,2,(unsigned)e->target);vf_clear(s,strlen(s));free(s);
 }
 int ok=x.ok&&vf_rtc_send_signal(w,(unsigned)e->field,buf,x.n);
 if(e->field==3)console_logf("[rtc] local candidate target=%d sent=%d",e->target,ok);
 else console_logf("[rtc] local description target=%d candidates=%d sent=%d",e->target,candidate_count(e->sdp),ok);
 vf_clear(buf,SDP_MAX+512);free(buf);return ok;
}
static int url_escape(char *out,size_t cap,const char *in){
 const char *hex="0123456789ABCDEF";size_t n=0;
 for(const unsigned char *p=(const unsigned char*)in;*p;p++){
  unsigned c=*p;int plain=(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~';
  if(n+(plain?1:3)>=cap)return 0;
  if(plain)out[n++]=(char)c;else{out[n++]='%';out[n++]=hex[c>>4];out[n++]=hex[c&15];}
 }out[n]=0;return 1;
}
static void ice_server(call *c,vf_span span){
 vf_pb r={.rest=span};char user[128]="",pass[128]="",urls[8][384];int count=0,k;
 while((k=vf_next(&r))>0)if(r.wire==2){
  if(r.field==1&&count<8&&vf_text(r.bytes,urls[count],sizeof urls[count]))count++;
  else if(r.field==2&&!vf_text(r.bytes,user,sizeof user))return;
  else if(r.field==3&&!vf_text(r.bytes,pass,sizeof pass))return;
 }if(k<0)return;
 char u[384],p[384];if(!url_escape(u,sizeof u,user)||!url_escape(p,sizeof p,pass))return;
 for(int i=0;i<count&&c->ice_n<8;i++){
  const char *s=urls[i],*host=NULL;int turn=0;
  if(!strncmp(s,"stun:",5))host=s+5;else if(!strncmp(s,"turn:",5)){host=s+5;turn=1;}else continue;
  if(!*host||strpbrk(host,"/@#% \\\r\n\t"))continue;
  if(turn&&strstr(host,"?")&&!strstr(host,"?transport=udp"))continue; /* this port uses UDP TURN */
  if(turn&&(!*u||!*p))continue;
  char *dst=c->ice[c->ice_n];int z=turn?snprintf(dst,768,"turn:%s:%s@%s",u,p,host):snprintf(dst,768,"%s",s);
  if(z>0&&z<768){c->ice_ptr[c->ice_n]=dst;c->ice_n++;}
 }
 vf_clear(user,sizeof user);vf_clear(pass,sizeof pass);vf_clear(u,sizeof u);vf_clear(p,sizeof p);vf_clear(urls,sizeof urls);
}
/* All participant and subscription bookkeeping runs on the signaling owner.
 * Never subscribe to our own microphone or to video; never log IDs or tokens. */
static void participant_summary(call *c,vf_span body){
 vf_pb r={.rest=body};int k,state=0,tracks=0,audio=0,video=0,unmuted=0,permission=-1;char identity[160]="",uid[24]="",participant[128]="",connection[129]="";
 while((k=vf_next(&r))>0){
  if(r.field==1&&r.wire==2)vf_text(r.bytes,participant,sizeof participant);
  if(r.field==2&&r.wire==2)vf_text(r.bytes,identity,sizeof identity);
  if(r.field==3&&r.wire==0)state=(int)r.value;
  if(r.field==11&&r.wire==2){vf_pb p={.rest=r.bytes};int z;permission=0;while((z=vf_next(&p))>0)if(p.field==1&&p.wire==0)permission=!!p.value;if(z<0)permission=-1;}
 }
 if(k<0||!participant[0])return;
 int own=c->self_sid[0]&&!strcmp(c->self_sid,participant);
 if(own&&permission>=0&&permission!=c->subscribe_permission){c->subscribe_permission=permission;if(permission){for(unsigned i=0;i<c->remote_n;i++)c->remote_tracks[i].requested=0;c->subscription_dirty=1;}}
 /* Retire obsolete or disconnected remote track entries. */
 if(!own&&lock(c)){
  for(unsigned i=0;i<c->remote_n;){if(!strcmp(c->remote_tracks[i].participant,participant)){
    int found=0;vf_pb p={.rest=body};int z;while(state!=3&&(z=vf_next(&p))>0)if(p.field==4&&p.wire==2){vf_pb t={.rest=p.bytes};while(vf_next(&t)>0)if(t.field==1&&t.wire==2&&t.bytes.n==strlen(c->remote_tracks[i].sid)&&!memcmp(t.bytes.p,c->remote_tracks[i].sid,t.bytes.n))found=1;}
    if(!found){
     for(unsigned j=0;j<c->nsp;j++)if(!strcmp(c->sp[j].remote_sid,c->remote_tracks[i].sid)){speaker_reset(&c->sp[j]);c->sp[j].retired=1;}
     c->remote_tracks[i]=c->remote_tracks[--c->remote_n];c->subscription_dirty=1;continue;
    }
   }i++;
  }unlock(c);
 }
 if(!strncmp(identity,"user_",5)){const char *p=identity+5;size_t len=strspn(p,"0123456789");if(len>0&&len<=20&&p[len]=='_'&&p[len+1]&&strlen(p+len+1)<sizeof connection){memcpy(uid,p,len);uid[len]=0;snprintf(connection,sizeof connection,"%s",p+len+1);}}
 r=(vf_pb){.rest=body};
 while((k=vf_next(&r))>0)if(r.field==4&&r.wire==2){
   vf_pb t={.rest=r.bytes};int z,type=0,mute=0,source=0;char sid[128]="";
   while((z=vf_next(&t))>0){if(t.wire==0&&t.field==2)type=(int)t.value;if(t.wire==0&&t.field==4)mute=!!t.value;if(t.wire==0&&t.field==9)source=(int)t.value;if(t.wire==2&&t.field==1)vf_text(t.bytes,sid,sizeof sid);}
   if(z==0){tracks++;if(type==1&&!mute)video++;if(type==0){audio++;if(!mute)unmuted++;}if((type==0||type==1)&&!own&&state!=3&&sid[0]&&lock(c)){unsigned i=0;while(i<c->remote_n&&strcmp(c->remote_tracks[i].sid,sid))i++;if(i<32){if(i==c->remote_n){c->remote_n++;memset(&c->remote_tracks[i],0,sizeof c->remote_tracks[i]);c->subscription_dirty=1;}c->remote_tracks[i].type=type;c->remote_tracks[i].source=source;c->remote_tracks[i].muted=mute;snprintf(c->remote_tracks[i].sid,128,"%s",sid);snprintf(c->remote_tracks[i].participant,128,"%s",participant);snprintf(c->remote_tracks[i].uid,24,"%s",uid);for(unsigned j=0;j<c->nsp;j++)map_speaker(c,&c->sp[j]);}unlock(c);}}
 }
 if(k==0){if(!own)SAVE(&c->receiver_dirty,1);console_logf("[rtc] participant own=%d state=%d tracks=%d audio=%d video=%d unmuted=%d subscribe=%d",own,state,tracks,audio,video,unmuted,permission);if(!own&&vf_id(uid)&&c->participant)c->participant(c->opaque,uid,connection,state!=3,audio>0&&!unmuted); }
}
static int request_audio_subscriptions(call *c,ws_client *w){
 if(!c->joined||!c->offer_seen||!c->described[1]||c->subscribe_permission==0||LOAD(&deafened))return 1;
 if(!c->subscription_dirty)return 1;
 /* SignalRequest.subscription (6), UpdateSubscription track_sids (1), subscribe (2).
    Send only newly advertised remote audio tracks after subscriber SDP answer. */
 unsigned char b[4608];vf_writer x={b,0,sizeof b,1};unsigned count=0;
 for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==0&&!c->remote_tracks[i].requested){vf_put_text(&x,1,c->remote_tracks[i].sid);count++;}
 if(!count){c->subscription_dirty=0;return 1;}
 vf_put_num(&x,2,1);
 int ok=x.ok&&vf_rtc_send_signal(w,6,b,x.n);vf_clear(b,sizeof b);
 console_logf("[rtc] subscribe audio tracks=%u sent=%d",count,ok);
 if(ok){for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==0)c->remote_tracks[i].requested=1;c->subscription_dirty=0;}
 return ok;
}
/* Only one selected video is subscribed; audio negotiation remains independent. */
static int video_subscription(ws_client *w,const char *sid,int on){
 unsigned char b[256];vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,sid);vf_put_num(&x,2,on);return x.ok&&vf_rtc_send_signal(w,6,b,x.n);
}
static void video_pump(call *c,ws_client *w){
 if(!c->media)return;
 vf_video_item items[VF_VIDEO_MAX];unsigned num=0;char selected[128]="";int tr=-1;vf_video_pts pts={0};
 for(unsigned i=0;i<c->remote_n&&num<VF_VIDEO_MAX;i++)if(c->remote_tracks[i].type==1&&!c->remote_tracks[i].muted){
  vf_video_item *it=&items[num++];memset(it,0,sizeof *it);snprintf(it->sid,sizeof it->sid,"%s",c->remote_tracks[i].sid);snprintf(it->uid,sizeof it->uid,"%s",c->remote_tracks[i].uid);it->source=c->remote_tracks[i].source;
 }
 if(num!=c->last_video_roster){c->last_video_roster=num;console_logf("[video] advertised remote tracks=%u",num);}
 vf_video_roster(items,num);vf_video_selected(selected);
 char stream_uid[24];vf_video_stream_audio_user(stream_uid);if(lock(c)){snprintf(c->stream_uid,sizeof c->stream_uid,"%s",stream_uid);unlock(c);}
 /* Explicitly unsubscribe advertised video not selected even if the server auto-subscribed. */
 for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==1&&!c->remote_tracks[i].requested&&strcmp(c->remote_tracks[i].sid,selected)){if(video_subscription(w,c->remote_tracks[i].sid,0))c->remote_tracks[i].requested=1;}
 if(strcmp(selected,c->viewing)){
  if(c->viewing[0]){
   if(!video_subscription(w,c->viewing,0))return; /* do not start a second subscription on failure */
   console_logf("[video] unsubscribed selected track");
  }
  c->viewing[0]=0;vf_video_track(NULL,-1,NULL);
  if(selected[0]&&c->subscribe_permission!=0&&video_subscription(w,selected,1)){snprintf(c->viewing,sizeof c->viewing,"%s",selected);c->video_quality=c->video_fps=0;c->video_remb_at=0;c->video_remb_track=-1;c->video_remb_bps=0;for(unsigned i=0;i<c->remote_n;i++)if(!strcmp(c->remote_tracks[i].sid,selected))c->remote_tracks[i].requested=1;console_logf("[video] subscribed tracks=%u",1u);}
 }
 if(c->viewing[0]){
  unsigned q=vf_video_quality(),fps=vf_video_fps();if(c->video_quality!=(int)q||c->video_fps!=(int)fps){unsigned char b[256];vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,c->viewing);vf_put_num(&x,3,0);vf_put_num(&x,4,0);vf_put_num(&x,5,vf_view_width(q));vf_put_num(&x,6,q);vf_put_num(&x,7,fps);vf_put_num(&x,8,1);if(x.ok&&vf_rtc_send_signal(w,7,b,x.n)){c->video_quality=(int)q;c->video_fps=(int)fps;console_logf("[video] requested height=%u fps=%u",q,fps);}}
  if(lock(c)){for(unsigned i=0;i<c->nv;i++){if(rtcIsClosed(c->videos[i].id))continue;
   if(now()-c->video_pli>=2000||!c->videos[i].sid[0]){
    char sid[128]="";track_sid(c->videos[i].id,sid,sizeof sid);
    if(*sid){snprintf(c->videos[i].sid,sizeof c->videos[i].sid,"%s",sid);vf_video_pts fresh={0};
     video_pts(c->videos[i].id,"H264",fresh.h264);video_pts(c->videos[i].id,"VP8",fresh.vp8);video_pts(c->videos[i].id,"VP9",fresh.vp9);if(vf_pt_any(fresh.vp9))video_rtx_pts(c->videos[i].id,&fresh);c->videos[i].pts=fresh;}
   }
   if(!strcmp(c->viewing,c->videos[i].sid)){tr=c->videos[i].id;pts=c->videos[i].pts;}
  }unlock(c);}
  char current[128];vf_video_selected(current);if(!strcmp(current,c->viewing))vf_video_track(c->viewing,tr,&pts);
  /* REMB is advisory: it cannot create a lower spatial layer if the publisher
   * has only one encoding. Apply only to the selected video track. */
  unsigned bps=q<=144?150000u:q<=240?350000u:q<=360?(fps<=15?650000u:900000u):q<=480?(fps<=15?800000u:1200000u):fps<=15?1000000u:1300000u;
  if(tr>=0&&!strcmp(current,c->viewing)&&(c->video_remb_track!=tr||c->video_remb_bps!=bps||now()-c->video_remb_at>=5000)){
   int rr=rtcRequestBitrate(tr,bps);c->video_remb_at=now();c->video_remb_track=tr;c->video_remb_bps=bps;
   console_logf("[video] REMB requested_bps=%u rc=%d",bps,rr);
  }
  if(!strcmp(current,c->viewing)&&now()-c->video_pli>=2000){c->video_pli=now();if(vf_video_needs_keyframe()){int rc=tr>=0?rtcRequestKeyframe(tr):-1;console_logf("[video] selected track bound=%d keyframe rc=%d",tr>=0,rc);}}
 }
 int want=vf_video_camera_wanted();
 if(want&&!c->video_requested&&c->remote[0]){
  uint32_t seed[2];if(!rng(seed,sizeof seed))return;
  snprintf(c->video_cid,sizeof c->video_cid,"vf-cam-%08x",seed[0]);c->video_ssrc=seed[1]?seed[1]:2;
  unsigned char b[256],layer[32];vf_writer ly={layer,0,sizeof layer,1};vf_put_num(&ly,1,2);vf_put_num(&ly,2,320);vf_put_num(&ly,3,240);vf_put_num(&ly,4,216000);vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,c->video_cid);vf_put_text(&x,2,"camera");vf_put_num(&x,3,1);vf_put_num(&x,4,320);vf_put_num(&x,5,240);vf_put_num(&x,6,1);vf_put_num(&x,8,1);vf_put_bytes(&x,9,layer,ly.n);
  if(x.ok&&vf_rtc_send_signal(w,4,b,x.n))c->video_requested=1;
 }
 if(c->video_track>=0&&c->video_answered&&rtcIsOpen(c->video_track)&&c->video_sid[0]){
  int m=!want;if(m!=c->video_mute){unsigned char b[160];vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,c->video_sid);vf_put_num(&x,2,m);
   if(m)vf_video_camera_stop();
   if(x.ok&&vf_rtc_send_signal(w,5,b,x.n)){c->video_mute=m;if(!m)vf_video_camera_start(c->video_track);}
  }
 }
}
static int join(call *c,vf_span body,ws_client *w){
 vf_pb r={.rest=body};int k,participant=0;
 c->subscribe_permission=-1;
 /* Parse self first, regardless of wire ordering. */
 while((k=vf_next(&r))>0)if(r.field==2&&r.wire==2){vf_pb p={.rest=r.bytes};int z;while((z=vf_next(&p))>0)if(p.field==1&&p.wire==2)vf_text(p.bytes,c->self_sid,sizeof c->self_sid);if(z<0)return 0;}
 if(k<0||!c->self_sid[0])return 0;
 r=(vf_pb){.rest=body};
 while((k=vf_next(&r))>0){if(r.field==5&&r.wire==2)ice_server(c,r.bytes);if(r.field==2&&r.wire==2&&r.bytes.n){participant=1;participant_summary(c,r.bytes);}if(r.field==3&&r.wire==2)participant_summary(c,r.bytes);}
 console_logf("[rtc] join parsed participant=%d ice=%d parse=%d",participant,c->ice_n,k);
 if(k<0||!participant)return 0;
 int self=vf_rtc_runtime_selftest();console_logf("[rtc] runtime selftest=%d",self);if(self<0)return 0;
 c->rtc_started=1;
 int init=rtc_preloaded?0:vf_rtc_preload_checked();console_logf("[rtc] preload rc=%d",init);if(init<0)return 0;c->rtc_init_ok=1;rtc_preloaded=1;
 rtcConfiguration cfg={0};cfg.iceServers=c->ice_ptr;cfg.iceServersCount=c->ice_n;cfg.certificateType=RTC_CERTIFICATE_ECDSA;cfg.disableAutoNegotiation=true;cfg.forceMediaTransport=true;cfg.mtu=1200;cfg.bindAddress="0.0.0.0";
 for(int i=0;i<2;i++){
  console_logf("[rtc] peer create begin target=%d",i);
  c->pc[i]=rtcCreatePeerConnection(&cfg);console_logf("[rtc] peer create target=%d rc=%d",i,c->pc[i]);if(c->pc[i]<0)return 0;
  rtcSetUserPointer(c->pc[i],c);
  if(rtcSetLocalDescriptionCallback(c->pc[i],on_description)<0||rtcSetLocalCandidateCallback(c->pc[i],on_candidate)<0||rtcSetStateChangeCallback(c->pc[i],on_state)<0||rtcSetIceStateChangeCallback(c->pc[i],on_ice_state)<0||rtcSetGatheringStateChangeCallback(c->pc[i],on_gather_state)<0)return 0;
 }
 if(rtcSetTrackCallback(c->pc[1],on_track)<0)return 0;
 uint32_t seed[4];if(!rng(seed,sizeof seed))return 0;
 c->ssrc=seed[0]?seed[0]:1;snprintf(c->trackid,sizeof c->trackid,"vf-%08x%08x",seed[1],seed[2]);
 /* Add a muted microphone track and wait for the server's acknowledgement before SDP. */
 unsigned char b[128];vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,c->trackid);vf_put_text(&x,2,"microphone");vf_put_num(&x,3,0);vf_put_num(&x,6,1);vf_put_num(&x,8,2);vf_put_num(&x,13,1);
 console_logf("[rtc] join ice_servers=%d",c->ice_n);c->joined=1;
 return x.ok&&vf_rtc_send_signal(w,4,b,x.n);
}
static int publish(call *c,vf_span body){
 vf_pb r={.rest=body};char cid[80]="",sid[128]="";int k;
 while((k=vf_next(&r))>0){if(r.field==1&&r.wire==2&&!vf_text(r.bytes,cid,sizeof cid))return 0; if(r.field==2&&r.wire==2){vf_pb t={.rest=r.bytes};int n;while((n=vf_next(&t))>0)if(t.field==1&&t.wire==2&&!vf_text(t.bytes,sid,sizeof sid))return 0;if(n<0)return 0;}}
 if(k<0)return 0;
 if(c->video_requested&&!strcmp(cid,c->video_cid)){
  if(c->video_track>=0||!*sid)return 1;
  rtcTrackInit v={0};v.direction=RTC_DIRECTION_SENDONLY;v.codec=RTC_CODEC_H264;v.payloadType=102;v.ssrc=c->video_ssrc;v.mid="1";v.name="camera";v.msid="vita";v.trackId=c->video_cid;v.profile="level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f";
  int tr=rtcAddTrackEx(c->pc[0],&v);if(tr<0){console_logf("[video] publish failed rc=%d",tr);return 1;}
  rtcPacketizerInit p={0};p.ssrc=c->video_ssrc;p.cname="vita";p.payloadType=102;p.clockRate=90000;p.nalSeparator=RTC_NAL_SEPARATOR_START_SEQUENCE;p.maxFragmentSize=1100;
  if(rtcSetH264Packetizer(tr,&p)<0||rtcChainRtcpSrReporter(tr)<0||rtcChainRtcpNackResponder(tr,64)<0||rtcSetLocalDescription(c->pc[0],"offer")<0){rtcDeleteTrack(tr);console_logf("[video] publish failed rc=%d",-1);return 1;}
  c->video_track=tr;c->video_mute=1;snprintf(c->video_sid,sizeof c->video_sid,"%s",sid);console_logf("[video] publisher acknowledged");return 1;
 }
 if(strcmp(cid,c->trackid)||c->added)return 1;
 if(!*sid)return 0;strcpy(c->sid,sid);c->last_mute=1;
 rtcTrackInit t={0};t.direction=RTC_DIRECTION_SENDONLY;t.codec=RTC_CODEC_OPUS;t.payloadType=111;t.ssrc=c->ssrc;t.mid="0";t.name="microphone";t.msid="vita";t.trackId=c->trackid;
 c->track=rtcAddTrackEx(c->pc[0],&t);if(c->track<0)return 0;
 rtcPacketizerInit p={0};p.ssrc=c->ssrc;p.cname="vita";p.payloadType=111;p.clockRate=48000;
 uint32_t seed[2];if(!rng(seed,sizeof seed))return 0;p.sequenceNumber=(uint16_t)seed[0];p.timestamp=seed[1];
 if(rtcSetOpusPacketizer(c->track,&p)<0||rtcChainRtcpSrReporter(c->track)<0||rtcSetLocalDescription(c->pc[0],"offer")<0)return 0;
 c->added=1;console_logf("[rtc] publisher track acknowledged");return 1;
}
static int sdp_token_in_section(const char *start,const char *end,const char *token){
 size_t n=strlen(token);if(!n)return 0;
 for(const char *p=start;(size_t)(end-p)>=n;p++){
  if(memcmp(p,token,n))continue;
  if(p>start&&p[-1]!=' '&&p[-1]!=':'&&p[-1]!='|'&&p[-1]!='\t'&&p[-1]!='\n')continue;
  if(p+n==end||p[n]==' '||p[n]=='\r'||p[n]=='\n'||p[n]=='|'||p[n]=='\t')return 1;
 }return 0;
}
static void refresh_audio_receivers(call *c,const char *sdp){
 if(!lock(c))return;
 for(unsigned j=0;j<c->nsp;j++){
  speaker *s=&c->sp[j];char line[96];
  if(!s->mid[0])continue;
  snprintf(line,sizeof line,"a=mid:%s",s->mid);
  const char *section=sdp;
  while((section=strstr(section,"m="))){
   if(section!=sdp&&section[-1]!='\n'){section+=2;continue;}
   const char *end=strstr(section+2,"\nm=");if(!end)end=section+strlen(section);
   if(!strncmp(section,"m=audio ",8)&&sdp_token_in_section(section,end,line)){
    int match=-1;
    for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==0&&sdp_token_in_section(section,end,c->remote_tracks[i].sid)){if(match>=0){match=-2;break;}match=(int)i;}
    if(match>=0){
     const char *sid=c->remote_tracks[match].sid;
     if(s->retired||strcmp(s->remote_sid,sid)){
      speaker_reset(s);snprintf(s->remote_sid,sizeof s->remote_sid,"%s",sid);s->retired=0;map_speaker(c,s);
      console_logf("[rtc] audio receiver rebound");
     }
    }
    break;
   }
   section=end;if(*section)section++;
  }
 }unlock(c);
}
static int desc(call *c,vf_span body,int target){
 if(!c->joined)return 0;char type[16]="";char *sdp=malloc(SDP_MAX);if(!sdp)return 0;*sdp=0;vf_pb r={.rest=body};int k,ok=1;
 uint32_t id=0;
 while((k=vf_next(&r))>0){if(r.wire==2){if(r.field==1&&!vf_text(r.bytes,type,sizeof type))ok=0;if(r.field==2&&!vf_text(r.bytes,sdp,SDP_MAX))ok=0;}else if(r.wire==0&&r.field==3){if(r.value>UINT32_MAX)ok=0;else id=(uint32_t)r.value;}}
 if(target)SAVE(&c->answer_id,id);
 /* No plaintext fallback; SDP must negotiate DTLS and fingerprint verification. */
 if(k<0||!*sdp||strcmp(type,target?"offer":"answer")||!strstr(sdp,"a=fingerprint:sha-256 "))ok=0;
 console_logf("[rtc] remote SDP target=%d candidates=%d",target,candidate_count(sdp));
 console_logf("[rtc] SDP media target=%d audio=%d application=%d video=%d",target,strstr(sdp,"m=audio ")!=NULL,strstr(sdp,"m=application ")!=NULL,strstr(sdp,"m=video ")!=NULL);
 if(ok&&target){int changed=vf_sdp_prefer_h264(sdp,SDP_MAX);console_logf("[video] SDP H264 preference sections=%d",changed);}
 if(ok){int rc=rtcSetRemoteDescription(c->pc[target],sdp,type);ok=rc>=0;console_logf("[rtc] remote SDP apply target=%d rc=%d",target,rc);}
 if(ok&&target){
  if(c->subscriber_sdp){vf_clear(c->subscriber_sdp,SDP_MAX);free(c->subscriber_sdp);}
  c->subscriber_sdp=sdp;sdp=NULL;SAVE(&c->receiver_dirty,1);
 }
 if(ok&&!target&&c->video_track>=0&&strstr(sdp,"m=video "))c->video_answered=1;
 if(sdp){vf_clear(sdp,SDP_MAX);free(sdp);}if(!ok)return 0;c->remote[target]=1;
 for(int i=0;i<c->remote_count;i++)if(c->remote_q[i].field&&c->remote_q[i].target==target){
  event *e=&c->remote_q[i];if(rtcAddRemoteCandidate(c->pc[target],e->cand,e->mid)<0)return 0;e->field=0;
 }
 if(target){c->offer_seen=1;if(rtcSetLocalDescription(c->pc[1],"answer")<0)return 0;}
 console_logf("[rtc] remote description target=%d",target);return 1;
}
static int trickle(call *c,vf_span body){
 vf_pb r={.rest=body};char txt[1024]="";int k,target=0;
 while((k=vf_next(&r))>0){if(r.field==1&&r.wire==2&&!vf_text(r.bytes,txt,sizeof txt))return 0;if(r.field==2&&r.wire==0){if(r.value>1)return 0;target=(int)r.value;}}
 if(k<0)return 0;if(!*txt)return 1;
 json_t *j=json_loads(txt,0,NULL);vf_clear(txt,sizeof txt);if(!j)return 0;
 const char *cand=json_string_value(json_object_get(j,"candidate")),*mid=json_string_value(json_object_get(j,"sdpMid"));
 int ok=1;
 if(cand&&*cand&&strlen(cand)<512&&(!mid||strlen(mid)<80)){
  if(!mid)mid="";
  if(c->remote[target])ok=rtcAddRemoteCandidate(c->pc[target],cand,mid)>=0;
  else{int i=0;while(i<c->remote_count&&c->remote_q[i].field)i++;if(i==EVENT_MAX)ok=0;else{if(i==c->remote_count)c->remote_count++;event *e=&c->remote_q[i];e->field=3;e->target=target;strcpy(e->cand,cand);strcpy(e->mid,mid);}}
 }
 console_logf("[rtc] remote candidate target=%d present=%d rc=%d",target,cand&&*cand,ok);
 json_decref(j);return ok;
}
static int handle(call *c,ws_client *w,const unsigned char *p,size_t n){
 vf_pb r={.rest={p,n}};int k;
 while((k=vf_next(&r))>0){
  if(r.field==18&&r.wire==0&&c->ping_sent&&r.value==c->ping_sent){unsigned long long ms=now()-c->ping_sent;if(ms<=30000)SAVE(&signal_rtt,(int)ms);}
  if(r.wire!=2)continue;
  if(!c->joined||r.field==2||r.field==3||r.field==6||r.field==8)console_logf("[rtc] signal field=%u bytes=%u",r.field,(unsigned)r.bytes.n);
  if(r.field==1&&!c->joined){if(!join(c,r.bytes,w))return 0;}
  else if(r.field==2){if(!desc(c,r.bytes,0))return 0;}
  else if(r.field==3){if(!desc(c,r.bytes,1))return 0;}
  else if(r.field==4){if(!trickle(c,r.bytes))return 0;}
  else if(r.field==5){vf_pb p={.rest=r.bytes};int v;while((v=vf_next(&p))>0)if(p.field==1&&p.wire==2)participant_summary(c,p.bytes);}
  else if(r.field==6){if(!publish(c,r.bytes))return 0;}
  else if(r.field==21||r.field==15){vf_pb t={.rest=r.bytes};int z,code=0;while((z=vf_next(&t))>0)if(t.wire==0&&t.field==2)code=(int)t.value;console_logf("[rtc] subscription event field=%u code=%d",r.field,code);}
  else if(r.field==8){vf_pb l={.rest=r.bytes};int z,legacy=0,reason=0,action=0,has_action=0;
   while((z=vf_next(&l))>0)if(l.wire==0){if(l.field==1)legacy=!!l.value;else if(l.field==2)reason=(int)l.value;else if(l.field==3){action=(int)l.value;has_action=1;}}
   c->server_leave=1;c->leave_retry=z==0&&((has_action&&(action==1||action==2))||(!has_action&&legacy));
   if(reason==1||reason==2||reason==4||reason==5||reason==10)c->leave_retry=0;
   console_logf("[rtc] server leave reason=%d action=%d retry=%d",reason,action,c->leave_retry);return 0;
  }
 }return k==0;
}
static int spawn(call *c,SceUID *t,const char *name,SceKernelThreadEntry f){
#ifdef VF_BG_SERVICE
 *t=sceKernelCreateThread(name,f,f==rx_worker?0x60:0x70,0x20000,0,0,NULL);
#else
 *t=sceKernelCreateThread(name,f,f==rx_worker?0x60:0x70,0x20000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);
#endif
 if(*t<0)return 0;if(sceKernelStartThread(*t,sizeof c,&c)<0){sceKernelDeleteThread(*t);*t=-1;return 0;}return 1;
}
static void stop_thread(SceUID t){if(t>=0){sceKernelWaitThreadEnd(t,NULL,NULL);sceKernelDeleteThread(t);}}
int vf_native_voice_run(ws_client *w,int (*alive)(void *),void (*ready)(void *),void (*participant)(void *,const char *,const char *,int,int),void *opaque){
 if(quarantined){console_logf("[rtc] quarantined; restart required");return -9;}
 call *c=calloc(1,sizeof *c);if(!c)return -1;c->participant=participant;c->opaque=opaque;
 c->pc[0]=c->pc[1]=c->track=c->tx=c->rx=c->video_track=-1;c->mux=sceKernelCreateMutex("vf_rtc",0,0,NULL);if(c->mux<0){free(c);return -1;}
 SAVE(&media_ready,0);SAVE(&muted,1);SAVE(&deafened,1);SAVE(&ptt,0);SAVE(&received,0);SAVE(&signal_rtt,-1);peer_reset();vf_video_begin();rtcInitLogger(RTC_LOG_NONE,NULL);
 console_logf("[rtc] signaling entered");
 char *buf=NULL;size_t cap=0;int result=-2;unsigned long long deadline=now()+45000,last=now(),ping=now(),disconnected_at=0,negotiated_at=0,rx_watch_at=0;unsigned rx_watch_packets=0;int rx_watch_retry=0;
 while(alive(opaque)&&!LOAD(&c->overflow)){
  if(!c->media&&now()>deadline){result=-3;break;}
  if(!c->media&&c->added&&c->remote[0]&&c->remote[1]){if(!negotiated_at)negotiated_at=now();else if(now()-negotiated_at>=10000){console_logf("[rtc] media startup timeout pub=%d sub=%d track=%d",LOAD(&c->st[0]),LOAD(&c->st[1]),c->track>=0&&rtcIsOpen(c->track));result=-3;break;}}
  if(LOAD(&c->st[0])==RTC_FAILED||LOAD(&c->st[1])==RTC_FAILED||LOAD(&c->st[0])==RTC_CLOSED||LOAD(&c->st[1])==RTC_CLOSED){result=-4;break;}
  int disconnected=c->media&&(LOAD(&c->st[0])==RTC_DISCONNECTED||(c->offer_seen&&LOAD(&c->st[1])==RTC_DISCONNECTED));
  if(disconnected){if(!disconnected_at){disconnected_at=now();console_logf("[rtc] temporary disconnect");}if(now()-disconnected_at>=8000){result=-4;break;}}
  else if(disconnected_at){disconnected_at=0;console_logf("[rtc] connection recovered");}
  int binary=0,n=ws_recv_ex(w,&buf,&cap,&binary);
  if(n<0){console_logf("[rtc] ws receive failed rc=%d",n);result=-5;break;}
  if(n>0){if(!c->joined)console_logf("[rtc] ws first signal bytes=%d binary=%d",n,binary);int ok=binary&&handle(c,w,(const unsigned char*)buf,(size_t)n);vf_clear(buf,(size_t)n);if(!ok){result=c->leave_retry?-10:-6;break;}}
  event e;unsigned steps=0;
  while(steps++<EVENT_MAX&&pop(c,&e)){int ok=send_event(w,&e);if(e.field==1||e.field==2)c->described[e.target]=1;clear_event(&e);if(!ok){SAVE(&c->overflow,1);break;}}
  if(c->added&&!c->workers_started&&LOAD(&c->st[0])==RTC_CONNECTED&&rtcIsOpen(c->track)&&(!c->offer_seen||LOAD(&c->st[1])==RTC_CONNECTED)){
   if(!spawn(c,&c->rx,"vf_rtc_rx",rx_worker)||!spawn(c,&c->tx,"vf_rtc_tx",tx_worker)){result=-7;break;}
   c->workers_started=1;
  }
  if(c->workers_started&&!c->media&&LOAD(&c->rx_port)&&LOAD(&c->mesh_tx_ready)&&!LOAD(&c->overflow)&&alive(opaque)){c->media=1;SAVE(&media_ready,1);SAVE(&deafened,0);ready(opaque);console_logf("[rtc] secure media ready");}
  if(c->subscriber_sdp&&__atomic_exchange_n(&c->receiver_dirty,0,__ATOMIC_ACQ_REL))refresh_audio_receivers(c,c->subscriber_sdp);
  if(!request_audio_subscriptions(c,w)){result=-8;break;}
  if(c->media&&!LOAD(&deafened)){
   int expected=0;
   for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==0&&c->remote_tracks[i].source!=4&&!c->remote_tracks[i].muted&&c->remote_tracks[i].requested&&c->subscribe_permission!=0)expected=1;
   unsigned packets=LOAD(&c->rtp_in);
   if(!expected){rx_watch_at=0;rx_watch_retry=0;rx_watch_packets=packets;}
   else if(packets!=rx_watch_packets){rx_watch_packets=packets;rx_watch_at=0;rx_watch_retry=0;}
   else if(!rx_watch_at)rx_watch_at=now();
   else if(!rx_watch_retry&&now()-rx_watch_at>=4000){
    /* Re-request only current audio subscriptions. No new ringing or forced disconnect. */
    for(unsigned i=0;i<c->remote_n;i++)if(c->remote_tracks[i].type==0&&c->remote_tracks[i].source!=4)c->remote_tracks[i].requested=0;
    c->subscription_dirty=1;rx_watch_retry=1;console_logf("[rtc] audio receive stalled; resubscribe");
   }
  }
  video_pump(c,w);
  if(c->media){int m=LOAD(&muted)||LOAD(&deafened);if(m!=c->last_mute){unsigned char b[160];vf_writer x={b,0,sizeof b,1};vf_put_text(&x,1,c->sid);vf_put_num(&x,2,m);if(!x.ok||!vf_rtc_send_signal(w,5,b,x.n)){result=-8;break;}c->last_mute=m;}}
  if(c->media&&now()-last>=5000){last=now();console_logf("[rtc] packets tx=%u rx=%u",LOAD(&c->sent),LOAD(&received));console_logf("[rtc] audio controls mute=%d deaf=%d ptt=%d mic=%d",LOAD(&muted),LOAD(&deafened),vf_native_voice_ptt_blocked(),LOAD(&mic_available));console_logf("[rtc] audio capture=%u inbound=%u rejected=%u",LOAD(&c->captured),LOAD(&c->rtp_in),LOAD(&c->rtp_rejected));console_logf("[rtc] rejects header=%u type=%u red=%u size=%u opus=%u decode=%u red_ok=%u",LOAD(&c->rtp_header),LOAD(&c->rtp_type),LOAD(&c->rtp_red),LOAD(&c->rtp_size),LOAD(&c->rtp_opus),LOAD(&c->rtp_decode),LOAD(&c->rtp_red_ok));}
  if(now()-ping>=5000){ping=now();c->ping_sent=ping;unsigned char b[16];vf_writer x={b,0,sizeof b,1};vf_put_num(&x,14,ping);if(!x.ok||ws_send_binary(w,b,(int)x.n)<0)break;}
  sceKernelDelayThread(10000);
 }
 if(!alive(opaque))result=0;
 else if(LOAD(&c->overflow)&&result==-2)result=-7;
 else if(result==-2)result=-5;
 SAVE(&media_ready,0);SAVE(&signal_rtt,-1);SAVE(&muted,1);SAVE(&deafened,1);SAVE(&c->stop,1);
 vf_video_end();stop_thread(c->tx);stop_thread(c->rx);
 /* End the server session before waiting on local teardown. */
 if(!c->server_leave)vf_rtc_send_signal(w,8,NULL,0);
 if(c->subscriber_sdp){vf_clear(c->subscriber_sdp,SDP_MAX);free(c->subscriber_sdp);c->subscriber_sdp=NULL;}
 /* Disable callbacks, close both peers, then wait for libdatachannel's global cleanup. */
 for(int i=0;i<2;i++)if(c->pc[i]>=0){rtcSetLocalDescriptionCallback(c->pc[i],NULL);rtcSetLocalCandidateCallback(c->pc[i],NULL);rtcSetStateChangeCallback(c->pc[i],NULL);rtcSetIceStateChangeCallback(c->pc[i],NULL);rtcSetGatheringStateChangeCallback(c->pc[i],NULL);rtcSetTrackCallback(c->pc[i],NULL);}
 for(unsigned i=0;i<c->nsp;i++){rtcSetMessageCallback(c->sp[i].id,NULL);rtcDeleteTrack(c->sp[i].id);}
 for(unsigned i=0;i<c->nv;i++){rtcSetMessageCallback(c->videos[i].id,NULL);rtcDeleteTrack(c->videos[i].id);}
 if(c->video_track>=0)rtcDeleteTrack(c->video_track);
 if(c->track>=0)rtcDeleteTrack(c->track);
 for(int i=0;i<2;i++)if(c->pc[i]>=0)rtcDeletePeerConnection(c->pc[i]);
 console_logf("[rtc] packets tx=%u rx=%u",LOAD(&c->sent),LOAD(&received));
 console_logf("[rtc] exit before cleanup result=%d started=%d",result,c->rtc_started);
 /* A failed global preload can leave upstream partly initialized without a valid token.
  * Do not mistake its previously-ready future for successful cleanup. */
 int cleanup=c->rtc_init_ok?vf_rtc_close_session_checked():(c->rtc_started?-6:0);
 console_logf("[rtc] cleanup rc=%d",cleanup);
 if(cleanup<0){quarantined=1;if(buf){vf_clear(buf,cap);free(buf);}console_logf("[rtc] cleanup unconfirmed; restart required");return -9;}
 for(unsigned i=0;i<c->nsp;i++)if(c->sp[i].dec)opus_decoder_destroy(c->sp[i].dec);
 event pending;while(pop(c,&pending))clear_event(&pending);
 for(unsigned i=0;i<EVENT_MAX;i++)clear_event(&c->events[i]);
 if(buf){vf_clear(buf,cap);free(buf);}
 playout_log(c);console_logf("[rtc] transport result=%d tx=%u rx=%u",result,LOAD(&c->sent),LOAD(&received));
 sceKernelDeleteMutex(c->mux);vf_clear(c,sizeof *c);free(c);return result;
}

#ifndef VF_BG_SERVICE
#include "native_mesh.inc"
#endif
