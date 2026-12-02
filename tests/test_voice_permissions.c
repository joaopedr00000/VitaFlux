#include <assert.h>
#include "voice_permissions.h"
/* JSON_DECODE_ANY permits the intentional null fixture; keep the denial assertion. */
static json_t *parse(const char *s){json_t *j=json_loads(s,JSON_DECODE_ANY,NULL);assert(j);return j;}
static int check(json_t *g,json_t *m,const char *over){
 json_t *c=json_pack("{s:s,s:s,s:i,s:o}","id","400","guild_id","100","type",2,"permission_overwrites",parse(over));
 assert(c);int n=vf_voice_permission(g,m,c,"100","200","400");json_decref(c);return n;
}
int main(void){
 json_t *g=parse("{\"id\":\"100\",\"owner_id\":\"999\",\"roles\":[{\"id\":\"100\",\"permissions\":\"1049600\"},{\"id\":\"301\",\"permissions\":\"8\"},{\"id\":\"302\",\"permissions\":\"0\"},{\"id\":\"303\",\"permissions\":\"0\"}]}");
 json_t *admin=parse("{\"user\":{\"id\":\"200\"},\"roles\":[\"301\"]}");
 json_t *normal=parse("{\"user\":{\"id\":\"200\"},\"roles\":[\"302\",\"303\"]}");
 const char *locked="[{\"id\":\"100\",\"type\":0,\"deny\":\"1048576\",\"allow\":\"0\"}]";
 assert(check(g,admin,locked)==1);assert(check(g,normal,locked)==0);assert(check(g,normal,"[]")==1);
 assert(check(g,normal,"[{\"id\":\"100\",\"type\":0,\"deny\":\"1048576\",\"allow\":\"0\"},{\"id\":\"302\",\"type\":0,\"deny\":\"0\",\"allow\":\"1048576\"}]")==1);
 assert(check(g,normal,"[{\"id\":\"302\",\"type\":0,\"deny\":\"1048576\",\"allow\":\"0\"},{\"id\":\"303\",\"type\":0,\"deny\":\"0\",\"allow\":\"1048576\"}]")==1);
 assert(check(g,normal,"[{\"id\":\"302\",\"type\":0,\"deny\":\"0\",\"allow\":\"1048576\"},{\"id\":\"200\",\"type\":1,\"deny\":\"1048576\",\"allow\":\"0\"}]")==0);
 assert(check(g,normal,"[{\"id\":\"100\",\"type\":0,\"deny\":\"1048576\",\"allow\":\"0\"},{\"id\":\"200\",\"type\":1,\"deny\":\"0\",\"allow\":\"1048576\"}]")==1);
 assert(check(g,normal,"[{\"id\":\"100\",\"type\":0,\"deny\":\"1024\",\"allow\":\"0\"}]")==0);
 assert(check(g,normal,"null")==-1);
 json_object_set_new(g,"owner_id",json_string("200"));assert(check(g,NULL,locked)==1);
 uint64_t bits=0;json_t *v=json_string("18446744073709551615");assert(vf_perm_mask(v,&bits)&&bits==UINT64_MAX);json_decref(v);
 v=json_string("18446744073709551616");assert(!vf_perm_mask(v,&bits));json_decref(v);
 json_decref(g);json_decref(admin);json_decref(normal);return 0;
}
