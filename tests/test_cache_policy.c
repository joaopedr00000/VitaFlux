#include <assert.h>
#include "cache_policy.h"
int main(void){
 assert(vf_cache_slots(VF_CACHE_CHAT)==32&&vf_cache_slots(VF_CACHE_MEMBERS)==16);
 assert(vf_cache_slot(VF_CACHE_CHAT,"123")<32);
 assert(vf_cache_slot(VF_CACHE_MEMBERS,"123-456")<16);
 assert(vf_cache_scope_ok("123-456"));assert(!vf_cache_scope_ok("../123"));assert(!vf_cache_scope_ok(""));
 assert(vf_cache_same(VF_CACHE_CHAT,"123",VF_CACHE_CHAT,"123"));
 assert(!vf_cache_same(VF_CACHE_CHAT,"123",VF_CACHE_CHAT,"456"));
 assert(!vf_cache_same(VF_CACHE_CHAT,"123",VF_CACHE_MEMBERS,"123"));
 return 0;
}
