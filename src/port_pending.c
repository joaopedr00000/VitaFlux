#include <stddef.h>
#include <stdbool.h>
#include <jansson.h>
#include "api/discord.h"
#include "gateway/gateway.h"
#include "voice/voice.h"
#include "voice/voice_audio.h"
#include "native_voice.h"
#include "ui/imagecache.h"
#include "auth/tokenstore.h"
#include "auth/privatefile.h"
#include "media/audio_player.h"
#include "media/video_player.h"
#include "ui/photo.h"
#include "ui/camera.h"
#include "media/record.h"
#include "console.h"
#include "model/store.h"
#include "model/settings.h"
#include <stdio.h>
#include <string.h>
const char * discord_user_agent(void) { return "Not adapted for Fluxer"; }
int discord_superprops_json(char *out, size_t cap) { return -1; }
int discord_superprops_b64(char *out, size_t cap) { return -1; }
int discord_auth_preflight(const char *cacert_path, char *fingerprint, size_t fp_cap,
                           char *cookies, size_t ck_cap) { return -1; }
int discord_create_poll(const char *channel_id,const char *question,const char answers[][56],int count,int hours,int multi,const char *token,const char *ca) { return -1; }
int discord_poll_vote(const char *channel_id, const char *message_id, int answer_id,
                      const char *token, const char *cacert_path) { return -1; }
void discord_call_participants(message *out,json_t *call){
 if(!out)return;const char *me=store_me_id();json_t *a=json_object_get(call,"participants");if(!me||!*me||!json_is_array(a))return;
 out->call_participants_known=true;size_t i;json_t *v;json_array_foreach(a,i,v){const char *id=json_string_value(v);if(id&&!strcmp(id,me))out->call_me_participated=true;}
}
void discord_call_summary(message *out,const char *ended_timestamp,int ended){
 if(!out)return;out->call_ended=!!ended;
 if(!ended){snprintf(out->content,sizeof out->content,"%s",TR("started a call.","iniciou uma chamada."));return;}
 SceRtcTick a={0},b={0};
 if(settings_utc_tick(out->timestamp,&a)&&ended_timestamp&&settings_utc_tick(ended_timestamp,&b)&&b.tick>=a.tick){
  unsigned long long min=(b.tick-a.tick)/60000000ULL,h=min/60,m=min%60;char dur[100];
  if(!min)snprintf(dur,sizeof dur,"%s",TR("a few seconds","poucos segundos"));
  else if(h&&m)snprintf(dur,sizeof dur,TR("%llu h and %llu min","%llu h e %llu min"),h,m);
  else if(h)snprintf(dur,sizeof dur,TR("%llu h","%llu h"),h);
  else snprintf(dur,sizeof dur,TR("%llu min","%llu min"),m);
  snprintf(out->content,sizeof out->content,TR("started a call that lasted %s.","iniciou uma chamada que durou %s."),dur);
 }else snprintf(out->content,sizeof out->content,"%s",TR("started a call that ended.","iniciou uma chamada encerrada."));
}
void gateway_voice_update(const char *guild_id, const char *channel_id) {  }
void gateway_voice_set_muted(int muted) {  }
void gateway_voice_set_flags(int muted,int deafened) {  }
int voice_peer_speaking(const char *id) { return vf_native_peer_speaking(id); }
void voice_peer_set_volume(const char *id,int gain) { vf_native_peer_set_volume(id,gain); }
int voice_ssrc_volume(unsigned ssrc) { return 0; }
void voice_call_ring_update(const char *channel,int ringing,int ended) {  }
void voice_on_state(const char *channel_id,const char *session_id,const char *user_id) {  }
void voice_on_server(const char *token, const char *endpoint,
                     const char *session_id, const char *guild_id,
                     const char *channel_id) {  }
int voice_audio_selftest(void) { return -1; }
int voice_audio_start(int udp_fd, unsigned ssrc,
                       const unsigned char secret_key[32], const char *mode,
                       void (*on_speaking)(int on)) { return -1; }
void voice_audio_stop(void) {  }
void voice_audio_set_muted(int muted) { voice_set_muted(muted); }
void voice_audio_ptt_set(int held) { vf_native_voice_ptt(held); }
int voice_audio_ptt_blocked(void) { return vf_native_voice_ptt_blocked(); }
void voice_audio_set_deafened(int deafened) { voice_set_deafened(deafened); }
int voice_audio_mic_available(void) { return vf_native_voice_ready(); }
unsigned voice_audio_received(void) { return vf_native_voice_received(); }
int voice_audio_local_speaking(void) { return vf_native_voice_local_speaking(); }
int voice_audio_remote_speaking(unsigned ssrc) { return 0; }
void console_init(vita2d_pgf *font) {  }
void console_draw(void) {  }
