#include "call_switch.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 vf_call_switch s={0};vf_call_target a={.guild="1",.channel="2",.me="3",.outgoing=1,.p2p=0},b={.guild="4",.channel="5",.me="3",.outgoing=0,.p2p=1},out={0};
 assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));assert(!vf_switch_take(&s,0,0,&out));
 assert(!vf_switch_take(&s,1,1,&out));
 assert(vf_switch_queue(&s,&b));assert(vf_switch_take(&s,1,0,&out));assert(!strcmp(out.channel,"5")&&!out.outgoing&&out.p2p&&!s.pending);
 assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));vf_switch_cancel(&s);assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));vf_switch_cleanup_failed(&s);assert(!s.pending&&s.blocked&&!vf_switch_queue(&s,&b));
 assert(!vf_call_should_ring(1,1,0));
 assert(!vf_call_should_ring(0,1,1));
 assert(vf_call_should_ring(0,1,0));
 assert(!vf_call_should_ring(0,0,0));
 assert(vf_call_card(0,1,1,0,0)==2);
 assert(vf_call_card(0,0,1,1,1)==2);
 assert(vf_call_card(0,0,1,0,1)==1);
 assert(vf_call_card(1,1,1,0,1)==3);
 assert(!vf_call_ring_event(1,1,1,0,0));
 assert(!vf_call_ring_event(0,0,1,0,0));
 assert(!vf_call_ring_event(0,1,1,1,0));
 assert(!vf_call_ring_event(0,1,1,0,1));
 assert(vf_call_ring_event(0,1,1,0,0));
 puts("call switch queue and invitation policy: PASS");return 0;
}
