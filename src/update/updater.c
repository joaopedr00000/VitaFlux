/* Discord startup updater. MIT; independent implementation of the native
 * staged-update pattern tested by VitaPlus. No account credentials are used.
 * Direct updates require unchanged ancillary resources; incompatible packages
 * are retained for manual VPK installation, never promoted while running. */
#include "update/updater.h"
#include "tls/https_get.h"
#include "net_common.h"
#include "console.h"
#include <jansson.h>
#include <mbedtls/sha256.h>
#include <mbedtls/pk.h>
#include <psa/crypto.h>
#include <zlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include "instance_build.h"
#define ROOT "ux0:data/VitaFlux/updates"
#define TX ROOT "/transaction"
#define JOURNAL TX "/pending"
#define APPLY TX "/apply-requested"
#define FAILED ROOT "/update-failed.txt"
#define MAIN "ux0:app/" APP_TITLEID
#define API "https://api.github.com/repos/joaopedr00000/VitaFlux/releases?per_page=20"
#define BASE "https://github.com/joaopedr00000/VitaFlux/releases/download/"
#define LIMIT (24u*1024u*1024u)
#define EXPANDED_LIMIT (64u*1024u*1024u)
#define MAGIC 0x56445531u
#define ASSET "VitaFlux.vpk"

