#pragma once
#include "tls/ws_client.h"
/* Experimental native LiveKit media backend; all WS operations on its owner. */
int vf_native_voice_run(ws_client *w,int (*alive)(void *),void (*ready)(void *),void *opaque);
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
