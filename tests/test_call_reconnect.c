#include "call_reconnect.h"
#include <assert.h>
int main(void){
 assert(vf_reconnect_delay(0)==2000 && vf_reconnect_delay(1)==4000);
 assert(vf_reconnect_delay(2)==8000 && vf_reconnect_delay(3)==16000);
 assert(vf_reconnect_delay(4)==30000 && vf_reconnect_delay(100)==30000);
 assert(!vf_rtc_disconnected_expired(10000,0));
 assert(!vf_rtc_disconnected_expired(4999,1));
 assert(vf_rtc_disconnected_expired(5001,1));
 assert(!vf_rtc_disconnected_expired(100,200));
 return 0;
}
