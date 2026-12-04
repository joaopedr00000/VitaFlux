#ifndef VF_CALL_SWITCH_H
#define VF_CALL_SWITCH_H
#include <string.h>
typedef struct {char guild[24],channel[24],me[24];int outgoing,p2p;} vf_call_target;
typedef struct {vf_call_target next;int pending,blocked;} vf_call_switch;
/* Caller owns gateway mutex. Latest explicit destination wins. */
static inline void vf_switch_cancel(vf_call_switch *s){memset(&s->next,0,sizeof s->next);s->pending=0;}
static inline int vf_switch_queue(vf_call_switch *s,const vf_call_target *t){if(s->blocked)return 0;s->next=*t;s->pending=1;return 1;}
static inline void vf_switch_cleanup_failed(vf_call_switch *s){vf_switch_cancel(s);s->blocked=1;}
static inline int vf_switch_take(vf_call_switch *s,int idle,int worker_busy,vf_call_target *out){
 if(!s->pending||s->blocked||!idle||worker_busy)return 0;
 *out=s->next;vf_switch_cancel(s);return 1;
}
static inline int vf_call_should_ring(int guild,int outgoing,int existing){return !guild&&outgoing&&!existing;}
static inline int vf_call_card(int active,int consent,int ringing,int ignored,int existing){
 return active?3:consent?2:ringing&&!ignored?1:existing?2:0;
}
static inline int vf_call_ring_event(int guild,int has_list,int ringing,int active,int ignored){
 return !guild&&has_list&&ringing&&!active&&!ignored;
}
#endif
