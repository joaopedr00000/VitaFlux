#pragma once
#include <stdint.h>
#include <string.h>
#define VF_CACHE_CHAT 1
#define VF_CACHE_MEMBERS 2
#define VF_CACHE_FRIENDS 3
#define VF_CACHE_PREFS 4
/* Fixed number of slots per account: collision is a cache miss, never another channel's data. */
static inline unsigned vf_cache_slots(int kind){return kind==VF_CACHE_CHAT?32:kind==VF_CACHE_MEMBERS?16:(kind==VF_CACHE_FRIENDS||kind==VF_CACHE_PREFS)?1:0;}
static inline unsigned vf_cache_slot(int kind,const char *scope){
 uint32_t h=2166136261u;for(const unsigned char *s=(const unsigned char *)scope;*s;s++)h=(h^*s)*16777619u;
 unsigned slots=vf_cache_slots(kind);return slots?h%slots:0;
}
static inline int vf_cache_scope_ok(const char *s){return s&&*s&&strlen(s)<=48&&strspn(s,"0123456789-")==strlen(s);}
static inline int vf_cache_same(int kind,const char *scope,int stored_kind,const char *stored_scope){
 return kind==stored_kind&&vf_cache_slots(kind)&&vf_cache_scope_ok(scope)&&stored_scope&&!strcmp(scope,stored_scope);
}
