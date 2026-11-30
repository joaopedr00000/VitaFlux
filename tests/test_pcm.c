#include "pcm_resample.h"
#include <assert.h>
int main(void){
 const unsigned char mono[]={0,0,0xB8,0x0B,0x48,0xF4};
 assert(vf_pcm_at(mono,3,16000,1,0,48000)==0);
 assert(vf_pcm_at(mono,3,16000,1,1,48000)==1000);
 assert(vf_pcm_at(mono,3,16000,1,2,48000)==2000);
 assert(vf_pcm_at(mono,3,16000,1,3,48000)==3000);
 assert(vf_pcm_at(mono,3,16000,1,4,48000)==1000);
 assert(vf_pcm_at(mono,3,16000,1,5,48000)==-1000);
 assert(vf_pcm_at(mono,3,16000,1,8,48000)==-3000);
 assert(vf_pcm_at(mono,3,16000,1,9,48000)==0);
 const unsigned char stereo[]={0xff,0x7f,0x00,0x80,0xe8,0x03,0xe8,0x03};
 assert(vf_pcm_at(stereo,2,48000,2,0,48000)==0);
 assert(vf_pcm_at(stereo,2,48000,2,1,48000)==1000);
 assert(vf_pcm_interp(-32768,32767,0,3)==-32768);
 assert(vf_pcm_interp(-32768,32767,3,3)==32767);
 return 0;
}
