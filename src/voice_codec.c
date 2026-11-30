/* Codec-only verification. No microphone, device audio, or network access. */
#include <opus/opus.h>
#include <stdint.h>
#include <stddef.h>
int vf_voice_codec_selftest(void){
 int err=0,rc=-1;
 OpusEncoder *enc=opus_encoder_create(48000,1,OPUS_APPLICATION_VOIP,&err);
 if(!enc||err!=OPUS_OK){if(enc)opus_encoder_destroy(enc);return -1;}
 OpusDecoder *dec=opus_decoder_create(48000,1,&err);
 if(!dec||err!=OPUS_OK){if(dec)opus_decoder_destroy(dec);opus_encoder_destroy(enc);return -2;}
 int16_t in[960],out[960];unsigned char packet[512];
 for(int i=0;i<960;i++)in[i]=(int16_t)(((i%120)-60)*100);
 if(opus_encoder_ctl(enc,OPUS_SET_BITRATE(24000))!=OPUS_OK||
 opus_encoder_ctl(enc,OPUS_SET_COMPLEXITY(3))!=OPUS_OK||
 opus_encoder_ctl(enc,OPUS_SET_INBAND_FEC(1))!=OPUS_OK||
 opus_encoder_ctl(enc,OPUS_SET_PACKET_LOSS_PERC(10))!=OPUS_OK){rc=-3;goto done;}
 for(int i=0;i<5;i++){
  int n=opus_encode(enc,in,960,packet,sizeof packet);
  if(n<=0||opus_decode(dec,packet,n,out,960,0)!=960){rc=-4;goto done;}
 }
 int peak=0;for(int i=0;i<960;i++){int v=out[i];if(v<0)v=-v;if(v>peak)peak=v;}
 if(peak<100||opus_decode(dec,NULL,0,out,960,0)!=960){rc=-5;goto done;}
 rc=0;
done:opus_decoder_destroy(dec);opus_encoder_destroy(enc);return rc;
}
