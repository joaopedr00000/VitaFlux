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
int discord_get_me(const char *token, const char *cacert_path,
                   discord_user *user) { return -1; }
int discord_ring_call(const char *channel_id,const char *token,const char *cacert_path) { return -1; }
int discord_discover(const char *query,discord_discovery_guild *out,int cap,const char *token,const char *ca) { return -1; }
int discord_send_video(const char *channel_id,const char *file_path,
                       const char *token,const char *cacert_path,
                       discord_upload_progress progress) { return -1; }
int discord_send_file(const char *channel_id, const char *content,
                      const char *file_path, const char *token,
                      const char *cacert_path) { return -1; }
int discord_send_bytes(const char *channel_id, const char *content,
                       const void *data, int len, const char *filename,
                       const char *token, const char *cacert_path) { return -1; }
int discord_react(const char *channel_id, const char *message_id,
                  const char *emoji, bool add, const char *token,
                  const char *cacert_path) { return -1; }
int discord_ack_message(const char *channel_id, const char *message_id,
                        const char *token, const char *cacert_path) { return -1; }
int discord_get_user_profile(const char *user_id, const char *guild_id,
                             const char *token, const char *cacert_path,
                             char *bio, size_t bio_cap, unsigned *accent,
                             discord_profile_extra *extra) { return -1; }
int discord_set_bio(const char *bio, const char *token, const char *cacert_path) { return -1; }
int discord_set_global_name(const char *name, const char *token, const char *cacert_path) { return -1; }
int discord_set_avatar(const char *file_path, const char *token, const char *cacert_path) { return -1; }
int discord_create_poll(const char *channel_id,const char *question,const char answers[][56],int count,int hours,int multi,const char *token,const char *ca) { return -1; }
int discord_poll_vote(const char *channel_id, const char *message_id, int answer_id,
                      const char *token, const char *cacert_path) { return -1; }
int discord_create_forum_post(const char *forum_id, const char *title,
                              const char *content, const char *tag_id,
                              const char *token, const char *cacert_path) { return -1; }
int discord_get_forum_tags(const char *forum_id, char ids[][24], char names[][40],
                           int max, const char *token, const char *cacert_path) { return -1; }
int discord_pin_message(const char *channel_id, const char *message_id, int pin,
                        const char *token, const char *cacert_path) { return -1; }
int discord_get_pins(const char *channel_id, message *out, int max,
                     const char *token, const char *cacert_path) { return -1; }
int discord_get_active_threads(const char *guild_id, const char *parent_id,
                               channel *out, int max, const char *token,
                               const char *cacert_path) { return -1; }
int discord_search_messages(int guild_scope, const char *scope_id, const char *query,
                            message *out, int max, const char *token,
                            const char *cacert_path) { return -1; }
int discord_friend_add(const char *username, const char *token, const char *cacert_path) { return -1; }
int discord_friend_accept(const char *user_id, const char *token, const char *cacert_path) { return -1; }
int discord_friend_remove(const char *user_id, const char *token, const char *cacert_path) { return -1; }
int discord_friend_block(const char *user_id, const char *token, const char *cacert_path) { return -1; }
int discord_set_note(const char *user_id, const char *note,
                     const char *token, const char *cacert_path) { return -1; }
int discord_join_invite(const char *code, const char *token, const char *cacert_path) { return -1; }
int discord_leave_guild(const char *guild_id, const char *token, const char *cacert_path) { return -1; }
int discord_create_group_dm(const char recipients[][24],int count,char *out,size_t cap,const char *token,const char *ca) { return -1; }
int discord_set_guild_muted(const char *guild_id, int muted,
                            const char *token, const char *cacert_path) { return -1; }
int discord_create_invite(const char *channel_id, char *out_code, size_t cap,
                          const char *token, const char *cacert_path) { return -1; }
int discord_kick_member(const char *guild_id, const char *user_id,
                        const char *token, const char *cacert_path) { return -1; }
int discord_ban_member(const char *guild_id, const char *user_id,
                       const char *token, const char *cacert_path) { return -1; }
int discord_timeout_member(const char *guild_id, const char *user_id,
                           const char *iso_until, const char *token, const char *cacert_path) { return -1; }
int discord_member_role(const char *guild_id, const char *user_id, const char *role_id,
                        int add, const char *token, const char *cacert_path) { return -1; }
int discord_create_guild(const char *name, const char *token, const char *cacert_path) { return -1; }
int discord_get_invite(const char *code, discord_invite *out,
                       const char *token, const char *cacert_path) { return -1; }
int discord_create_thread(const char *channel_id, const char *message_id,
                          const char *name, const char *token, const char *cacert_path) { return -1; }
int discord_crosspost(const char *channel_id, const char *message_id,
                      const char *token, const char *cacert_path) { return -1; }
int discord_forward_message(const char *to_channel_id, const char *from_channel_id,
                            const char *message_id, const char *token,
                            const char *cacert_path) { return -1; }