static const char *const live[2]={MAIN "/sce_sys/param.sfo",MAIN "/eboot.bin"};
static const char *const stage[4]={TX "/old-sfo",TX "/old-exe",TX "/new-sfo",TX "/new-exe"};
static const char *const resources[]={
 "sce_sys/param.sfo",
 "eboot.bin",
 "sce_sys/icon0.png",
 "sce_sys/pic0.png",
 "sce_sys/livearea/contents/bg.png",
 "sce_sys/livearea/contents/startup.png",
 "sce_sys/livearea/contents/template.xml",
 "data/brand/home.png",
 "data/cacert.pem",
 "data/icons/phosphor.bin",
 "data/licenses/Phosphor-Core.txt",
 "data/sounds/mute.pcm",
 "data/sounds/unmute.pcm",
 "data/sounds/message.pcm",
 "data/sounds/join.pcm",
 "data/sounds/leave.pcm",
 "data/sounds/ring.pcm",
 "data/sounds/ringback.pcm",
 "data/fonts/Inter-Regular.ttf",
 "data/fonts/Inter-SemiBold.ttf",
 "data/emoji_atlas.png",
 "data/upstream-license.txt",
 "data/CREDITS.txt",
 "data/licenses/Phosphor.txt",
 "data/licenses/NanoSVG.txt",
 "data/licenses/libdatachannel.txt",
 "data/licenses/libjuice.txt",
 "data/licenses/libsrtp.txt",
 "data/licenses/usrsctp.txt",
 "data/licenses/mbedtls.txt"
};
#define NRES (sizeof resources/sizeof resources[0])
typedef struct {uint32_t magic,size[4];unsigned char sha[4][32];char version[6];} Transaction;
static int state,progress,cancelled,blocked;
static bool verify_staged(const Transaction *j);
static char ca_path[256];
static void publish(update_state s){__atomic_store_n(&state,s,__ATOMIC_RELEASE);}
static bool cancel_requested(void){return __atomic_load_n(&cancelled,__ATOMIC_ACQUIRE)!=0;}
static uint16_t le16(const unsigned char *p){return p[0]|(uint16_t)p[1]<<8;}
static uint32_t le32(const unsigned char *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static bool version_ok(const char *s){return s&&strlen(s)==5&&s[2]=='.'&&s[0]>='0'&&s[0]<='9'&&s[1]>='0'&&s[1]<='9'&&s[3]>='0'&&s[3]<='9'&&s[4]>='0'&&s[4]<='9';}
static bool tag_version(const char *s,char v[6]){
 if(!s||*s++!='v')return false;
 unsigned a=0,b=0;int n=0;
 while(*s>='0'&&*s<='9'){if(++n>2)return false;a=a*10+*s++-'0';}
 if(!n||*s++!='.')return false;n=0;
 while(*s>='0'&&*s<='9'){if(++n>2)return false;b=b*10+*s++-'0';}
 if(!n||*s||a>99||b>99)return false;
 snprintf(v,6,"%02u.%02u",a,b);return true;
}
static bool exists(const char *p){struct stat st;return stat(p,&st)==0;}
static bool is_missing(const char *p){struct stat st;return stat(p,&st)<0&&errno==ENOENT;}
static bool get_hash(const char *p,unsigned char hash[32],uint32_t *size){
 FILE *f=fopen(p,"rb");if(!f)return false;
 unsigned char buf[8192];uint32_t total=0;size_t n;bool ok=true;
 mbedtls_sha256_context c;mbedtls_sha256_init(&c);ok=mbedtls_sha256_starts(&c,0)==0;
 while(ok&&(n=fread(buf,1,sizeof buf,f))>0){if(n>LIMIT-total){ok=false;break;}total+=(uint32_t)n;ok=mbedtls_sha256_update(&c,buf,n)==0;}
 ok=ok&&!ferror(f)&&total>0&&mbedtls_sha256_finish(&c,hash)==0;
 mbedtls_sha256_free(&c);fclose(f);if(size)*size=total;return ok;
}
static bool matches(const char *p,const Transaction *j,int i){
 unsigned char h[32];uint32_t n;return get_hash(p,h,&n)&&n==j->size[i]&&!memcmp(h,j->sha[i],32);
}
static bool write_new(const char *p,const void *data,size_t n){
 int fd=open(p,O_WRONLY|O_CREAT|O_EXCL,0666);if(fd<0)return false;
 FILE *f=fdopen(fd,"wb");if(!f){close(fd);unlink(p);return false;}
 bool ok=fwrite(data,1,n,f)==n;if(fclose(f))ok=false;if(!ok)unlink(p);return ok;
}
static bool copy_new(const char *src,const char *dst){
 FILE *in=fopen(src,"rb");if(!in)return false;int fd=open(dst,O_WRONLY|O_CREAT|O_EXCL,0666);
 if(fd<0){fclose(in);return false;}FILE *out=fdopen(fd,"wb");if(!out){close(fd);fclose(in);unlink(dst);return false;}
 unsigned char buf[8192];size_t n,total=0;bool ok=true;
 while((n=fread(buf,1,sizeof buf,in))){if(n>LIMIT-total||fwrite(buf,1,n,out)!=n){ok=false;break;}total+=n;}
 ok=ok&&!ferror(in)&&total>0;fclose(in);if(fclose(out))ok=false;if(!ok)unlink(dst);return ok;
}
static bool read_journal(Transaction *j){
 FILE *f=fopen(JOURNAL,"rb");if(!f)return false;
 bool ok=fread(j,1,sizeof *j,f)==sizeof *j&&fgetc(f)==EOF;fclose(f);
 if(!ok||j->magic!=MAGIC||j->version[5]||!version_ok(j->version))return false;
 for(int i=0;i<4;i++)if(!j->size[i]||j->size[i]>LIMIT)return false;return true;
}
static void cleanup(void){
 static const char *const names[]={"old-sfo","old-exe","new-sfo","new-exe","swap0","swap1","park0","park1","restore0","restore1","discard0","discard1"};
 // Keep the journal until all transaction-owned files have been retired.
 for(unsigned i=0;i<sizeof names/sizeof names[0];i++){char p[128];snprintf(p,sizeof p,TX "/%s",names[i]);unlink(p);}
 unlink(APPLY);unlink(JOURNAL);rmdir(TX);sceIoSync("ux0:",0);
}
static bool backups(const Transaction *j){return matches(stage[0],j,0)&&matches(stage[1],j,1);}
static void mark_failed(const Transaction *j){
 FILE *f=fopen(FAILED,"wb");if(f){fwrite(j->version,1,5,f);fclose(f);sceIoSync("ux0:",0);}
}
static bool failed_version(const char *v){char b[6]={0};FILE *f=fopen(FAILED,"rb");if(!f)return false;bool ok=fread(b,1,5,f)==5;fclose(f);return ok&&!strcmp(b,v);}
static bool known_live(const Transaction *j,int i){return matches(live[i],j,i)||matches(live[i],j,i+2)||is_missing(live[i]);}
/* No unlink of live files: park a verified original before moving the new one.
 * Each staged source remains available for recovery even after replacement. */
static bool replace_one(const Transaction *j,int i,bool restore){
 char tmp[128],park[128];snprintf(tmp,sizeof tmp,TX "/%s%d",restore?"restore":"swap",i);snprintf(park,sizeof park,TX "/%s%d",restore?"discard":"park",i);
 int wanted=restore?i:i+2;
 if(matches(live[i],j,wanted))return true;
 if(!known_live(j,i)||!matches(stage[wanted],j,wanted))return false;
 if(exists(tmp)){if(!matches(tmp,j,wanted))return false;unlink(tmp);}
 if(!copy_new(stage[wanted],tmp)||!matches(tmp,j,wanted))return false;
 bool had=!is_missing(live[i]);
 if(had&&(exists(park)||sceIoRename(live[i],park)<0))return false;
 if(sceIoRename(tmp,live[i])<0){if(had)sceIoRename(park,live[i]);return false;}
 return matches(live[i],j,wanted);
}
static bool rollback(const Transaction *j){
 if(!backups(j)||!known_live(j,0)||!known_live(j,1))return false;
 bool a=replace_one(j,0,true),b=replace_one(j,1,true);
 return a&&b&&sceIoSync("ux0:",0)>=0&&matches(live[0],j,0)&&matches(live[1],j,1);
}
int update_recover_startup(void){
#ifndef VF_UPDATE_PUBKEY_HEX
 if(exists(JOURNAL))blocked=1;return 1;
#endif
 if(!exists(JOURNAL)){if(exists(TX))blocked=1;return 1;}
 Transaction j;if(!read_journal(&j)||!backups(&j)||!verify_staged(&j)){blocked=1;return 1;}
 bool old=matches(live[0],&j,0)&&matches(live[1],&j,1),next=matches(live[0],&j,2)&&matches(live[1],&j,3);
 if(old&&exists(APPLY)){unlink(APPLY);sceIoSync("ux0:",0);update_commit();return 0;}
 if(old||next)return 1;
 if(!known_live(&j,0)||!known_live(&j,1)){blocked=1;return 1;}
 mark_failed(&j);
 if(sceAppMgrUmount("app0:")<0)return 0;
 if(rollback(&j)){sceKernelDelayThread(300000);sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);}
 return 0;
}
void update_confirm_boot(void){
 if(blocked||!exists(JOURNAL))return;
 Transaction j;if(!read_journal(&j)||!backups(&j)||!verify_staged(&j)){blocked=1;return;}
 if(matches(live[0],&j,2)&&matches(live[1],&j,3)){console_logf("[update] confirmed %s",j.version);cleanup();}
 else if(matches(live[0],&j,0)&&matches(live[1],&j,1)){mark_failed(&j);console_logf("[update] old version recovered; no retry of %s",j.version);cleanup();}
 else blocked=1;
}
void update_commit(void){
 Transaction j;if(!read_journal(&j)||!backups(&j)||!verify_staged(&j)||!matches(stage[2],&j,2)||!matches(stage[3],&j,3)||!matches(live[0],&j,0)||!matches(live[1],&j,1))return;
 if(sceAppMgrUmount("app0:")<0){mark_failed(&j);return;}
 bool ok=replace_one(&j,0,false)&&replace_one(&j,1,false)&&sceIoSync("ux0:",0)>=0;
 if(ok){sceKernelDelayThread(500000);sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);}
 mark_failed(&j);
 if(rollback(&j)){sceKernelDelayThread(300000);sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);}
}

