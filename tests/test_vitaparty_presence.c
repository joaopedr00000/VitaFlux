#include "vitaparty_presence.h"
#include <assert.h>
#include <stddef.h>
int main(void){
 _Static_assert(sizeof(vp_presence)==32,"shared VitaParty ABI");
 _Static_assert(offsetof(vp_presence,time)==0&&offsetof(vp_presence,magic)==8&&offsetof(vp_presence,state)==12&&offsetof(vp_presence,rc)==16,"ABI offsets");
 vp_presence p={.time=100,.magic=VP_MAGIC,.state=2};
 assert(vp_presence_valid(&p,101));assert(!vp_presence_valid(&p,99));assert(!vp_presence_valid(&p,100+VP_FRESH_US));
 p.state=0;assert(!vp_presence_valid(&p,101));p.state=1;assert(vp_presence_valid(&p,101));
 p.magic=0;assert(!vp_presence_valid(&p,101));
 assert(vp_owner(1,1)==0&&vp_owner(0,1)==VP_FLUXER&&vp_owner(1,0)==VP_DISCORD&&vp_owner(0,0)==VP_BASELINE);
 return 0;
}
