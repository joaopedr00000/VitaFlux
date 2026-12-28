/* Voice-only service: no graphics, video, camera, downloads or uploads. */
#include "native_video.h"
#include <stddef.h>
void theme_apply_all(void){}
void vf_video_begin(void){} void vf_video_end(void){}
void vf_video_roster(const vf_video_item *i,unsigned n){(void)i;(void)n;}
void vf_video_selected(char s[128]){s[0]=0;}
void vf_video_stream_audio_user(char s[24]){s[0]=0;}
int vf_video_stream_gain(void){return 0;}
int vf_video_camera_wanted(void){return 0;}
void vf_video_camera_start(int t){(void)t;} void vf_video_camera_stop(void){}
unsigned vf_video_quality(void){return 144;} unsigned vf_video_fps(void){return 5;}
void vf_video_track(const char *s,int t,const vf_video_pts *p){(void)s;(void)t;(void)p;}
void vf_video_packet(int t,const char *p,int n,void *a){(void)t;(void)p;(void)n;(void)a;}
int vf_video_needs_keyframe(void){return 0;}
int vf_upload_cancelled(void){return 1;} int vf_media_auth(char *o,size_t n){if(o&&n)o[0]=0;return 0;}

void vf_video_mesh_mode(int on){(void)on;}
