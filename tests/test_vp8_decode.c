#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <vpx/vp8cx.h>
#include <vpx/vp8dx.h>
#include <vpx/vpx_encoder.h>
#include <vpx/vpx_decoder.h>
#include "video_vp8.h"
/* Encode a real 640x360 fixture, fragment it into RFC7741 RTP payloads,
 * reassemble and decode it with libvpx. Host compatibility, not Vita FPS. */
int main(void){
 vpx_codec_ctx_t enc,dec;vpx_codec_enc_cfg_t cfg;
 assert(vpx_codec_enc_config_default(vpx_codec_vp8_cx(),&cfg,0)==VPX_CODEC_OK);
 cfg.g_w=640;cfg.g_h=360;cfg.g_threads=1;cfg.g_lag_in_frames=0;
 assert(vpx_codec_enc_init(&enc,vpx_codec_vp8_cx(),&cfg,0)==VPX_CODEC_OK);
 vpx_image_t im;assert(vpx_img_alloc(&im,VPX_IMG_FMT_I420,640,360,1));
 for(unsigned k=0;k<3;k++)for(unsigned y=0;y<(k?180u:360u);y++)memset(im.planes[k]+y*im.stride[k],k?128:64,k?320:640);
 assert(vpx_codec_encode(&enc,&im,0,1,VPX_EFLAG_FORCE_KF,VPX_DL_REALTIME)==VPX_CODEC_OK);
 vpx_codec_iter_t it=NULL;const vpx_codec_cx_pkt_t *p;
 vf_h264_au *a=calloc(1,sizeof *a);assert(a);int count=0;
 while((p=vpx_codec_get_cx_data(&enc,&it))){
  if(p->kind!=VPX_CODEC_CX_FRAME_PKT)continue;
  const unsigned char *raw=p->data.frame.buf;size_t n=p->data.frame.sz;assert(n>10&&n<VF_AU_MAX);
  uint16_t seq=65534;
  for(size_t pos=0;pos<n;){unsigned char payload[701];size_t chunk=n-pos>700?700:n-pos;payload[0]=pos?0:0x10;memcpy(payload+1,raw+pos,chunk);int last=pos+chunk==n;
   assert(vf_vp8_push(a,payload,chunk+1,seq++,1,last)==last);pos+=chunk;}
  assert(a->n==n&&!memcmp(a->data,raw,n));unsigned w=0,h=0;assert(vf_vp8_key_size(a->data,a->n,&w,&h)==1&&w==640&&h==360);
  vpx_codec_dec_cfg_t d={.threads=1,.w=w,.h=h};assert(vpx_codec_dec_init(&dec,vpx_codec_vp8_dx(),&d,0)==VPX_CODEC_OK);
  assert(vpx_codec_decode(&dec,a->data,(unsigned)a->n,NULL,0)==VPX_CODEC_OK);
  vpx_codec_iter_t di=NULL;vpx_image_t *out=vpx_codec_get_frame(&dec,&di);assert(out&&out->d_w==640&&out->d_h==360);
  vpx_codec_destroy(&dec);count++;
 }
 assert(count==1);free(a);vpx_img_free(&im);vpx_codec_destroy(&enc);return 0;
}
