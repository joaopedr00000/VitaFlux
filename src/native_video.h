#pragma once
/* One explicitly selected H264 remote track and one opt-in camera per call. */
void vf_video_begin(void);
void vf_video_end(void);
int vf_video_watching(void);
int vf_video_quality(void);
unsigned vf_video_choice(void);
void vf_video_count(unsigned n);
void vf_video_track(int tr,int pt);
void vf_video_packet(int tr,const char *p,int n,void *arg);
int vf_video_camera_wanted(void);
int vf_video_camera_active(void);
void vf_video_camera_start(int tr);
void vf_video_camera_stop(void);
void vf_video_modal(void);
