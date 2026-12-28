#pragma once
#include <stdint.h>
#include <stddef.h>
/* Versioned IPC. The watchdog never rewrites signed data or reads the vault. */
#define VF_BG_DIR "ux0:data/VitaFlux-bg-v3"
#define VF_BG_REQ VF_BG_DIR "/request.bin"
#define VF_BG_BUSY VF_BG_DIR "/busy"
#define VF_BG_STOP VF_BG_DIR "/stop"
#define VF_BG_STATE VF_BG_DIR "/state.bin"
#define VF_BG_KEEP VF_BG_DIR "/keep"
#define VF_BG_CONTROL VF_BG_DIR "/control.bin"
#define VF_BG_CONTROL_TMP VF_BG_DIR "/control.tmp"
#define VF_BG_KEEP_TMP VF_BG_DIR "/keep.tmp"
#define VF_BG_STATE_TMP VF_BG_DIR "/state.tmp"
#define VF_BG_RESTART_TMP VF_BG_DIR "/restart.tmp"
#define VF_BG_MIC 1u
#define VF_BG_P2P 2u
#define VF_BG_MAGIC 0x56464233u
#define VF_BG_MAX_US 300000000ULL
#define VF_BG_INITIAL_US 30000000ULL
#define VF_BG_GONE_US 4000000ULL
#define VF_BG_RETRY_US 10000000ULL
#define VF_BG_TRIES 6
#define VF_BG_SERVICE_TITLE "VFLX00142"
#define VF_BG_MAIN_TITLE "VFLX00141"
#define VF_BG_MEMORY_KIB 16384
typedef struct {uint64_t issued;uint32_t magic,mic;char me[24],cid[24],peer[24];unsigned char nonce[16],mac[32];} vf_bg_request;
typedef struct {uint64_t tick;uint32_t stage,rx,mic;int32_t rc;unsigned char nonce[16];} vf_bg_state;
typedef struct {uint64_t tick;uint32_t mute,deaf;unsigned char nonce[16],mac[32];} vf_bg_control;
_Static_assert(sizeof(vf_bg_control)==64 && offsetof(vf_bg_control,mac)==32,"control ABI");
_Static_assert(sizeof(vf_bg_request)==136 && offsetof(vf_bg_request,mac)==104,"request ABI");
_Static_assert(sizeof(vf_bg_state)==40,"state ABI");
static inline int vf_bg_same(const void *a,const void *b,size_t n){
 const unsigned char *x=a,*y=b;unsigned diff=0;
 for(size_t i=0;i<n;i++)diff|=x[i]^y[i];
 return diff==0;
}
static inline int vf_bg_lease_live(uint64_t issued,uint64_t now){
 return issued!=0&&now>=issued&&now-issued<VF_BG_MAX_US;
}
/* Prior secure media, same nonce and lease, missing heartbeat, no expiry.
 * Service separately verifies HMAC and peer identity. */
static inline int vf_bg_resume_allowed(const vf_bg_request *r,const vf_bg_state *st,uint64_t busy,uint64_t now){
 return r->magic==VF_BG_MAGIC&&r->mic<=(VF_BG_MIC|VF_BG_P2P)&&r->issued==busy&&vf_bg_lease_live(r->issued,now)&&
  st->stage==3&&st->rc==0&&st->tick>=r->issued&&now>=st->tick&&now-st->tick>=VF_BG_GONE_US&&
  vf_bg_same(st->nonce,r->nonce,sizeof r->nonce);
}
