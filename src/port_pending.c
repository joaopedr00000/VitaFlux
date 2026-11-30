#include <stddef.h>
#include <stdbool.h>
#include <jansson.h>
#include "api/discord.h"
#include "gateway/gateway.h"
#include "voice/voice.h"
#include "voice/voice_audio.h"
#include "ui/imagecache.h"
#include "auth/tokenstore.h"
#include "auth/privatefile.h"
#include "media/audio_player.h"
#include "media/video_player.h"
#include "ui/photo.h"
#include "ui/camera.h"
#include "media/record.h"
#include "console.h"
const char * discord_user_agent(void) { return "Not adapted for Fluxer"; }
int discord_superprops_json(char *out, size_t cap) { return -1; }
int discord_superprops_b64(char *out, size_t cap) { return -1; }
int discord_auth_preflight(const char *cacert_path, char *fingerprint, size_t fp_cap,
                           char *cookies, size_t ck_cap) { return -1; }
int discord_create_poll(const char *channel_id,const char *question,const char answers[][56],int count,int hours,int multi,const char *token,const char *ca) { return -1; }
int discord_poll_vote(const char *channel_id, const char *message_id, int answer_id,
                      const char *token, const char *cacert_path) { return -1; }
void discord_call_summary(message *out,const char *ended_timestamp,int ended) {  }
void discord_call_participants(message *out,json_t *call) {  }
void gateway_voice_update(const char *guild_id, const char *channel_id) {  }
void gateway_voice_set_muted(int muted) {  }
void gateway_voice_set_flags(int muted,int deafened) {  }
int voice_peer_speaking(const char *id) { return 0; }
void voice_peer_set_volume(const char *id,int gain) {  }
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
void voice_audio_set_muted(int muted) {  }
void voice_audio_ptt_set(int held) {  }
int voice_audio_ptt_blocked(void) { return 0; }
void voice_audio_set_deafened(int deafened) {  }
int voice_audio_mic_available(void) { return 0; }
unsigned voice_audio_received(void) { return 0; }
int voice_audio_local_speaking(void) { return 0; }
int voice_audio_remote_speaking(unsigned ssrc) { return 0; }
void console_init(vita2d_pgf *font) {  }
void console_set_verbose(int on) {  }
int console_verbose(void) { return 0; }
int console_perf_logging(void) { return 0; }
void console_set_perf_logging(int on) {  }
int console_request_export(void) { return -1; }
int console_request_clear(void) { return -1; }
int console_request_status(void) { return -1; }
void console_draw(void) {  }