void discord_json_to_message(json_t *m, message *out) {  }
void discord_call_summary(message *out,const char *ended_timestamp,int ended) {  }
void discord_call_participants(message *out,json_t *call) {  }
int gateway_start(const char *token, const char *cacert_path) { return -1; }
void gateway_stop(void) {  }
bool gateway_auth_failed(void) { return false; }
const char * gateway_status(void) { return "REST mode / Gateway pending"; }
void gateway_request_members(const char *guild_id, const char *channel_id) {  }
void gateway_set_status(const char *status) {  }
void gateway_set_custom_status(const char *text) {  }
void gateway_voice_update(const char *guild_id, const char *channel_id) {  }
void gateway_voice_set_muted(int muted) {  }
void gateway_voice_set_flags(int muted,int deafened) {  }
void voice_peer_update(const char *id,const char *channel,int streaming,int video,int muted,int deafened) {  }
int voice_peers(const char *channel,voice_peer *out,int max) { return 0; }
int voice_peer_speaking(const char *id) { return 0; }
int voice_peer_volume(const char *id) { return 0; }
void voice_peer_set_volume(const char *id,int gain) {  }
int voice_ssrc_volume(unsigned ssrc) { return 0; }
int voice_ping_ms(void) { return 0; }
void voice_incoming_update(const char *channel,int ringing) {  }
void voice_call_ring_update(const char *channel,int ringing,int ended) {  }
int voice_incoming(char *channel) { return 0; }
int voice_outgoing_waiting(void) { return 0; }
int voice_accept(const char *channel,const char *token,const char *ca) { return -1; }
int voice_join(const char *guild_id, const char *channel_id,
                const char *token, const char *cacert_path) { return -1; }
void voice_leave(void) {  }
int voice_join_private(const char *channel_id,const char *token,const char *cacert_path) { return -1; }
int voice_media_ready(void) { return 0; }
void voice_set_muted(int muted) {  }
void voice_set_deafened(int deafened) {  }
int voice_deafened(void) { return 0; }
void voice_on_state(const char *channel_id,const char *session_id,const char *user_id) {  }
int voice_active(void) { return 0; }
int voice_connected(void) { return 0; }
const char * voice_channel_id(void) { return ""; }
const char * voice_status(void) { return "Not adapted for Fluxer"; }
void voice_on_server(const char *token, const char *endpoint,
                     const char *session_id, const char *guild_id,
                     const char *channel_id) {  }
int voice_audio_selftest(void) { return 0; }
int voice_audio_start(int udp_fd, unsigned ssrc,
                       const unsigned char secret_key[32], const char *mode,
                       void (*on_speaking)(int on)) { return -1; }
void voice_audio_stop(void) {  }
void voice_audio_set_muted(int muted) {  }
int voice_audio_muted(void) { return 0; }
void voice_audio_ptt_set(int held) {  }
int voice_audio_ptt_blocked(void) { return 0; }
void voice_audio_set_deafened(int deafened) {  }
int voice_audio_deafened(void) { return 0; }
int voice_audio_mic_available(void) { return 0; }
unsigned voice_audio_received(void) { return 0; }
int voice_audio_local_speaking(void) { return 0; }
int voice_audio_remote_speaking(unsigned ssrc) { return 0; }
void voice_audio_cue(int enter) {  }
int voice_mic_test_start(void) { return -1; }
void voice_mic_test_stop(void) {  }
int voice_mic_test_active(void) { return 0; }
int voice_mic_test_level(void) { return 0; }
void voice_audio_set_dave(const voice_dave_hooks *h) {  }
void imagecache_init(const char *cacert_path) {  }
void imagecache_fini(void) {  }
vita2d_texture * imagecache_get_anim(const char *url, long long now_ms) { return NULL; }
void imagecache_pump(void) {  }
void imagecache_pause(bool paused) {  }
void imagecache_frame_begin(void) {  }
bool imagecache_animating(void) { return false; }
bool imagecache_uploaded(void) { return false; }
void imagecache_set_account(const char *id) {  }
unsigned imagecache_disk_bytes(void) { return 0; }
int tokenstore_protection(void) { return TOKENSTORE_ERROR; }
bool tokenstore_change_protection(const char *current,const char *next) { return false; }
bool tokenstore_exists(void) { return false; }
bool tokenstore_open(const char *password, bool create) { return false; }
bool tokenstore_unlocked(void) { return false; }
void tokenstore_lock(void) {  }
bool tokenstore_account_key(const char *id,const char *purpose,unsigned char key[32]) { return false; }
bool tokenstore_save(const char *token) { return false; }
bool tokenstore_save_account(const char *token,const char *name,const char *id,const char *avatar) { return false; }
bool tokenstore_load(char *out, size_t out_cap) { return false; }
void tokenstore_clear(void) {  }
int accounts_load(account_t *out, int max) { return 0; }
bool accounts_add(const char *token, const char *name, const char *id, const char *avatar) { return false; }
bool accounts_remove(const char *id) { return false; }
int privatefile_read(const char *path,const unsigned char key[32],size_t max,unsigned char **out,size_t *n) { return -1; }
bool privatefile_write(const char *path,const unsigned char key[32],const unsigned char *data,size_t n) { return false; }
int audio_player_open(const char *url,const char *name,const char *ca) { return -1; }
int audio_player_visible(void) { return 0; }
void audio_player_close(void) {  }
void audio_player_input(unsigned pressed) {  }
void audio_player_touch(int x,int y,int tap) {  }
void audio_player_draw(void) {  }
void video_play(const char *url, const char *cacert_path) {  }
bool photo_pick(char *out, size_t out_cap) { return false; }
bool camera_capture(unsigned char **out, int *out_len) { return false; }
int record_voice_attachment(unsigned char **data,int *len) { return -1; }
void console_init(vita2d_pgf *font) {  }
void console_set_verbose(int on) {  }
int console_verbose(void) { return 0; }
int console_perf_logging(void) { return 0; }
void console_set_perf_logging(int on) {  }
int console_request_export(void) { return -1; }
int console_request_clear(void) { return -1; }
int console_request_status(void) { return -1; }
void console_draw(void) {  }
