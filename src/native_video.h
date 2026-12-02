#pragma once
#include "video_selection.h"
/* One explicitly selected H264 remote track and one opt-in camera per call. */
void vf_video_begin(void);
void vf_video_end(void);
int vf_video_watching(void);
unsigned vf_video_quality(void);
int vf_video_stream_gain(void);
void vf_video_stream_audio_user(char uid[24]);
void vf_video_roster(const vf_video_item *items,unsigned n);
void vf_video_selected(char sid[128]);
int vf_video_user_on(const char *uid);
void vf_video_modal_user(const char *uid);
void vf_video_track(const char *sid,int tr,int pt);
void vf_video_packet(int tr,const char *p,int n,void *arg);
int vf_video_camera_wanted(void);
int vf_video_camera_active(void);
void vf_video_camera_start(int tr);
void vf_video_camera_stop(void);
void vf_video_modal(void);
