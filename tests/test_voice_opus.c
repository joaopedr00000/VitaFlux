#include "voice_pcm.h"
#include <opus/opus.h>
#include <assert.h>
int main(void){
 int err=0;OpusEncoder *enc=opus_encoder_create(48000,1,OPUS_APPLICATION_VOIP,&err);assert(enc&&err==OPUS_OK);
 OpusDecoder *dec=opus_decoder_create(48000,1,&err);assert(dec&&err==OPUS_OK);
 int16_t input[2880]={0},out[960];unsigned char pkt[4096];vf_voice_pcm pcm={0};
 const int frames[]={120,240,480,960,1920,2880};
 for(unsigned i=0;i<sizeof frames/sizeof frames[0];i++){
  int n=frames[i],len=opus_encode(enc,input,n,pkt,sizeof pkt);assert(len>0);
  int samples=opus_packet_get_nb_samples(pkt,len,48000);assert(samples==n&&vf_voice_samples_valid(samples));
  int got=opus_decode(dec,pkt,len,pcm.data,VF_OPUS_MAX_SAMPLES,0);assert(got==n);
  vf_voice_pcm_set(&pcm,(unsigned)got);unsigned total=0,taken;
  while((taken=vf_voice_pcm_take(&pcm,out,960))!=0)total+=taken;
  assert(total==(unsigned)n);
 }
 opus_encoder_destroy(enc);opus_decoder_destroy(dec);return 0;
}
