#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/rng.h>
#include <mbedtls/md.h>
#include "auth/tokenstore.h"
#include "fluxer.h"
#include "background_lease.h"
/* Match storage_prepare: create parents in order, accept existing directories only. */
static inline int vf_bg_dir(const char *p){
 SceIoStat st={0};int rc=sceIoGetstat(p,&st);
 if(rc>=0)return SCE_S_ISDIR(st.st_mode)?0:(int)0x80010014u;
 if((unsigned)rc!=0x80010002u)return rc;
 rc=sceIoMkdir(p,0777);
 if(rc<0){int check=sceIoGetstat(p,&st);if(check<0)return rc;}
 rc=sceIoGetstat(p,&st);
 return rc<0?rc:SCE_S_ISDIR(st.st_mode)?0:(int)0x80010014u;
}
static inline int vf_bg_prepare(int *step){
 *step=1;int rc=vf_bg_dir("ux0:data");if(rc<0)return rc;
 *step=2;return vf_bg_dir(VF_BG_DIR);
}
static inline int vf_bg_exists(const char *p){SceIoStat s;return sceIoGetstat(p,&s)>=0;}
static inline int vf_bg_read(const char *p,void *d,size_t n){SceUID f=sceIoOpen(p,SCE_O_RDONLY,0);if(f<0)return 0;int r=sceIoRead(f,d,n);char b;int tail=sceIoRead(f,&b,1);sceIoClose(f);return r==(int)n&&tail==0;}
/* The foreground creates leases. The watchdog republishes the identical
 * signed request only after secure media was established. Match the working vault's ordinary file flags. */
static inline int vf_bg_write_rc(const char *p,const void *d,size_t n,int *op){
 *op=1;SceUID f=sceIoOpen(p,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(f<0)return f;
 *op=2;size_t pos=0;int rc=0;while(pos<n){int r=sceIoWrite(f,(const char*)d+pos,n-pos);if(r<=0){rc=r<0?r:(int)0x80010005u;break;}pos+=(size_t)r;}
 if(rc>=0){*op=3;rc=sceIoSyncByFd(f,0);}
 int cl=sceIoClose(f);
 if(cl<0&&rc>=0){*op=4;return cl;}
 if(*op==3&&(unsigned)rc==0x80010016u&&cl>=0){*op=5;rc=sceIoSync("ux0:",0);}
 return rc<0?rc:0;
}
static inline int vf_bg_write(const char *p,const void *d,size_t n){int op;return vf_bg_write_rc(p,d,n,&op)>=0;}
static inline int vf_bg_publish(const char *tmp,const char *p,const void *d,size_t n){
 if(!vf_bg_write(tmp,d,n)){sceIoRemove(tmp);return 0;}
 sceIoRemove(p);
 if(sceIoRename(tmp,p)<0){sceIoRemove(tmp);return 0;}
 return 1;
}
static inline int vf_bg_busy(void){
 uint64_t issued=0,now=sceKernelGetSystemTimeWide();
 if(vf_bg_read(VF_BG_BUSY,&issued,sizeof issued)&&vf_bg_lease_live(issued,now))return 1;
 vf_bg_state st={0};
 return vf_bg_exists(VF_BG_BUSY)&&vf_bg_read(VF_BG_STATE,&st,sizeof st)&&st.tick>=issued&&st.stage!=5&&now>=st.tick&&now-st.tick<20000000ULL;
}
static inline int vf_bg_stopped(void){SceIoStat st;return (unsigned)sceIoGetstat(VF_BG_STOP,&st)!=0x80010002u;}
static inline int vf_bg_stop(void){unsigned char b=1;int ok=vf_bg_write(VF_BG_STOP,&b,1);sceIoRemove(VF_BG_KEEP);return ok;}
static inline int vf_bg_mac(const vf_bg_request *r,unsigned char out[32]){
 unsigned char key[32]={0};int ok=tokenstore_account_key(r->me,"background-voice-v3",key)&&mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,sizeof key,(const unsigned char*)r,offsetof(vf_bg_request,mac),out)==0;vf_clear(key,sizeof key);return ok;
}
static inline int vf_bg_valid(const vf_bg_request *r,uint64_t now,int resumed){
 if(r->magic!=VF_BG_MAGIC||r->mic>(VF_BG_MIC|VF_BG_P2P)||!memchr(r->me,0,sizeof r->me)||!memchr(r->cid,0,sizeof r->cid)||!memchr(r->peer,0,sizeof r->peer)||!vf_id(r->me)||!vf_id(r->cid)||!vf_id(r->peer)||!strcmp(r->me,r->peer)||!vf_bg_lease_live(r->issued,now)||(!resumed&&now-r->issued>VF_BG_INITIAL_US))return 0;
 unsigned char mac[32];if(!vf_bg_mac(r,mac))return 0;unsigned diff=0;for(unsigned i=0;i<32;i++)diff|=mac[i]^r->mac[i];vf_clear(mac,sizeof mac);return !diff;
}

/* Only the active account can change microphone/deafen intent for this lease. */
static inline int vf_bg_control_key(const char *me,unsigned char key[32]){
 return tokenstore_account_key(me,"background-control-v3",key);
}
static inline int vf_bg_control_mac(const vf_bg_control *ctl,const unsigned char key[32],unsigned char mac[32]){
 return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,32,(const unsigned char*)ctl,offsetof(vf_bg_control,mac),mac)==0;
}
static inline int vf_bg_control_valid(const vf_bg_control *ctl,const vf_bg_request *req,const unsigned char key[32],uint64_t last,uint64_t now){
 if(ctl->mute>1||ctl->deaf>1||ctl->tick<=last||ctl->tick<req->issued||ctl->tick>now||!vf_bg_lease_live(req->issued,now)||!vf_bg_same(ctl->nonce,req->nonce,16))return 0;
 unsigned char mac[32];int ok=vf_bg_control_mac(ctl,key,mac)&&vf_bg_same(ctl->mac,mac,32);vf_clear(mac,sizeof mac);return ok;
}
