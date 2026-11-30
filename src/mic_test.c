/* Local microphone loopback; independent of LiveKit. */
#include "voice/voice_audio.h"
#include "model/settings.h"
#include "console.h"
#include <psp2/audioin.h>
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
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
 if(mic>=0){int16_t in[256],pcm[1536];while(voice_mic_test_active()){
 int rc=sceAudioInInput(mic,in);if(rc<0){console_logf("[mic-test] input failed=%d",rc);break;}
 int peak=0;for(int i=0;i<256;i++){int v=sample(in[i],g_settings.mic_gain),a=v<0?-v:v;if(a>peak)peak=a;for(int j=0;j<6;j++)pcm[i*6+j]=sample(v,g_settings.output_gain);}
 __atomic_store_n(&level,peak*100/32768,__ATOMIC_RELAXED);if(out>=0&&sceAudioOutOutput(out,pcm)<0)break;
 }}
 if(out>=0)sceAudioOutReleasePort(out);if(mic>=0)sceAudioInReleasePort(mic);
 __atomic_store_n(&level,0,__ATOMIC_RELAXED);__atomic_store_n(&run,0,__ATOMIC_RELEASE);return 0;
}
void voice_mic_test_stop(void){__atomic_store_n(&run,0,__ATOMIC_RELEASE);if(worker>=0){sceKernelWaitThreadEnd(worker,NULL,NULL);sceKernelDeleteThread(worker);worker=-1;}}
int voice_mic_test_start(void){voice_mic_test_stop();worker=sceKernelCreateThread("vf_mic_test",loopback,0x40,0x10000,0,SCE_KERNEL_CPU_MASK_USER_2,NULL);if(worker<0)return -1;__atomic_store_n(&run,1,__ATOMIC_RELEASE);if(sceKernelStartThread(worker,0,NULL)<0){__atomic_store_n(&run,0,__ATOMIC_RELEASE);sceKernelDeleteThread(worker);worker=-1;return -1;}return 0;}
