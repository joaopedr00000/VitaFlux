#include "call_switch.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 vf_call_switch s={0};vf_call_target a={"1","2","3",1},b={"4","5","3",0},out={0};
 assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));assert(!vf_switch_take(&s,0,0,&out));
 assert(!vf_switch_take(&s,1,1,&out));
 assert(vf_switch_queue(&s,&b));assert(vf_switch_take(&s,1,0,&out));assert(!strcmp(out.channel,"5")&&!out.outgoing&&!s.pending);
 assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));vf_switch_cancel(&s);assert(!vf_switch_take(&s,1,0,&out));
 assert(vf_switch_queue(&s,&a));vf_switch_cleanup_failed(&s);assert(!s.pending&&s.blocked&&!vf_switch_queue(&s,&b));
 puts("call switch queue: PASS");return 0;
}
