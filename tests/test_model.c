#include "fluxer.h"
#include <assert.h>
#include <string.h>
int main(void){
 vf_session s={0};
 assert(vf_secure_endpoint("https://api.fluxer.com/api","https://"));
 assert(vf_secure_endpoint("https://api.fluxer.app","https://"));
 assert(!vf_secure_endpoint("https://api.fluxer.app.evil.example","https://"));
 assert(!vf_secure_endpoint("https://evilfluxer.app","https://"));
 assert(!vf_secure_endpoint("https://fluxer.com.evil.example","https://"));
 assert(!vf_secure_endpoint("https://user@fluxer.com","https://"));
 assert(!vf_secure_endpoint("http://fluxer.com","https://"));
 assert(vf_id("123456789"));assert(!vf_id("123/../"));
 json_t *j=json_loads("{\"endpoints\":{\"api_public\":\"https://api.fluxer.com/api\",\"gateway\":\"wss://gateway.fluxer.com\"}}",0,NULL);assert(vf_discovery(&s,j));json_decref(j);
 j=json_pack("{s:s,s:s}","code","ABCDEF123456","poll_secret","test_secret");assert(vf_handoff(&s,j));json_decref(j);
 j=json_pack("{s:s}","status","pending");assert(vf_poll(&s,j)==0);json_decref(j);
 j=json_pack("{s:s,s:s}","status","completed","token","flx_fixture_123");assert(vf_poll(&s,j)==1);json_decref(j);assert(!s.secret[0]&&vf_token(s.token));
 assert(!vf_token("flx_fixture\r\nInjected"));vf_clear(&s,sizeof s);assert(!s.token[0]);return 0;
}
