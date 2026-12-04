#pragma once
#include "video_selection.h"
#include "video_payload.h"
/* Single remote H264/VP8 track; the opt-in camera remains H264. */
enum { VF_CODEC_NONE=0,VF_CODEC_H264=1,VF_CODEC_VP8=2,VF_CODEC_VP9=3 };
void vf_video_begin(void);
void vf_video_mesh_mode(int on);
void vf_video_end(void);
int vf_video_watching(void);
int vf_video_needs_keyframe(void);
unsigned vf_video_quality(void);
int vf_video_stream_gain(void);
void vf_video_stream_audio_user(char uid[24]);
void vf_video_roster(const vf_video_item *items,unsigned n);
void vf_video_selected(char sid[128]);
int vf_video_user_on(const char *uid);
void vf_video_modal_user(const char *uid);
void vf_video_track(const char *sid,int tr,const vf_video_pts *pts);
void vf_video_packet(int tr,const char *p,int n,void *arg);
int vf_video_camera_wanted(void);
int vf_video_camera_active(void);
void vf_video_camera_start(int tr);
void vf_video_camera_stop(void);
void vf_video_modal(void);

void vf_video_snapshot(vf_video_list *out);
void vf_video_modal_sid(const char *sid);
void vf_video_camera_toggle(void);

void vf_video_grid_prepare(const char *sid,int visible);
int vf_video_grid_draw(int self,const char *sid,int x,int y,int w,int h);

unsigned vf_video_fps(void);

void vf_video_cap_init(void);
