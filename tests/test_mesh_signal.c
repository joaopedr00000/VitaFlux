#include <assert.h>
#include "mesh_signal.h"
int main(void){
 const char *s="v=0\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:0\r\na=rtpmap:111 opus/48000/2\r\nm=video 9 UDP/TLS/RTP/SAVPF 96\r\na=mid:1\r\na=rtpmap:96 VP8/90000\r\nm=video 9 UDP/TLS/RTP/SAVPF 96\r\na=mid:2\r\na=rtpmap:96 VP8/90000\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:3\r\na=rtpmap:111 opus/48000/2\r\n";
 vf_mesh_line l[4];assert(vf_mesh_layout(s,l)&&l[0].pt==111&&l[1].codec==1&&l[2].codec==1&&!strcmp(l[3].mid,"3"));
 const char *mixed="v=0\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:0\r\na=rtpmap:111 opus/48000/2\r\nm=video 9 UDP/TLS/RTP/SAVPF 96 100 102\r\na=mid:1\r\na=rtpmap:96 VP8/90000\r\na=rtpmap:100 H264/90000\r\na=fmtp:100 packetization-mode=0;profile-level-id=42e01f\r\na=rtpmap:102 H264/90000\r\na=fmtp:102 packetization-mode=1;profile-level-id=42e01f\r\nm=video 9 UDP/TLS/RTP/SAVPF 96 104 106\r\na=mid:2\r\na=rtpmap:104 H264/90000\r\na=fmtp:104 packetization-mode=1;profile-level-id=64001f\r\na=rtpmap:96 VP8/90000\r\na=rtpmap:106 H264/90000\r\na=fmtp:106 profile-level-id=42e01f;packetization-mode=1\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:3\r\na=rtpmap:111 opus/48000/2\r\n";
 assert(vf_mesh_layout(mixed,l)&&l[1].pt==102&&l[1].codec==2&&l[2].pt==106&&l[2].codec==2);
 assert(!vf_mesh_layout("m=audio 9\r\na=mid:0\r\n",l));
 assert(vf_mesh_offerer("a","b")&&!vf_mesh_offerer("b","a"));assert(vf_mesh_conn_ok("abc_123")&&!vf_mesh_conn_ok("a/b"));
 json_t *j=json_pack("{s:s,s:I,s:s}","t","offer","g",(json_int_t)123,"sdp",s);assert(vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i,s:n}","t","ice","g",1,"c");assert(vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i}","t","offer","g",0);assert(!vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i,s:[s]}","t","want","v",1,"sids","TR_peer_microphone");assert(vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i,s:[i]}","t","want","v",1,"sids",42);assert(!vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:I,s:[]}","t","want","v",(json_int_t)INT64_C(9007199254740992),"sids");assert(!vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i,s:[{s:s,s:s}]}","t","tracks","v",1,"tracks","sid","TR_peer_microphone","src","microphone");assert(vf_mesh_signal_ok(j));json_decref(j);
 j=json_pack("{s:s,s:i,s:[{}]}","t","tracks","v",1,"tracks");assert(!vf_mesh_signal_ok(j));json_decref(j);
 assert(vf_mesh_new_generation(0,1,100,101));
 assert(!vf_mesh_new_generation(0,1,101,100));
 assert(!vf_mesh_new_generation(0,1,101,101));
 assert(!vf_mesh_new_generation(1,1,100,101));
 assert(!vf_mesh_new_generation(0,0,0,101));
 json_int_t first=vf_mesh_next_generation(0,99999),second=vf_mesh_next_generation(first,1),third=vf_mesh_next_generation(second,0);
 assert(first>0&&second==first+1&&third==second+1);
 assert(vf_mesh_new_generation(0,1,first,second));
 assert(!vf_mesh_new_generation(0,1,third,second));
 assert(vf_mesh_rejoin_budget(0,0)&&vf_mesh_rejoin_budget(2,1000));
 assert(!vf_mesh_rejoin_budget(3,29999)&&vf_mesh_rejoin_budget(3,30000));
 assert(vf_mesh_retryable_transport(-3)&&vf_mesh_retryable_transport(-4)&&vf_mesh_retryable_transport(-6)&&vf_mesh_retryable_transport(-8));
 assert(!vf_mesh_retryable_transport(0)&&!vf_mesh_retryable_transport(-9)&&!vf_mesh_retryable_transport(-7));
 return 0;
}
