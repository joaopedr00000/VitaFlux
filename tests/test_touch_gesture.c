#include "touch_gesture.h"
#include <assert.h>
int main(void){
 vf_touch_gesture g;vf_touch_begin(&g,100,100,1000);
 assert(!vf_touch_due(&g,1479));assert(vf_touch_due(&g,1480));
 assert(!vf_touch_move(&g,115,110));assert(vf_touch_due(&g,1500));
 assert(!vf_touch_move(&g,121,100));assert(!vf_touch_due(&g,1510));
 assert(!vf_touch_move(&g,100,100));assert(vf_touch_due(&g,1520));
 g.next_attempt=1620;assert(!vf_touch_due(&g,1619));assert(vf_touch_due(&g,1620));
 g.opened=1;assert(!vf_touch_due(&g,2000));
 vf_touch_begin(&g,100,100,2000);assert(!vf_touch_move(&g,119,100));assert(vf_touch_move(&g,120,100));
 vf_touch_begin(&g,100,100,3000);assert(vf_touch_move(&g,140,100));assert(vf_touch_elapsed(&g,2999)==0);
 assert(!vf_touch_release_ready(&g,4000));assert(!vf_touch_release_ready(&g,4054));assert(vf_touch_release_ready(&g,4055));
 return 0;
}
