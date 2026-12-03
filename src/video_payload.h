#pragma once
#include <stdint.h>
typedef struct {uint32_t h264[4],vp8[4],vp9[4];} vf_video_pts;
static inline void vf_pt_add(uint32_t m[4],unsigned pt){if(pt<128)m[pt/32]|=(uint32_t)1<<(pt%32);}
static inline int vf_pt_has(const uint32_t m[4],unsigned pt){return pt<128&&!!(m[pt/32]&((uint32_t)1<<(pt%32)));}
static inline int vf_pt_any(const uint32_t m[4]){return !!(m[0]|m[1]|m[2]|m[3]);}