/* Strict SFO parsing and title/version check. Only the app's own title may be updated. */
static bool sfo_string(const unsigned char *p,size_t n,const char *key,char *out,size_t cap){
 if(n<20||memcmp(p,"\0PSF",4))return false;
 uint32_t k=le32(p+8),d=le32(p+12),cnt=le32(p+16);
 if(cnt>128||20+cnt*16>k||k>=d||d>n)return false;
 bool found=false;
 for(unsigned i=0;i<cnt;i++){const unsigned char *e=p+20+i*16;uint32_t ko=le16(e),sz=le32(e+4),off=le32(e+12);
  if(ko>=d-k||off>n-d||sz>n-d-off||!memchr(p+k+ko,0,d-k-ko))return false;
  if(strcmp((const char *)p+k+ko,key))continue;
  if(found||!sz||sz>cap||!memchr(p+d+off,0,sz))return false;
  snprintf(out,cap,"%s",p+d+off);found=true;
 }return found;
}
static bool sfo_valid(const unsigned char *p,size_t n,const char *v){
 char title[16]={0},ver[16]={0};return sfo_string(p,n,"TITLE_ID",title,sizeof title)&&!strcmp(title,APP_TITLEID)&&sfo_string(p,n,"APP_VER",ver,sizeof ver)&&!strcmp(ver,v);
}
static bool installed_version_ok(void){
 unsigned char b[8192];FILE *f=fopen(live[0],"rb");if(!f)return false;size_t n=fread(b,1,sizeof b,f);bool ok=feof(f);fclose(f);return ok&&sfo_valid(b,n,VF_APP_VERSION);
}
static int resource_id(const unsigned char *name,size_t n){for(unsigned i=0;i<NRES;i++)if(strlen(resources[i])==n&&!memcmp(name,resources[i],n))return (int)i;return -1;}
static bool decode_entry(const unsigned char *in,uint32_t packed,unsigned char *out,uint32_t size,unsigned method){
 if(!size)return false;
 if(method==0){if(packed!=size)return false;memcpy(out,in,size);return true;}
 if(method!=8)return false;
 z_stream z={0};z.next_in=(Bytef *)in;z.avail_in=packed;z.next_out=out;z.avail_out=size;
 if(inflateInit2(&z,-MAX_WBITS)!=Z_OK)return false;
 int rc=inflate(&z,Z_FINISH);bool ok=rc==Z_STREAM_END&&z.total_in==packed&&z.total_out==size;inflateEnd(&z);return ok;
}
/* Fixed manifest allowlist; no path from the ZIP is ever used as a filesystem
 * path. Every resource must be present exactly once, match its CRC and match
 * the installed resource SHA-256. Unknown/changed resources require VitaShell. */
