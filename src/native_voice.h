#pragma once
#include "tls/ws_client.h"
/* Experimental native LiveKit media backend; all WS operations on its owner. */
int vf_native_voice_run(ws_client *w,int (*alive)(void *),void (*ready)(void *),void (*participant)(void *,const char *,const char *,int,int),void *opaque);
int vf_native_voice_ready(void);
void vf_native_voice_mute(int mute);
int vf_native_voice_muted(void);
void vf_native_voice_deafen(int deaf);
int vf_native_voice_deafened(void);
void vf_native_voice_ptt(int held);
int vf_native_voice_ptt_blocked(void);
unsigned vf_native_voice_received(void);
int vf_native_voice_mic_available(void);
int vf_native_voice_local_speaking(void);

void vf_native_voice_init_controls(void);
int vf_native_voice_ping(void);
int vf_native_peer_volume(const char *uid);
void vf_native_peer_set_volume(const char *uid,int gain);
int vf_native_peer_speaking(const char *uid);

#include <jansson.h>
typedef struct {void *opaque;int (*alive)(void *);void (*ready)(void *);int (*send)(void *,json_t *);json_t *(*recv)(void *);} vf_mesh_io;
int vf_native_mesh_run(const vf_mesh_io *,const char *self,const char *peer,const char *uid,json_t *ice);
