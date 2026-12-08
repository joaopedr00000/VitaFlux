#include "rtc_signal.h"
#include "voice_pcm.h"
#include "voice_roster.h"
#include <assert.h>
int main(void){
 unsigned char opus[]={0x80,111,0,9,0,0,3,0,0,0,0,1,0xf8,0xff};
 vf_span b;uint16_t seq;uint32_t ts;
 assert(vf_rtp_audio(opus,sizeof opus,111,63,&b,&seq,&ts)==VF_RTP_OK&&seq==9&&ts==768&&b.n==2);
 unsigned char red[]={0x80,63,0,10,0,0,6,0,0,0,0,1,0xef,0,0,2,111,0xaa,0xbb,0xf8,0xff};
 assert(vf_rtp_audio(red,sizeof red,111,63,&b,&seq,&ts)==VF_RTP_OK&&b.n==2&&b.p[0]==0xf8);
 assert(vf_rtp_audio(red,sizeof red,111,-1,&b,&seq,&ts)==VF_RTP_TYPE);
 red[15]=250;assert(vf_rtp_audio(red,sizeof red,111,63,&b,&seq,&ts)==VF_RTP_RED);
 assert(vf_rtp_audio(opus,5,111,63,&b,&seq,&ts)==VF_RTP_HEADER);
 assert(vf_voice_samples_valid(120)&&vf_voice_samples_valid(480)&&vf_voice_samples_valid(960)&&vf_voice_samples_valid(1920)&&vf_voice_samples_valid(5760)&&!vf_voice_samples_valid(961));
 vf_voice_pcm pcm={0};int16_t out[960];for(unsigned i=0;i<1920;i++)pcm.data[i]=(int16_t)i;vf_voice_pcm_set(&pcm,1920);
 assert(vf_voice_pcm_take(&pcm,out,960)==960&&out[959]==959);assert(vf_voice_pcm_take(&pcm,out,960)==960&&out[0]==960&&pcm.count==0);
 vf_voice_pcm_set(&pcm,480);assert(vf_voice_pcm_take(&pcm,out,960)==480&&pcm.count==0);
 static vf_voice_roster ro;vf_roster_update(&ro,"123","1","2","a",0,0,0,0);vf_roster_update(&ro,"123","1","2","b",0,0,1,0);assert(ro.count==2);
 vf_roster_update(&ro,"123","1","","a",0,0,0,0);assert(ro.count==1&&!strcmp(ro.entries[0].conn,"b"));
 vf_roster_update(&ro,"123","1","3","b",0,0,0,0);assert(ro.count==1&&!strcmp(ro.entries[0].channel,"3"));
 vf_roster_update(&ro,"456","2","4","c",0,0,0,0);vf_roster_remove_scope(&ro,"1",NULL);assert(ro.count==1&&!strcmp(ro.entries[0].uid,"456"));
 vf_roster_clear(&ro);assert(!ro.count);
 assert(!vf_stream_prefill(960,1,8));assert(!vf_stream_prefill(1920,2,8));assert(vf_stream_prefill(2880,3,8));assert(vf_stream_prefill(960,8,8));assert(!vf_stream_prefill(0,0,8));
 assert(!vf_mesh_audio_overdue(5760,0)&&vf_mesh_audio_overdue(5761,0));
 assert(!vf_mesh_audio_overdue(9600,1)&&vf_mesh_audio_overdue(9601,1));
 assert(vf_mesh_audio_trim(3840,4,0)&&!vf_mesh_audio_trim(2880,3,0));
 assert(!vf_mesh_audio_trim(5760,1,0)&&vf_mesh_audio_trim(6720,7,1));
 return 0;
}
