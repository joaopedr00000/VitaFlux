#pragma once
#include <stdint.h>
#define VF_TOUCH_HOLD_MS 480u
#define VF_TOUCH_SLOP 18
typedef struct {int x,y,opened,outside,attempted,contact_id;uint64_t started,next_attempt,release_at;} vf_touch_gesture;
static inline void vf_touch_begin(vf_touch_gesture *g,int x,int y,uint64_t now){
 *g=(vf_touch_gesture){.x=x,.y=y,.started=now,.next_attempt=now+VF_TOUCH_HOLD_MS};
}
static inline uint64_t vf_touch_elapsed(const vf_touch_gesture *g,uint64_t now){return now>=g->started?now-g->started:0;}
static inline int vf_touch_move(vf_touch_gesture *g,int x,int y){
 int dx=x-g->x,dy=y-g->y;
 if(dx>VF_TOUCH_SLOP||dx<-VF_TOUCH_SLOP||dy>VF_TOUCH_SLOP||dy<-VF_TOUCH_SLOP){
  /* A real swipe cancels immediately when far enough; smaller excursions
   * require two samples to avoid a single noisy touch coordinate. */
  if(dx>30||dx<-30||dy>30||dy<-30)return 1;
  return ++g->outside>=2;
 }
 g->outside=0;return 0;
}
static inline int vf_touch_due(const vf_touch_gesture *g,uint64_t now){return !g->opened&&!g->outside&&vf_touch_elapsed(g,now)>=VF_TOUCH_HOLD_MS&&now>=g->next_attempt;}

/* Two consecutive no-contact samples spanning 55ms confirm release. */
static inline int vf_touch_release_ready(vf_touch_gesture *g,uint64_t now){if(!g->release_at){g->release_at=now?now:1;return 0;}return now>=g->release_at&&now-g->release_at>=55;}