static int prepare_checked(const unsigned char *zip,size_t n,const char *ver,const Transaction *check){
 if(n<22||NRES>63)return -1;
 size_t eo=n-22;while(eo>0&&le32(zip+eo)!=0x06054b50u){if(n-22-eo>=65535)return -1;eo--;}
 const unsigned char *end=zip+eo;if(le32(end)!=0x06054b50u||le16(end+4)||le16(end+6)||le16(end+8)!=NRES||le16(end+10)!=NRES||eo+22+le16(end+20)!=n)return -1;
 uint32_t cd=le32(end+16),cdsz=le32(end+12);if(cd>eo||cdsz!=eo-cd)return -1;
 if(!check&&mkdir(TX,0700)!=0)return -1;
 Transaction j={.magic=MAGIC};snprintf(j.version,sizeof j.version,"%s",ver);
 uint64_t seen=0;size_t pos=cd,total=0;bool resource_changed=false;int result=-1;
 for(unsigned i=0;i<NRES;i++){
  if((!check&&cancel_requested())||pos>eo||eo-pos<46)goto done;
  const unsigned char *h=zip+pos;if(le32(h)!=0x02014b50u||le16(h+34))goto done;
  uint16_t flags=le16(h+8),method=le16(h+10),nl=le16(h+28),xl=le16(h+30),cl=le16(h+32);
  uint32_t crc=le32(h+16),packed=le32(h+20),sz=le32(h+24),off=le32(h+42);
  if((flags&~0x0800u)||!sz||sz>LIMIT||total>EXPANDED_LIMIT-sz||46u+nl+xl+cl>eo-pos||off>cd||cd-off<30)goto done;
  total+=sz;int id=resource_id(h+46,nl);if(id<0||(seen&(UINT64_C(1)<<id)))goto done;seen|=UINT64_C(1)<<id;
  const unsigned char *lh=zip+off;if(le32(lh)!=0x04034b50u||le16(lh+6)!=flags||le16(lh+8)!=method||le32(lh+14)!=crc||le32(lh+18)!=packed||le32(lh+22)!=sz||le16(lh+26)!=nl)goto done;
  size_t start=(size_t)off+30+nl+le16(lh+28);if(start>cd||packed>cd-start||memcmp(lh+30,h+46,nl))goto done;
  unsigned char *out=malloc(sz);if(!out)goto done;
  bool ok=decode_entry(zip+start,packed,out,sz,method)&&crc32(0,out,sz)==crc;
  unsigned char hash[32];if(ok)ok=mbedtls_sha256(out,sz,hash,0)==0;
  if(ok&&id==0)ok=sz<=8192&&sfo_valid(out,sz,ver);
  if(ok&&id==1)ok=sz>=4&&!memcmp(out,"SCE",3);
  if(ok&&id<2){j.size[id+2]=sz;memcpy(j.sha[id+2],hash,32);ok=check?(check->size[id+2]==sz&&!memcmp(check->sha[id+2],hash,32)&&matches(stage[id+2],check,id+2)):write_new(stage[id+2],out,sz);}
  if(ok&&id>=2){char path[256];unsigned char installed[32];uint32_t size;snprintf(path,sizeof path,MAIN "/%s",resources[id]);if(!get_hash(path,installed,&size)||size!=sz||memcmp(hash,installed,32))resource_changed=true;}
  free(out);if(!ok)goto done;pos+=46u+nl+xl+cl;
 }
 if(pos!=eo||seen!=((UINT64_C(1)<<NRES)-1))goto done;
 if(resource_changed){result=1;goto done;}
 if(check){result=0;goto done;}
 if(!installed_version_ok()||cancel_requested())goto done;
 for(int i=0;i<2;i++){if(!get_hash(live[i],j.sha[i],&j.size[i])||!copy_new(live[i],stage[i])||!matches(stage[i],&j,i))goto done;}
 if(!matches(stage[2],&j,2)||!matches(stage[3],&j,3)||cancel_requested())goto done;
 if(!write_new(JOURNAL,&j,sizeof j)||sceIoSync("ux0:",0)<0)goto done;
 result=0;
done:
 if(!check&&result!=0)cleanup();return result;
}
static int net_progress(int got,int total){
 if(total>0&&__atomic_load_n(&state,__ATOMIC_ACQUIRE)==UP_DOWNLOADING){int pc=(int)((long long)got*100/total);if(pc>100)pc=100;__atomic_store_n(&progress,pc,__ATOMIC_RELAXED);}
 return !cancel_requested();
}
static bool fetch(const char *url,unsigned char **data,int *n,int cap){
 net_lock();int rc=https_get_update(url,ca_path,data,n,cap,net_progress);net_unlock();return rc==0&&!cancel_requested();
}
static const char *jsstr(json_t *o,const char *k){const char *s=json_string_value(json_object_get(o,k));return s?s:"";}
static bool release_url(const char *tag,const char *name,const char *url){
 char expected[256];int n=snprintf(expected,sizeof expected,BASE "%s/%s",tag,name);return n>0&&n<(int)sizeof expected&&!strcmp(url,expected);
}
static int hexval(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static bool checksum(const char *txt,unsigned char out[32]){
 bool found=false;while(*txt){const char *e=strchr(txt,'\n');if(!e)e=txt+strlen(txt);size_t n=e-txt;if(n&&txt[n-1]=='\r')n--;
 if(n==66+strlen(ASSET)&&txt[64]==' '&&(txt[65]==' '||txt[65]=='*')&&!memcmp(txt+66,ASSET,strlen(ASSET))){
  if(found)return false;for(int i=0;i<32;i++){int a=hexval(txt[2*i]),b=hexval(txt[2*i+1]);if(a<0||b<0)return false;out[i]=(unsigned char)(a*16+b);}found=true;
 }txt=*e?e+1:e;}return found;
}
/* Manifest binds the exact application, release version, VPK variant, size and SHA-256.
 * Never accept a checksum alone as publisher authentication. */
/* Revalidate the publisher signature on every startup before trusting a journal.
 * The journal is not an authority for the executable hash: the signed VPK is. */
static bool verify_proof(const char *ver,int size,const unsigned char hash[32],const unsigned char *m,int mn,const unsigned char *sig,int sn){
#ifdef VF_UPDATE_PUBKEY_HEX
 unsigned char key[256],digest_bytes[32];bool ok=false;
 const char *hex=VF_UPDATE_PUBKEY_HEX;size_t kn=strlen(hex)/2;if(strlen(hex)%2||kn<32||kn>sizeof key||psa_crypto_init()!=PSA_SUCCESS)return false;
 for(size_t i=0;i<kn;i++){int a=hexval(hex[i*2]),b=hexval(hex[i*2+1]);if(a<0||b<0)return false;key[i]=(unsigned char)(a*16+b);}
 char digest[65];for(int i=0;i<32;i++)snprintf(digest+i*2,3,"%02x",hash[i]);
 char canonical[256];int len=snprintf(canonical,sizeof canonical,"VitaFlux-release-v1\napp=%s\nversion=%s\nasset=%s\nsize=%d\nsha256=%s\n",APP_TITLEID,ver,ASSET,size,digest);
 mbedtls_pk_context pk;mbedtls_pk_init(&pk);
 if(len>0&&len<(int)sizeof canonical&&mn==len&&sn>0&&sn<=128&&!memcmp(m,canonical,len)&&mbedtls_pk_parse_public_key(&pk,key,kn)==0&&mbedtls_pk_can_do(&pk,MBEDTLS_PK_ECDSA)&&mbedtls_sha256(m,mn,digest_bytes,0)==0)ok=mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,digest_bytes,32,sig,sn)==0;
 mbedtls_pk_free(&pk);return ok;
#else
 (void)ver;(void)size;(void)hash;(void)m;(void)mn;(void)sig;(void)sn;return false;
#endif
}
static unsigned char *read_limited(const char *path,int *n,int cap){
 *n=0;FILE *fp=fopen(path,"rb");if(!fp)return NULL;
 if(fseek(fp,0,SEEK_END)){fclose(fp);return NULL;}long size=ftell(fp);
 if(size<=0||size>cap||fseek(fp,0,SEEK_SET)){fclose(fp);return NULL;}
 unsigned char *p=malloc(size);if(!p){fclose(fp);return NULL;}
 bool ok=fread(p,1,size,fp)==(size_t)size&&fgetc(fp)==EOF&&!ferror(fp);fclose(fp);
 if(!ok){free(p);return NULL;}*n=(int)size;return p;
}
static bool keep_proof(const char *path,const unsigned char *p,int n){
 if(write_new(path,p,n))return true;
 int old_n=0;unsigned char *old=read_limited(path,&old_n,1024);
 bool same=old&&old_n==n&&!memcmp(old,p,n);free(old);return same;
}
static bool signed_manifest(const char *ver,int size,const unsigned char hash[32],const char *manifest_url,const char *signature_url){
 unsigned char *m=NULL,*sig=NULL;int mn=0,sn=0;char mp[160],sp[160];
 snprintf(mp,sizeof mp,ROOT "/VitaFlux-update-%s.vpk.manifest",ver);
 snprintf(sp,sizeof sp,ROOT "/VitaFlux-update-%s.vpk.sig",ver);
 bool ok=fetch(manifest_url,&m,&mn,1024)&&fetch(signature_url,&sig,&sn,128)&&verify_proof(ver,size,hash,m,mn,sig,sn)&&keep_proof(mp,m,mn)&&keep_proof(sp,sig,sn);
 free(m);free(sig);return ok;
}
static bool verify_staged(const Transaction *j){
#ifndef VF_UPDATE_PUBKEY_HEX
 (void)j;return false;
#else
 char vp[160],mp[160],sp[160];int vn=0,mn=0,sn=0;unsigned char hash[32];
 snprintf(vp,sizeof vp,ROOT "/VitaFlux-update-%s.vpk",j->version);
 snprintf(mp,sizeof mp,ROOT "/VitaFlux-update-%s.vpk.manifest",j->version);
 snprintf(sp,sizeof sp,ROOT "/VitaFlux-update-%s.vpk.sig",j->version);
 unsigned char *v=read_limited(vp,&vn,LIMIT),*m=read_limited(mp,&mn,1024),*s=read_limited(sp,&sn,128);
 bool ok=v&&m&&s&&mbedtls_sha256(v,vn,hash,0)==0&&verify_proof(j->version,vn,hash,m,mn,s,sn)&&prepare_checked(v,vn,j->version,j)==0;
 free(v);free(m);free(s);return ok;
#endif
}
static int worker(SceSize argc,void *arg){
 (void)argc;(void)arg;unsigned char *data=NULL;int n=0;update_state result=UP_FAILED;char best[6]=VF_APP_VERSION,url[256]="",sumurl[256]="",manifest_url[256]="",sig_url[256]="";int size=0;
 if(!installed_version_ok()||blocked){console_logf("[update] version/recovery preflight refused");goto done;}
 if(!fetch(API,&data,&n,1024*1024))goto done;
 json_t *releases=json_loadb((const char *)data,n,JSON_REJECT_DUPLICATES,NULL);free(data);data=NULL;
 if(!json_is_array(releases)){if(releases)json_decref(releases);goto done;}
 size_t i;json_t *rel;json_array_foreach(releases,i,rel){
  char ver[6];const char *tag=jsstr(rel,"tag_name");
  if(json_is_true(json_object_get(rel,"draft"))||!tag_version(tag,ver)||strcmp(ver,best)<=0||failed_version(ver))continue;
  #ifndef VOICE_JOIN_ENABLE
  if(json_is_true(json_object_get(rel,"prerelease")))continue;
  #endif
  json_t *assets=json_object_get(rel,"assets"),*a;size_t k;const char *u=NULL,*s=NULL,*m=NULL,*sig=NULL;int sz=0,ac=0,sc=0,mc=0,sg=0;
  json_array_foreach(assets,k,a){const char *name=jsstr(a,"name"),*link=jsstr(a,"browser_download_url");
   if(!strcmp(name,ASSET)&&release_url(tag,name,link)){json_int_t x=json_integer_value(json_object_get(a,"size"));if(x>0&&x<=LIMIT){u=link;sz=(int)x;ac++;}}
   if(!strcmp(name,"VitaFlux.vpk.sha256")&&release_url(tag,name,link)){s=link;sc++;}
   if(!strcmp(name,ASSET ".manifest")&&release_url(tag,name,link)){m=link;mc++;}
   if(!strcmp(name,ASSET ".sig")&&release_url(tag,name,link)){sig=link;sg++;}
  }
  if(ac==1){snprintf(best,sizeof best,"%s",ver);snprintf(url,sizeof url,"%s",u);snprintf(sumurl,sizeof sumurl,"%s",sc==1?s:"");snprintf(manifest_url,sizeof manifest_url,"%s",mc==1?m:"");snprintf(sig_url,sizeof sig_url,"%s",sg==1?sig:"");size=sz;}
 }json_decref(releases);
 if(!url[0]){result=UP_CURRENT;goto done;}
#ifndef VF_UPDATE_PUBKEY_HEX
 result=UP_UNTRUSTED;goto done;
#endif
 if(!sumurl[0]||!manifest_url[0]||!sig_url[0]){result=UP_UNTRUSTED;goto done;}
 unsigned char expected[32],actual[32];if(!fetch(sumurl,&data,&n,65536)||!checksum((const char *)data,expected))goto done;
 free(data);data=NULL;
 if(!signed_manifest(best,size,expected,manifest_url,sig_url)){console_logf("[update] release signature rejected");goto done;}
 publish(UP_DOWNLOADING);
 if(!fetch(url,&data,&n,size)||n!=size)goto done;
 publish(UP_VERIFYING);
 if(mbedtls_sha256(data,n,actual,0)||memcmp(expected,actual,32)){console_logf("[update] SHA256 mismatch");goto done;}
 char save[128];snprintf(save,sizeof save,ROOT "/VitaFlux-update-%s.vpk",best);
 if(exists(save)){uint32_t old;unsigned char hash[32];if(!get_hash(save,hash,&old)||old!=(uint32_t)n||memcmp(hash,expected,32))goto done;}
 else if(!write_new(save,data,n))goto done;
 if(cancel_requested())goto done;
 int rc=prepare_checked(data,n,best,NULL);
 if(rc==0)result=UP_READY;
 else if(rc==1){result=UP_MANUAL;console_logf("[update] assets changed; verified package retained: %s",save);}
 else {console_logf("[update] package/preflight rejected: %s",save);}
done:
 free(data);if(cancel_requested()&&result!=UP_READY)result=UP_CANCELLED;
 console_logf("[update] state=%d candidate=%s",result,best);publish(result);return sceKernelExitDeleteThread(0);
}
void update_start(const char *ca){
#ifdef VF_SELFHOST_ORIGIN
 (void)ca;publish(UP_UNTRUSTED);return; /* never install the official instance binary over an isolated build */
#endif
 int previous=__atomic_load_n(&state,__ATOMIC_ACQUIRE);if(previous==UP_CHECKING||previous==UP_DOWNLOADING||previous==UP_VERIFYING||previous==UP_READY)return;
 __atomic_store_n(&cancelled,0,__ATOMIC_RELEASE);__atomic_store_n(&progress,0,__ATOMIC_RELEASE);
 if(blocked||!version_ok(VF_APP_VERSION)){publish(UP_FAILED);return;}
 #ifdef CORDLESS_INSECURE_TLS
 publish(UP_FAILED);return;
 #endif
 sceIoMkdir("ux0:data",0777);sceIoMkdir(ROOT,0777);
 snprintf(ca_path,sizeof ca_path,"%s",ca);publish(UP_CHECKING);
 SceUID t=sceKernelCreateThread("vf_update",worker,0x40,0x100000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0){publish(UP_FAILED);return;}if(sceKernelStartThread(t,0,NULL)<0){sceKernelDeleteThread(t);publish(UP_FAILED);}
}
update_state update_poll(int *pc){if(pc)*pc=__atomic_load_n(&progress,__ATOMIC_RELAXED);return (update_state)__atomic_load_n(&state,__ATOMIC_ACQUIRE);}
void update_cancel(void){__atomic_store_n(&cancelled,1,__ATOMIC_RELEASE);}

int vf_update_request_apply(void){
 if(update_poll(NULL)!=UP_READY)return 0;
 Transaction j;
 if(!read_journal(&j)||!backups(&j)||!verify_staged(&j)||!matches(stage[2],&j,2)||!matches(stage[3],&j,3))return 0;
 unsigned char one=1;return write_new(APPLY,&one,1)&&sceIoSync("ux0:",0)>=0;
}
const char *vf_update_status(update_state s){switch(s){case UP_CHECKING:return "Checking / Verificando";case UP_DOWNLOADING:return "Downloading / Baixando";case UP_VERIFYING:return "Verifying / Verificando assinatura";case UP_READY:return "Verified update staged / Atualizacao preparada";case UP_CURRENT:return "No newer package / Sem pacote mais recente";case UP_MANUAL:return "Verified VPK saved / VPK verificado salvo";case UP_UNTRUSTED:return "Release signature/key missing / Assinatura ou chave ausente";case UP_CANCELLED:return "Cancelled / Cancelado";case UP_FAILED:return "Update check failed / Falha na atualizacao";default:return "Idle / Inativo";}}
