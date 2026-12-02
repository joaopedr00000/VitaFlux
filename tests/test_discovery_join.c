#include <assert.h>
#include "discovery_join.h"
int main(void){
 char p[100];
 assert(vf_discovery_join_path("123456789012345678",p,sizeof p));
 assert(!strcmp(p,"/v1/discovery/guilds/123456789012345678/join"));
 assert(!vf_discovery_join_path("",p,sizeof p));
 assert(!vf_discovery_join_path("123/../456",p,sizeof p));
 assert(!vf_discovery_join_path("123?x=1",p,sizeof p));
 assert(!vf_discovery_join_path("123456789012345678901",p,sizeof p));
 assert(!vf_discovery_join_path("123",p,5));
 return 0;
}
