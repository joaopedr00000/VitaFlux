/* Local microphone loopback; independent of LiveKit. */
#include "voice/voice_audio.h"
#include "media/sounds.h"
#include "voice/voice.h"
#include "model/settings.h"
#include "console.h"
#include <psp2/audioin.h>
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include "pcm_resample.h"
#include <math.h>
static volatile int run,level;
static SceUID worker=-1;
int voice_mic_test_active(void){return __atomic_load_n(&run,__ATOMIC_ACQUIRE);}
int voice_mic_test_level(void){return __atomic_load_n(&level,__ATOMIC_RELAXED);}
static int sample(int v,int gain){v=v*gain/100;return v>32767?32767:v< -32768?-32768:v;}
static int loopback(SceSize n,void *arg){
 (void)n;(void)arg;settings_apply_mic_source();
 int mic=sceAudioInOpenPort(SCE_AUDIO_IN_PORT_TYPE_VOICE,256,16000,SCE_AUDIO_IN_PARAM_FORMAT_S16_MONO),out=-1;
 if(mic>=0){out=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,768,48000,SCE_AUDIO_OUT_MODE_STEREO);if(out<0)out=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,768,48000,SCE_AUDIO_OUT_MODE_STEREO);}
 console_logf("[mic-test] ports mic=%d out=%d",mic,out);
 if(mic>=0){int16_t in[256] __attribute__((aligned(64))),buffers[2][1536] __attribute__((aligned(64)));unsigned slot=0;int16_t last=0;int have=0;while(voice_mic_test_active()){int16_t *pcm=buffers[slot++&1];
 int rc=sceAudioInInput(mic,in);if(rc<0){console_logf("[mic-test] input failed=%d",rc);break;}
 int peak=0;for(int i=0;i<256;i++){int v=sample(in[i],g_settings.mic_gain),a=v<0?-v:v;if(a>peak)peak=a;if(!have){last=v;have=1;}for(int j=0;j<3;j++){int16_t y=sample(vf_pcm_interp(last,v,(unsigned)j,3),g_settings.output_gain);pcm[i*6+j*2]=pcm[i*6+j*2+1]=y;}last=v;}
 __atomic_store_n(&level,peak*100/32768,__ATOMIC_RELAXED);if(out>=0&&sceAudioOutOutput(out,pcm)<0)break;
 }}
 if(out>=0)sceAudioOutReleasePort(out);if(mic>=0)sceAudioInReleasePort(mic);
 __atomic_store_n(&level,0,__ATOMIC_RELAXED);__atomic_store_n(&run,0,__ATOMIC_RELEASE);return 0;
}
void voice_mic_test_stop(void){__atomic_store_n(&run,0,__ATOMIC_RELEASE);if(worker>=0){sceKernelWaitThreadEnd(worker,NULL,NULL);sceKernelDeleteThread(worker);worker=-1;}}
int voice_mic_test_start(void){voice_mic_test_stop();worker=sceKernelCreateThread("vf_mic_test",loopback,0x40,0x10000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);if(worker<0)return -1;__atomic_store_n(&run,1,__ATOMIC_RELEASE);if(sceKernelStartThread(worker,0,NULL)<0){__atomic_store_n(&run,0,__ATOMIC_RELEASE);sceKernelDeleteThread(worker);worker=-1;return -1;}return 0;}

/* Independent output test, never starts a call or uses the network. */
static volatile int cue_busy;
static int tone(SceSize n,void *arg){
 (void)n;(void)arg;
 int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,768,48000,SCE_AUDIO_OUT_MODE_STEREO);
 if(port<0)port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,768,48000,SCE_AUDIO_OUT_MODE_STEREO);
 console_logf("[audio-test] port=%d",port);
 if(port>=0){
 int vol[2]={SCE_AUDIO_VOLUME_0DB,SCE_AUDIO_VOLUME_0DB};
 sceAudioOutSetVolume(port,SCE_AUDIO_VOLUME_FLAG_L_CH|SCE_AUDIO_VOLUME_FLAG_R_CH,vol);
 int16_t buffers[2][1536] __attribute__((aligned(64)));unsigned pos=0;
 for(int k=0;k<24;k++){int16_t *pcm=buffers[k&1];
 for(int i=0;i<768;i++,pos++){int16_t s=(int16_t)(sinf(6.28318530718f*440.f*(float)pos/48000.f)*3600.f);pcm[i*2]=pcm[i*2+1]=s;}
 int rc=sceAudioOutOutput(port,pcm);if(rc<0){console_logf("[audio-test] output failed=%d",rc);break;}
 }
 sceAudioOutReleasePort(port);
 }
 __atomic_store_n(&cue_busy,0,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
void voice_audio_cue(int enter){
 if(voice_active()){sounds_play(enter?SOUND_JOIN:SOUND_LEAVE);return;}if(voice_mic_test_active()||__atomic_exchange_n(&cue_busy,1,__ATOMIC_ACQ_REL))return;
 SceUID t=sceKernelCreateThread("vf_audio_test",tone,0x60,0x10000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);
 if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);__atomic_store_n(&cue_busy,0,__ATOMIC_RELEASE);}
}
