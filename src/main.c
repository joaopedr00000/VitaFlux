#include "native_video.h"
#include "background_voice.h"
#include <psp2/bgapputil.h>
#include <psp2/sysmodule.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <vita2d.h>
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "fluxer.h"
#include "port.h"
#include "auth/tokenstore.h"
#include "storage.h"
#include "ui/browser.h"
#include "touch_gesture.h"
#include "ui/imagecache.h"
#include "model/store.h"
#include <psp2/touch.h>
#include "console.h"
void vf_log_init(void);
void vf_log_retry(void);
int vf_log_error(void);
int vf_log_health(void);
const char *vf_log_build(void);
const char *vf_log_display(void);
#include "net_common.h"
#include "model/settings.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "ui/inlinekbd.h"
#include "ui/ime.h"
#include "voice/voice.h"
#include "voice/voice_audio.h"
#include "native_voice.h"
#include "media/sounds.h"
#include "qrcodegen.h"
#include "login_url.h"
#include "update/updater.h"
#include "tls/ca_bundle.h"
#include <psp2/appmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
/* Match the upstream client heap budget for the complete store and media decoders. */
unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;
static vf_session s;
static json_t *guilds,*channels,*messages;
static char status[160]="Connecting to Fluxer...",user[96],channelid[24];
static int stage=0,focus=0,gi=0,ci=0,mi=0,light=0,compose=0;
static int vault_ok,relaunch;
static int remember_account=0;
#define ADD_ACCOUNT_FLAG "ux0:data/VitaFlux/add-account.pending"
static int request_add_account(void){SceUID fd=sceIoOpen(ADD_ACCOUNT_FLAG,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0600);if(fd<0)return 0;sceIoClose(fd);return 1;}
static int take_add_account(void){SceIoStat st={0};if(sceIoGetstat(ADD_ACCOUNT_FLAG,&st)<0)return 0;return sceIoRemove(ADD_ACCOUNT_FLAG)>=0;}
static int startup_vault(void){if(!storage_prepare())return 0;int mode=tokenstore_protection();if(mode==TOKENSTORE_AUTOMATIC)return tokenstore_open(NULL,true);if(mode!=TOKENSTORE_PASSWORD)return 0;unsigned failures=0;for(;;){char pass[256]={0};int entered=ime_get_secret(TR("Unlock personal vault (Cancel: temporary)","Abrir cofre pessoal (Cancelar: temporária)"),pass,sizeof pass);int ok=entered&&tokenstore_open(pass,false);vf_clear(pass,sizeof pass);if(ok)return 1;if(!entered)return 0;if(failures<5)failures++;sceKernelDelayThread(failures*1000000);}}
static int unlock_app(void){while(settings_locked()){char pass[256]={0};int entered=ime_get_secret(TR("VitaFluxer - Unlock password","VitaFluxer - Senha de desbloqueio"),pass,sizeof pass);int ok=entered&&settings_check_password(pass);vf_clear(pass,sizeof pass);if(ok)return 1;if(!entered)return 0;sceKernelDelayThread(1000000);}return 1;}
static char perf_overlay[240];
static void perf_sample(void){static uint64_t then,old_idle[3];static unsigned frames;uint64_t t=sceKernelGetSystemTimeWide();frames++;if(!then){then=t;return;}if(t-then<2000000)return;unsigned fps10=(unsigned)((uint64_t)frames*10000000/(t-then));int loads[3]={-1,-1,-1};SceKernelSystemInfo sys={0};sys.size=sizeof sys;if(sceKernelGetSystemInfo(&sys)>=0){for(int i=0;i<3;i++){uint64_t idle=0;memcpy(&idle,&sys.cpuInfo[i].idleClock,sizeof idle);if(old_idle[i]&&idle>=old_idle[i]&&idle-old_idle[i]<=t-then)loads[i]=100-(int)((idle-old_idle[i])*100/(t-then));old_idle[i]=idle;}}SceKernelFreeMemorySizeInfo mem={0};mem.size=sizeof mem;int ok=sceKernelGetFreeMemorySize(&mem)>=0;char cpu[40];if(loads[0]>=0&&loads[1]>=0&&loads[2]>=0)snprintf(cpu,sizeof cpu,"%d/%d/%d%%",loads[0],loads[1],loads[2]);else snprintf(cpu,sizeof cpu,"--");snprintf(perf_overlay,sizeof perf_overlay,"FPS %u.%u | CPU %s (%d MHz) | GPU %d MHz | RAM %d MiB | VRAM %d MiB | BAT %d%% | SIG %d ms",fps10/10,fps10%10,cpu,scePowerGetArmClockFrequency(),scePowerGetGpuClockFrequency(),ok?mem.size_user/1048576:-1,ok?mem.size_cdram/1048576:-1,scePowerGetBatteryLifePercent(),voice_ping_ms());if(console_perf_logging())console_logf("[perf] fps10=%u ram=%d vram=%d battery=%d signal=%d",fps10,ok?mem.size_user/1048576:-1,ok?mem.size_cdram/1048576:-1,scePowerGetBatteryLifePercent(),voice_ping_ms());then=t;frames=0;}
static unsigned long long clock_ms(void);
static unsigned long long loading_visible_until;
static int loading_identity_seen;
static int enter_home(void){char ca[256];net_app_path(ca,sizeof ca,"data/cacert.pem");if(vf_port_start(&s,ca)<0){snprintf(status,sizeof status,"UI initialization failed; saved session retained");stage=0;return 0;}imagecache_init(ca);console_logf("[media] image cache started");remember_account=1;stage=2;loading_visible_until=clock_ms()+1600;loading_identity_seen=0;console_logf("[intro] 01.37 authenticated loader entered");return 1;}
/* Login requests run on a worker; UI and vault ownership remain on main. */
static vf_session auth_copy;
static SceUID auth_thread=-1;
static int auth_done,auth_result,auth_kind,auth_cancelled,auth_auto=1,auth_failures;
static unsigned long long auth_next;
static unsigned long long clock_ms(void){return sceKernelGetProcessTimeWide()/1000ull;}
enum {AUTH_RESUME=1,AUTH_BEGIN,AUTH_POLL};
static int auth_worker(SceSize n,void *arg){
 (void)n;(void)arg;json_t *j=NULL,*body=NULL;int result=-1;
 if(auth_kind==AUTH_RESUME){
  if(vf_discover(&auth_copy)){j=vf_request(&auth_copy,"GET","/v1/users/@me",NULL,1);if(json_is_object(j))result=1;else if(auth_copy.http==401)result=-2;}
 }else if(auth_kind==AUTH_BEGIN){
  if(vf_discover(&auth_copy)){body=json_object();if(body)j=vf_request(&auth_copy,"POST","/v1/auth/handoff/initiate",body,0);if(j&&vf_handoff(&auth_copy,j))result=1;}
 }else{
  char path[128];snprintf(path,sizeof path,"/v1/auth/handoff/%s/status",auth_copy.code);
  body=json_pack("{s:s}","poll_secret",auth_copy.secret);
  if(body)j=vf_request(&auth_copy,"POST",path,body,0);
  if(j)result=vf_poll(&auth_copy,j);else if(auth_copy.http==404||auth_copy.http==410)result=-2;
 }
 if(j)json_decref(j);if(body)json_decref(body);
 auth_result=result;__atomic_store_n(&auth_done,1,__ATOMIC_RELEASE);return 0;
}
static void auth_start(int kind){
 if(auth_thread>=0)return;
 auth_copy=s;auth_kind=kind;auth_cancelled=0;__atomic_store_n(&auth_done,0,__ATOMIC_RELEASE);
 auth_thread=sceKernelCreateThread("vf_auth",auth_worker,0x60,0x40000,0,0,NULL);
 if(auth_thread<0||sceKernelStartThread(auth_thread,0,NULL)<0){if(auth_thread>=0)sceKernelDeleteThread(auth_thread);auth_thread=-1;vf_clear(&auth_copy,sizeof auth_copy);auth_next=clock_ms()+5000;return;}
 if(kind!=AUTH_POLL)snprintf(status,sizeof status,kind==AUTH_RESUME?"Restoring saved session...":"Connecting to Fluxer...");
}
static void auth_tick(void){
 unsigned long long now=clock_ms();
 if(auth_thread>=0){
  if(!__atomic_load_n(&auth_done,__ATOMIC_ACQUIRE))return;
  sceKernelWaitThreadEnd(auth_thread,NULL,NULL);sceKernelDeleteThread(auth_thread);auth_thread=-1;
  int kind=auth_kind,rc=auth_result;
  if(auth_cancelled){vf_clear(&auth_copy,sizeof auth_copy);return;}
  s=auth_copy;vf_clear(&auth_copy,sizeof auth_copy);
  if(rc==1){
   auth_failures=0;
   if(kind==AUTH_BEGIN){stage=1;auth_next=now+2500;snprintf(status,sizeof status,"%s",TR("Scan the QR code or open the login page","Escaneie o QR Code ou abra a pagina de login"));return;}
   if(kind==AUTH_POLL){int saved=tokenstore_unlocked()&&tokenstore_save(s.token);console_logf("[vault] save result=%d",saved);if(enter_home()&&!saved)browser_notify("Session not saved: check storage and log.txt");}
   else{console_logf("[vault] session accepted");enter_home();}
   auth_next=now+5000;return;
  }
  if(kind==AUTH_RESUME&&rc==-2){tokenstore_clear();vf_clear(s.token,sizeof s.token);auth_next=now+1000;snprintf(status,sizeof status,"Session expired. Linking again...");return;}
  if(kind==AUTH_POLL&&rc==-2){stage=0;vf_clear(s.secret,sizeof s.secret);vf_clear(s.code,sizeof s.code);auth_auto=0;snprintf(status,sizeof status,"Sign-in ended. X to link again.");return;}
  if(kind==AUTH_POLL&&rc==0){auth_failures=0;auth_next=now+2500;snprintf(status,sizeof status,"Waiting for approval automatically...");return;}
  if(auth_failures<5)auth_failures++;unsigned delay=2000u<<auth_failures;if(delay>30000)delay=30000;
  auth_next=now+delay;if(s.blocked_until>auth_next)auth_next=s.blocked_until;
  snprintf(status,sizeof status,"Connection interrupted. Retrying automatically.");
  console_logf("[auth] retry HTTP=%ld",s.http);
 }
 if(!auth_auto||stage>=2||now<auth_next)return;
 auth_start(stage==1?AUTH_POLL:vf_token(s.token)?AUTH_RESUME:AUTH_BEGIN);
}

static const char *field(json_t *j,const char *k){const char *v=json_string_value(json_object_get(j,k));return v?v:"";}
static int count(json_t *j){size_t n=json_array_size(j);return n>200?200:(int)n;}
static void reset(json_t **p,json_t *v){if(*p)json_decref(*p);*p=v;}
static void err(const char *what){if(s.http==-10)snprintf(status,sizeof status,"%s: Wi-Fi disconnected",what);else if(s.http==-12)snprintf(status,sizeof status,"%s: invalid server document",what);else if(s.http<0)snprintf(status,sizeof status,"%s: network error %ld (see log.txt)",what,s.http);else snprintf(status,sizeof status,"%s: HTTP %ld",what,s.http);if(s.http==401&&s.token[0]){vf_clear(s.token,sizeof s.token);stage=0;reset(&guilds,NULL);reset(&channels,NULL);reset(&messages,NULL);}}
static void guild_list(void){json_t *j=vf_request(&s,"GET","/v1/users/@me/guilds",NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Communities");return;}reset(&guilds,j);gi=ci=mi=0;stage=2;snprintf(status,sizeof status,"Connected / X opens community");}
static void cancel(void){auth_auto=0;auth_cancelled=1;vf_clear(s.secret,sizeof s.secret);vf_clear(s.code,sizeof s.code);stage=0;snprintf(status,sizeof status,"Cancelled. X to link again.");}
static void open_guild(int dm){char path[160];if(dm)snprintf(path,sizeof path,"/v1/users/@me/channels");else{const char *id=field(json_array_get(guilds,gi),"id");if(!vf_id(id))return;snprintf(path,sizeof path,"/v1/guilds/%s/channels",id);}json_t *j=vf_request(&s,"GET",path,NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Channels");return;}json_t *a=json_array();size_t i;json_t *v;json_array_foreach(j,i,v){int type=(int)json_integer_value(json_object_get(v,"type"));if(vf_id(field(v,"id"))&&(type==0||type==1||type==3||type==5))json_array_append(a,v);if(json_array_size(a)>=200)break;}json_decref(j);reset(&channels,a);reset(&messages,NULL);channelid[0]=0;ci=mi=0;focus=1;snprintf(status,sizeof status,"Select a text channel");}
static void refresh(void){if(!vf_id(channelid))return;char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages?limit=30",channelid);json_t *j=vf_request(&s,"GET",p,NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Messages");return;}reset(&messages,j);mi=0;focus=2;snprintf(status,sizeof status,"Loaded / SELECT refresh / Square compose");}
static void open_channel(void){const char *id=field(json_array_get(channels,ci),"id");if(!vf_id(id))return;snprintf(channelid,sizeof channelid,"%s",id);refresh();}
static void send_msg(const char *msg){if(!vf_id(channelid)||!*msg)return;char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages",channelid);json_t *b=json_pack("{s:s,s:{s:[]}}","content",msg,"allowed_mentions","parse");if(!b)return;json_t *j=vf_request(&s,"POST",p,b,1);json_decref(b);if(!j){err("Send failed; not retried");return;}json_decref(j);refresh();}
static const char *ch_name(json_t *c){const char *name=field(c,"name");if(*name)return name;name=field(json_array_get(json_object_get(c,"recipients"),0),"username");return *name?name:"Direct message";}
static void draw_brand_splash(void){
 vita2d_texture *logo=vita2d_load_PNG_file("app0:data/brand/splash.png");
 unsigned long long start=clock_ms();
 console_logf("[intro] packaged splash loaded=%d",logo!=NULL);
 do{
  vita2d_start_drawing();vita2d_clear_screen();ui_rect(0,0,960,544,RGBA8(0,0,0,255));
  if(logo)vita2d_draw_texture(logo,0,0);
  else ui_text_bold(386,246,FS_TITLE,COL_TEXT_BRIGHT,"Fluxer");
  vita2d_end_drawing();vita2d_swap_buffers();sceKernelDelayThread(16000);
 }while(clock_ms()-start<900);
 vita2d_wait_rendering_done();if(logo)vita2d_free_texture(logo);
}
static void draw_handoff_qr(void){
 static char cached[32];static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(8)],temp[qrcodegen_BUFFER_LEN_FOR_VERSION(8)];static int good;
 if(strcmp(cached,s.code)){snprintf(cached,sizeof cached,"%s",s.code);char url[160];
  good=vf_login_url(url,sizeof url,s.code)&&qrcodegen_encodeText(url,temp,qr,qrcodegen_Ecc_MEDIUM,1,8,qrcodegen_Mask_AUTO,true);}
 if(good){int n=qrcodegen_getSize(qr),scale=184/(n+8),side=(n+8)*scale,x=730-side/2,y=263-side/2;ui_rect(x,y,side,side,RGBA8(255,255,255,255));
  for(int j=0;j<n;j++)for(int i=0;i<n;i++)if(qrcodegen_getModule(qr,i,j))ui_rect(x+(i+4)*scale,y+(j+4)*scale,scale,scale,RGBA8(0,0,0,255));
  ui_text_clip(638,361,FS_TINY,COL_TEXT_MUTED,TR("Scan with your phone","Escaneie com o celular"),184);
 }
}
/* Loading artwork is static; never pre-render account information. */
extern void vf_loading_avatar(int cx,int cy,int r,const char *url,const char *name);
static vita2d_texture *vf_loading_bg;
static int vf_loading_tried;
static void vf_loading_release(void){
 if(vf_loading_bg){vita2d_wait_rendering_done();vita2d_free_texture(vf_loading_bg);vf_loading_bg=NULL;}
 vf_loading_tried=0;
}
static int vf_loading_pending(void){
 if(stage!=2)return stage==0&&auth_auto&&vf_token(s.token);
 store_lock();int ready=store_ready(),identity=vf_id(store_me_id());store_unlock();
 unsigned long long now=clock_ms();
 if(identity&&!loading_identity_seen){loading_identity_seen=1;loading_visible_until=now+1600;console_logf("[intro] authenticated identity visible");}
 return !ready||now<loading_visible_until;
}
static void vf_loading_draw(void){
 const unsigned navy=RGBA8(14,16,25,255),panel=RGBA8(29,28,32,255),accent=RGBA8(111,120,255,255);
 const unsigned light=RGBA8(240,240,245,255),muted=RGBA8(159,160,175,255);
 if(vf_loading_bg)vita2d_draw_texture(vf_loading_bg,0,0);
 else{ui_rect(0,0,960,544,navy);ui_rect(20,72,920,414,panel);ui_text_bold(20,30,30,light,"Fluxer");}
 char uid[24]="",nm[96]="",av[40]="",url[256]="";
 if(stage==2){store_lock();snprintf(uid,sizeof uid,"%s",store_me_id());snprintf(nm,sizeof nm,"%s",store_me_name());snprintf(av,sizeof av,"%s",store_me_avatar());store_unlock();}
 int valid=vf_id(uid);
 if(valid&&av[0]){const char *hash=av;if(!strncmp(hash,"a_",2))hash+=2;snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.webp?size=128",uid,hash);}
 vita2d_draw_fill_circle(480,212,60,accent);vita2d_draw_fill_circle(480,212,56,panel);
 if(valid&&url[0])vf_loading_avatar(480,212,52,url,nm);
 else{
  vita2d_draw_fill_circle(480,212,52,RGBA8(70,68,163,255));
  vita2d_draw_fill_circle(480,199,17,light);
  for(int dy=10;dy<=48;dy++){float cap=sqrtf(52.0f*52.0f-dy*dy);float body=sqrtf(fmaxf(0.0f,40.0f*40.0f-(dy-50.0f)*(dy-50.0f)));int half=(int)fminf(cap,body);if(half>0)ui_rect(480-half,212+dy,2*half,1,light);}
 }
 const char *title=valid&&nm[0]?nm:TR("Loading account...","Carregando conta...");
 int tw=ui_text_bold_w(26,title);if(tw>840)tw=840;
 ui_text_bold_clip((960-tw)/2,292,26,light,title,840);
 if(valid){int iw=ui_text_w(16,uid)+54;if(iw<160)iw=160;if(iw>500)iw=500;int x=(960-iw)/2;ui_rounded_rect(x,334,iw,30,15,RGBA8(44,43,53,255));ui_text_bold(x+14,341,13,accent,"ID");ui_text_clip(x+38,339,16,light,uid,iw-48);}
 if(stage==0){int w=ui_text_w(16,status);if(w>820)w=820;ui_text_clip((960-w)/2,378,16,muted,status,820);ui_text_clip(410,416,14,muted,TR("O Cancel","O Cancelar"),150);}
 unsigned phase=(unsigned)((clock_ms()/50)%24);
 for(unsigned i=0;i<24;i++){float a=(float)i*6.28318530718f/24.0f;unsigned trail=(phase+24-i)%24;unsigned c=trail<7?RGBA8(111-trail*7,120-trail*8,255-trail*15,255):RGBA8(48,49,67,255);vita2d_draw_fill_circle(905+13*cosf(a),45+13*sinf(a),1.9f,c);}
 const char *brand="CangaçoDev";const char *presents=TR(" Presents: "," Apresenta: ");
 int x=24;ui_text_bold(x,507,15,light,brand);x+=ui_text_bold_w(15,brand);ui_text(x,507,15,muted,presents);x+=ui_text_w(15,presents);ui_text_bold(x,507,15,accent,"VitaFluxer");
 const char *copyright=TR("© 2026 Fluxer. All rights reserved.","© 2026 Fluxer. Todos os direitos reservados.");
 int cw=ui_text_w(14,copyright);if(cw>580)cw=580;ui_text_clip(936-cw,508,14,muted,copyright,cw);
 ui_prime_glyphs();
}
extern void vf_call_grid_prepare_frame(void);
static void draw(void){
 static unsigned frames=0;static int was_ready=0;
 if(stage==2||vf_loading_pending()){
  int ready=stage==2&&!vf_loading_pending();
  if(ready!=was_ready){frames=0;was_ready=ready;console_logf("[gpu] browser ready=%d",ready);}
  unsigned n=++frames;int trace=n<=4||(console_perf_logging()&&n%120==0);
  if(trace)console_logf("[gpu] frame=%u begin",n);
  vita2d_wait_rendering_done();
  if(ready&&vf_loading_tried)vf_loading_release();
  if(!ready&&!vf_loading_tried){vf_loading_tried=1;vf_loading_bg=vita2d_load_PNG_file("app0:data/brand/loading.png");console_logf("[intro] loading texture loaded=%d",vf_loading_bg!=NULL);}
  if(ready&&!browser_video_modal_active())vf_call_grid_prepare_frame();
  vita2d_set_clear_color(COL_CHAT);vita2d_start_drawing();vita2d_clear_screen();
  if(!ready)vf_loading_draw();
  else if(browser_video_modal_active())browser_video_modal_draw();else browser_draw();
  if(ready&&g_settings.perf_overlay&&perf_overlay[0]){ui_rect(0,0,960,22,COL_ELEVATED);ui_text_clip(6,2,FS_TINY,COL_TEXT_BRIGHT,perf_overlay,948);}
  if(vf_log_health()<0){ui_rect(0,0,960,24,COL_RED);ui_text_clip(8,3,FS_TINY,COL_WHITE,"LOG WRITE FAILED - Settings > Diagnostics",944);}
  if(trace)console_logf("[gpu] frame=%u drawn",n);
  vita2d_end_drawing();inlinekbd_present();vita2d_swap_buffers();
  if(trace)console_logf("[gpu] frame=%u swapped",n);
  return;
 }
 if(vf_loading_tried)vf_loading_release();
 vita2d_set_clear_color(COL_CHAT);vita2d_start_drawing();vita2d_clear_screen();
 ui_rect(0,0,960,52,COL_TOPBAR);ui_avatar_placeholder(30,26,19,"F",COL_BLURPLE);ui_text_bold(59,12,FS_TITLE,COL_TEXT_BRIGHT,"VitaFluxer");ui_text_clip(680,16,FS_SMALL,COL_TEXT_MUTED,stage==2?user:"CangaçoDev BR",260);
 if(stage<2){ui_rounded_rect(120,100,720,320,14,COL_ELEVATED);ui_text_bold(150,130,FS_TITLE,COL_TEXT_BRIGHT,stage==1?"Link this device":"Connect to Fluxer");ui_text_clip(150,185,FS_BODY,COL_TEXT,status,660);if(stage==1){ui_text_bold(150,230,38,COL_BLURPLE,s.code);ui_text_clip(150,286,FS_SMALL,COL_TEXT_MUTED,TR("1. Scan the QR code and sign in to Fluxer.","1. Escaneie o QR Code e entre no Fluxer."),470);ui_text_clip(150,311,FS_SMALL,COL_TEXT_MUTED,TR("2. Enter the code above on the login page.","2. Digite o codigo acima na pagina de login."),470);ui_text_clip(150,336,FS_SMALL,COL_TEXT_MUTED,TR("3. Wait for approval / O Cancel","3. Aguarde a aprovacao / O Cancelar"),470);
#ifndef VF_SELFHOST_ORIGIN
ui_text_clip(150,370,FS_TINY,COL_TEXT_MUTED,VF_OFFICIAL_LOGIN_URL,475);
#else
ui_text_clip(150,370,FS_TINY,COL_TEXT_MUTED,VF_SELFHOST_ORIGIN,475);
#endif
draw_handoff_qr();}else ui_text(150,245,FS_BODY,COL_TEXT_MUTED,auth_auto?"Connecting automatically...":"X Start secure sign-in");}
 else{ui_rect(0,52,76,447,COL_GUILDBAR);ui_rect(76,52,234,447,COL_SIDEBAR);ui_rect(310,52,650,46,COL_TOPBAR);
  int gt=gi>6?gi-6:0;for(int i=gt;i<count(guilds)&&i<gt+7;i++){int y=84+(i-gt)*56;json_t *g=json_array_get(guilds,i);if(i==gi&&focus==0)ui_rounded_rect(5,y-24,65,49,8,COL_SELECTED);ui_avatar_placeholder(37,y,20,field(g,"name"),i==gi?COL_BLURPLE:COL_ELEVATED);}
  ui_text_bold_clip(90,67,FS_HEADER,COL_TEXT_BRIGHT,field(json_array_get(guilds,gi),"name"),210);
  int ct=ci>9?ci-9:0;for(int i=ct;i<count(channels)&&i<ct+10;i++){int y=109+(i-ct)*37;if(i==ci&&focus==1)ui_rounded_rect(82,y-4,220,34,6,COL_SELECTED);ui_text_clip(94,y,FS_CHANNEL,COL_TEXT,ch_name(json_array_get(channels,i)),198);}
  ui_text_bold_clip(324,64,FS_HEADER,COL_TEXT_BRIGHT,channelid[0]?ch_name(json_array_get(channels,ci)):"Select a conversation",620);
  int mt=mi;for(int i=mt;i<count(messages)&&i<mt+5;i++){json_t *m=json_array_get(messages,i),*a=json_object_get(m,"author");int y=112+(i-mt)*67;ui_avatar_placeholder(341,y+18,17,field(a,"username"),COL_BLURPLE);ui_text_bold_clip(368,y,FS_SMALL,COL_TEXT_BRIGHT,field(a,"username"),560);ui_text_clip(368,y+25,FS_BODY,COL_TEXT,field(m,"content"),568);}
  ui_rounded_rect(324,455,620,37,8,COL_ELEVATED);ui_text_clip(339,463,FS_SMALL,COL_TEXT_MUTED,status,590);}
 ui_rect(0,500,960,44,COL_TOPBAR);ui_text_clip(14,511,FS_SMALL,COL_TEXT_MUTED,stage==2?"L/R focus  X Open  O Exit  Square Type  Select Refresh  Triangle DMs  Start Theme":"X Continue   O Back",932);
 ui_text_clip(14,479,FS_TINY,COL_TEXT_MUTED,vf_log_build(),930);
 ui_text_clip(14,441,FS_SMALL,COL_TEXT_BRIGHT,TR("A CangaçoDev BR project - unofficial client","Um projeto CangaçoDev BR - cliente não oficial"),930);
 ui_text_clip(14,460,FS_TINY,COL_TEXT_MUTED,"Fluxer / logo: Fluxer Platform AB",930);
 if(vf_log_health()<0)ui_text_clip(14,459,FS_TINY,COL_RED,"Log write failed - check storage",930);
 if(inlinekbd_active())inlinekbd_draw("Message");
 vita2d_end_drawing();inlinekbd_present();vita2d_swap_buffers();
}
/* Explicit launch from the normal client; no automatic microphone permission.
 * Busy marker remains until secondary teardown, even if heartbeat is stale. */
extern int vf_bg_target(char me[24],char cid[24],char peer[24],int automatic);
extern int vf_bg_handoff_begin(const vf_bg_request *r),vf_bg_handoff_poll(const vf_bg_request *r),vf_bg_reconnect_same(const vf_bg_request *r);
static vf_bg_request bg_ui_req;
static SceUID bg_ui_mux=-1;
static int bg_ui_on,bg_ui_rx_ready,bg_ui_mute=1,bg_ui_deaf,bg_ui_cancel,bg_ui_seconds;
static int bg_handoff,bg_auto_attempted,bg_sent_mute=-1,bg_sent_deaf=-1;
static uint64_t bg_handoff_until,bg_ui_next,bg_ui_started,bg_ui_ctl_tick;
#define BGGET(v) __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define BGSET(v,x) __atomic_store_n(&(v),(x),__ATOMIC_RELEASE)
int vf_bg_ui_active(void){return BGGET(bg_ui_on);}
int vf_bg_ui_ready(void){return BGGET(bg_ui_rx_ready);}
int vf_bg_ui_muted(void){return BGGET(bg_ui_mute);}
int vf_bg_ui_deafened(void){return BGGET(bg_ui_deaf);}
unsigned vf_bg_ui_elapsed(void){return (unsigned)BGGET(bg_ui_seconds);}
void vf_bg_ui_stop(void){BGSET(bg_ui_cancel,1);}
void vf_bg_ui_set_mute(int m){if(!m)BGSET(bg_ui_deaf,0);BGSET(bg_ui_mute,!!m);}
void vf_bg_ui_set_deaf(int d){BGSET(bg_ui_deaf,!!d);if(d)BGSET(bg_ui_mute,1);}
int vf_bg_ui_channel(char out[24]){
 if(!vf_bg_ui_active()||bg_ui_mux<0)return 0;
 sceKernelLockMutex(bg_ui_mux,1,NULL);memcpy(out,bg_ui_req.cid,24);sceKernelUnlockMutex(bg_ui_mux,1);
 return vf_bg_ui_active()&&vf_id(out);
}
int vf_bg_ui_p2p(void){if(bg_ui_mux<0)return 0;sceKernelLockMutex(bg_ui_mux,1,NULL);int p=!!(bg_ui_req.mic&VF_BG_P2P);sceKernelUnlockMutex(bg_ui_mux,1);return p;}
static void bg_ui_assign(const vf_bg_request *r){
 sceKernelLockMutex(bg_ui_mux,1,NULL);bg_ui_req=*r;sceKernelUnlockMutex(bg_ui_mux,1);
}
static void bg_ui_clear(void){
 BGSET(bg_ui_on,0);BGSET(bg_ui_rx_ready,0);BGSET(bg_ui_cancel,0);BGSET(bg_ui_seconds,0);bg_handoff=0;bg_ui_started=0;
}
static int bg_ui_control(const vf_bg_request *r){
 vf_bg_control ctl={0};unsigned char key[32]={0};
 ctl.tick=sceKernelGetSystemTimeWide();if(ctl.tick<=bg_ui_ctl_tick)ctl.tick=bg_ui_ctl_tick+1;
 ctl.mute=BGGET(bg_ui_mute);ctl.deaf=BGGET(bg_ui_deaf);memcpy(ctl.nonce,r->nonce,16);
 int ok=vf_bg_control_key(r->me,key)&&vf_bg_control_mac(&ctl,key,ctl.mac)&&vf_bg_publish(VF_BG_CONTROL_TMP,VF_BG_CONTROL,&ctl,sizeof ctl);
 vf_clear(key,sizeof key);if(ok){bg_ui_ctl_tick=ctl.tick;bg_sent_mute=ctl.mute;bg_sent_deaf=ctl.deaf;}return ok;
}
static int bg_prompt,bg_chord_held,bg_chord_release,bg_waiting;
static uint64_t bg_recover_since;
static int bg_recover_latched;
static SceUID bg_app_pin=-1;
static char bg_message[160]="";
static int bg_fail(int step,int rc,const char *msg){
 console_logf("[bg] launch step=%d rc=0x%08x",step,(unsigned)rc);
 snprintf(bg_message,sizeof bg_message,"Step %d: %s (0x%08x)",step,msg,(unsigned)rc);return 0;
}
static int bg_account_blocked(void){
#ifdef VF_BG_RECOVERY_ONLY
 return 0;
#else
 return vf_bg_ui_active()||vf_bg_busy();
#endif
}
static int bg_start_request(vf_bg_request r){
 int mic=!!(r.mic&VF_BG_MIC);
#ifdef VF_BG_RECOVERY_ONLY
 (void)mic;snprintf(bg_message,sizeof bg_message,"Background voice suspended. Use normal voice calls.");return 0;
#endif
#ifdef VF_BG_PREFLIGHT_ONLY
 if(mic){snprintf(bg_message,sizeof bg_message,"Mic disabled in crash isolation build. Press X for RTC preflight.");return 0;}
#endif
 console_logf("[bg] launch requested mic=%d",mic);
 if(settings_locked())return bg_fail(1,-1,"App is locked");
 if(tokenstore_protection()!=TOKENSTORE_AUTOMATIC||!tokenstore_unlocked())return bg_fail(2,-1,"Automatic unlocked vault required");
 if(mic&&g_settings.push_to_talk)return bg_fail(3,-1,"Disable push-to-talk for this test");
 r.issued=sceKernelGetSystemTimeWide();r.magic=VF_BG_MAGIC;
 int rc=sceKernelGetRandomNumber(r.nonce,sizeof r.nonce);
 if(rc<0||!vf_bg_mac(&r,r.mac)){vf_clear(&r,sizeof r);return bg_fail(5,rc<0?rc:-1,"Cannot authenticate request");}
 int dir_step=0;rc=vf_bg_prepare(&dir_step);if(rc<0){vf_clear(&r,sizeof r);return bg_fail(20+dir_step,rc,dir_step==1?"Cannot access ux0:data":"Cannot create ux0:data/VitaFlux-bg-v3");}
 // Only this isolated client creates the marker; never truncate an existing reservation.
 SceIoStat busy_stat={0};rc=sceIoGetstat(VF_BG_BUSY,&busy_stat);
 if(rc>=0){vf_clear(&r,sizeof r);return bg_fail(6,(int)0x80010011u,"Existing background reservation; stop or reboot");}
 if((unsigned)rc!=0x80010002u){vf_clear(&r,sizeof r);return bg_fail(6,rc,"Cannot inspect busy state");}
 int io_op=0;rc=vf_bg_write_rc(VF_BG_BUSY,&r.issued,sizeof r.issued,&io_op);
 if(rc<0){sceIoRemove(VF_BG_BUSY);vf_clear(&r,sizeof r);return bg_fail(30+io_op,rc,io_op==1?"Busy open failed":io_op==2?"Busy write failed":io_op==3?"Busy fd sync failed":io_op==4?"Busy close failed":"Busy volume sync failed");}
 sceIoRemove(VF_BG_STOP);sceIoRemove(VF_BG_STATE);sceIoRemove(VF_BG_KEEP);sceIoRemove(VF_BG_CONTROL);
 rc=vf_bg_write_rc(VF_BG_REQ,&r,sizeof r,&io_op);
 if(rc<0){sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);vf_clear(&r,sizeof r);return bg_fail(40+io_op,rc,io_op==1?"Request open failed":io_op==2?"Request write failed":io_op==3?"Request fd sync failed":io_op==4?"Request close failed":"Request volume sync failed");}
 bg_ui_ctl_tick=0;bg_sent_mute=bg_sent_deaf=-1;
 if(!bg_ui_control(&r)){sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);vf_clear(&r,sizeof r);return bg_fail(8,-1,"Cannot authorize audio controls");}
 bg_ui_assign(&r);vf_clear(&r,sizeof r);
 // Keep the application mount referenced while the native service starts.
 if(bg_app_pin<0)bg_app_pin=sceIoOpen("app0:data/cacert.pem",SCE_O_RDONLY,0);
 if(bg_app_pin<0){rc=bg_app_pin;sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);return bg_fail(9,rc,"Cannot retain app0 mount");}
 rc=sceSysmoduleLoadModule(SCE_SYSMODULE_BG_APP_UTIL);
 console_logf("[bg] launch step=%d rc=0x%08x",10,(unsigned)rc);
 if(rc>=0){rc=sceBgAppUtilStartBgApp(0);console_logf("[bg] launch step=%d rc=0x%08x",11,(unsigned)rc);}
 if(rc<0){sceIoClose(bg_app_pin);bg_app_pin=-1;sceIoRemove(VF_BG_REQ);sceIoRemove(VF_BG_BUSY);return bg_fail(11,rc,"Native background start failed");}
 bg_waiting=1;BGSET(bg_ui_on,1);
 #ifdef VF_BG_PREFLIGHT_ONLY
 snprintf(bg_message,sizeof bg_message,"RTC preflight running. Stay in this app. No call will start.");
#else
 snprintf(bg_message,sizeof bg_message,"Connecting in background. Wait for Ready before opening a game.");
#endif
 return 1;
}
/* Normal calls first ring/connect as usual. After media and the exact remote
 * participant are established, automatically switch the compatible DM to
 * the secondary process. No guild, PTT or protected-vault downgrade. */
static int bg_begin(vf_bg_request r,int target,int mute,int deaf){
 if(bg_ui_mux<0||settings_locked()||tokenstore_protection()!=TOKENSTORE_AUTOMATIC||!tokenstore_unlocked()||g_settings.push_to_talk)return 0;
 if(vf_bg_exists(VF_BG_BUSY))return bg_fail(6,-1,"Existing background reservation");
 int step=0,rc=vf_bg_prepare(&step);if(rc<0)return bg_fail(20+step,rc,"Background storage unavailable");
 BGSET(bg_ui_mute,!!mute||!!deaf);BGSET(bg_ui_deaf,!!deaf);BGSET(bg_ui_cancel,0);BGSET(bg_ui_rx_ready,0);
 r.mic=(!mute&&!deaf?VF_BG_MIC:0)|(target==3?VF_BG_P2P:0);
 if(target==2||target==3){
  if(!vf_bg_handoff_begin(&r))return bg_fail(4,-4,"Call changed before transfer");
  bg_ui_assign(&r);BGSET(bg_ui_on,1);bg_handoff=1;bg_handoff_until=sceKernelGetSystemTimeWide()+25000000ULL;
  snprintf(bg_message,sizeof bg_message,"Transferring call. Wait for Ready before pressing PS.");
  console_logf("[bg] handoff requested");return 1;
 }
 return bg_start_request(r);
}
static int bg_launch(int mic){
 vf_bg_request r={0};int target=vf_bg_target(r.me,r.cid,r.peer,0);
 if(target<=0)return bg_fail(4,target,target==-6?"Peer transport differs; wait for matching mode":target==-7?"Unexpected participant":target==-5?"Wait for friend to join":target==-4?"Wait until call is connected":"Open a private DM; check gateway and voice availability");
 return bg_begin(r,target,!mic,0);
}
static void bg_ui_tick(void){
 uint64_t now=sceKernelGetSystemTimeWide();if(now<bg_ui_next)return;bg_ui_next=now+250000ULL;
 if(vf_bg_ui_active()){
  if(BGGET(bg_ui_cancel)){
   if(bg_handoff){bg_ui_clear();console_logf("[bg] transfer canceled");return;}
   if(!vf_bg_stop())browser_notify(TR("Stop failed; fully power off","Falha ao encerrar; desligue completamente"));
   BGSET(bg_ui_cancel,0);
  }
  if(bg_handoff){
   int rc=vf_bg_handoff_poll(&bg_ui_req);
   if(rc==1){
    vf_bg_request r=bg_ui_req;r.mic=(r.mic&VF_BG_P2P)|(!BGGET(bg_ui_mute)&&!BGGET(bg_ui_deaf)?VF_BG_MIC:0);bg_handoff=0;
    if(!bg_start_request(r)){bg_ui_clear();int restored=vf_bg_reconnect_same(&r);browser_notify(restored?TR("Background failed; restoring same call","Segundo plano falhou; retomando mesma chamada"):TR("Background transfer failed; reconnect normally","Transferência falhou; reconecte normalmente"));}
   }else if(rc<0||now>=bg_handoff_until){bg_ui_clear();bg_fail(4,rc?rc:-4,"Transfer expired or peer left");browser_notify(TR("Background transfer canceled","Transferência cancelada"));}
   return;
  }
  if(!vf_bg_busy()){
   vf_bg_request r=bg_ui_req;vf_bg_state ended={0};int restore=!bg_ui_started&&!vf_bg_stopped()&&vf_bg_read(VF_BG_STATE,&ended,sizeof ended)&&ended.stage==5&&ended.rc<0&&vf_bg_same(ended.nonce,r.nonce,16);
   bg_ui_clear();if(restore){int restored=vf_bg_reconnect_same(&r);browser_notify(restored?TR("Background failed; restoring same call","Segundo plano falhou; retomando mesma chamada"):TR("Background failed; reconnect manually","Segundo plano falhou; reconecte manualmente"));}return;
  }
  vf_bg_state st={0};int fresh=vf_bg_read(VF_BG_STATE,&st,sizeof st)&&vf_bg_same(st.nonce,bg_ui_req.nonce,16)&&now>=st.tick&&now-st.tick<5000000ULL;
  int ready=fresh&&st.stage==3;BGSET(bg_ui_rx_ready,ready);
  if(ready&&!bg_ui_started){bg_ui_started=now;browser_notify(TR("Background voice ready - PS is safe to test","Segundo plano pronto - teste o botão PS"));}
  if(bg_ui_started)BGSET(bg_ui_seconds,(int)((now-bg_ui_started)/1000000ULL));
  if(!vf_bg_stopped()&&(bg_sent_mute!=BGGET(bg_ui_mute)||bg_sent_deaf!=BGGET(bg_ui_deaf))){
   if(!bg_ui_control(&bg_ui_req)){vf_bg_stop();browser_notify(TR("Voice control failed; stopping for safety","Falha no controle; encerrando por segurança"));}
  }
  return;
 }
 if(!voice_active()){bg_auto_attempted=0;return;}
 if(bg_auto_attempted||bg_prompt||browser_video_modal_active()||vf_video_camera_wanted()||vf_video_camera_active()||vf_video_watching()||g_settings.push_to_talk||settings_locked()||tokenstore_protection()!=TOKENSTORE_AUTOMATIC||!tokenstore_unlocked()||vf_bg_exists(VF_BG_BUSY))return;
 vf_bg_request r={0};int target=vf_bg_target(r.me,r.cid,r.peer,1);
 if(target!=2&&target!=3)return;
 bg_auto_attempted=1;
 int mute=vf_native_voice_muted(),deaf=vf_native_voice_deafened();
 if(bg_begin(r,target,mute,deaf))browser_notify(TR("Moving voice to background; wait for ready","Transferindo voz; aguarde ficar pronto"));
}
/* Manual recovery only after a full reboot. Verify lookup works for this
 * foreground process and require explicit NOT_FOUND for the secondary title.
 * Unknown errors or a current launch never permit clearing the reservation. */
static void bg_recover(void){
 if((bg_waiting||bg_app_pin>=0)&&!vf_bg_exists(VF_BG_STOP)&&vf_bg_busy()){snprintf(bg_message,sizeof bg_message,"Current launch pending. Stop or reboot first.");return;}
 vf_bg_state st={0};uint64_t t=sceKernelGetSystemTimeWide();
 if(vf_bg_read(VF_BG_STATE,&st,sizeof st)&&st.stage!=5&&t>=st.tick&&t-st.tick<10000000ULL){snprintf(bg_message,sizeof bg_message,"Recent service activity. Do not clear reservation.");return;}
 SceUID self=-1,service=-1;
 int sr=sceAppMgrGetIdByName(&self,APP_TITLEID);
 int br=sceAppMgrGetIdByName(&service,"VFLX00142");
 console_logf("[bg] recovery lookup self=0x%08x service=0x%08x",(unsigned)sr,(unsigned)br);
 if(sr!=0||self<=0||(unsigned)br!=0x80802012u){snprintf(bg_message,sizeof bg_message,"Recovery refused: service absence not confirmed (0x%08x). Reboot; use VitaShell.",(unsigned)br);return;}
 sceIoRemove(VF_BG_KEEP);sceIoRemove(VF_BG_KEEP_TMP);
 int rc=sceIoRemove(VF_BG_REQ);if(rc<0&&(unsigned)rc!=0x80010002u){bg_fail(51,rc,"Cannot remove stale request");return;}
 rc=sceIoRemove(VF_BG_STOP);if(rc<0&&(unsigned)rc!=0x80010002u){bg_fail(52,rc,"Cannot remove stale stop");return;}
 rc=sceIoRemove(VF_BG_BUSY);if(rc<0&&(unsigned)rc!=0x80010002u){bg_fail(53,rc,"Cannot remove stale reservation");return;}
 bg_waiting=0;bg_ui_clear();if(bg_app_pin>=0){sceIoClose(bg_app_pin);bg_app_pin=-1;}
 console_logf("[bg] reservation recovery complete");
 snprintf(bg_message,sizeof bg_message,"Reservation cleared. Release buttons, then press X.");
}
static int bg_input(unsigned e,unsigned buttons){
#ifdef VF_BG_RECOVERY_ONLY
 (void)e;(void)buttons;return 0;
#endif
 const unsigned chord=SCE_CTRL_START|SCE_CTRL_LTRIGGER|SCE_CTRL_RTRIGGER;
 int held=(buttons&chord)==chord;
 if(held&&!bg_chord_held){bg_prompt=1;bg_chord_release=1;console_logf("[bg] panel opened");console_logf("[bg] panel status busy=%d mic_test=%d",vf_bg_busy(),voice_mic_test_active());}
 bg_chord_held=held;
 if(bg_waiting&&!vf_bg_busy()){
  vf_bg_state st={0};bg_waiting=0;bg_ui_clear();
  if(vf_bg_read(VF_BG_STATE,&st,sizeof st)){if(st.stage==5&&st.rc==100)snprintf(bg_message,sizeof bg_message,"RTC preflight passed. No call or audio was started.");else snprintf(bg_message,sizeof bg_message,"Service ended: stage %u / rc %d",st.stage,st.rc);}
  else snprintf(bg_message,sizeof bg_message,"Service ended without status. Check diagnostic logs.");
  if(bg_app_pin>=0){sceIoClose(bg_app_pin);bg_app_pin=-1;}
 }
 if(!bg_prompt){bg_recover_since=0;bg_recover_latched=0;return 0;}
 if(bg_chord_release){if(buttons&chord)return 1;bg_chord_release=0;console_logf("[bg] chord released");}
 if(e&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE|SCE_CTRL_CIRCLE|SCE_CTRL_SQUARE))console_logf("[bg] panel action=0x%08x",(unsigned)(e&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE|SCE_CTRL_CIRCLE|SCE_CTRL_SQUARE)));
 if(vf_bg_exists(VF_BG_BUSY)){
  const unsigned recovery=SCE_CTRL_SELECT|SCE_CTRL_SQUARE;
  if((buttons&recovery)==recovery){uint64_t t=sceKernelGetSystemTimeWide();if(!bg_recover_since)bg_recover_since=t;if(!bg_recover_latched&&t-bg_recover_since>=3000000ULL){bg_recover_latched=1;bg_recover();bg_chord_release=1;}return 1;}
  bg_recover_since=0;bg_recover_latched=0;
  if(e&SCE_CTRL_SQUARE){int stopped=vf_bg_stop();console_logf("[bg] stop requested rc=%d",stopped);snprintf(bg_message,sizeof bg_message,stopped?"Stop requested. Wait for service to finish.":"Stop write failed. Fully power off the Vita.");}
  else if(e&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE)){console_logf("[bg] launch blocked by busy marker");snprintf(bg_message,sizeof bg_message,"Busy marker blocks test. Stop first; if stale, reboot and remove busy in VitaShell.");}
  else if(e&SCE_CTRL_CIRCLE)bg_prompt=0;
 }else if(e&SCE_CTRL_CIRCLE)bg_prompt=0;
 else if(e&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE)){if(bg_handoff)snprintf(bg_message,sizeof bg_message,"Transfer in progress");else bg_launch(!!(e&SCE_CTRL_TRIANGLE));}
 return 1;
}
static void bg_draw(void){
 vf_bg_state st={0};uint64_t now=sceKernelGetSystemTimeWide();int active=vf_bg_exists(VF_BG_BUSY),fresh=vf_bg_read(VF_BG_STATE,&st,sizeof st)&&now>=st.tick&&now-st.tick<5000000ULL;
 vita2d_set_clear_color(COL_CHAT);vita2d_start_drawing();vita2d_clear_screen();
 ui_text_bold(32,38,FS_TITLE,COL_TEXT_BRIGHT,"VitaFluxer - Background voice (experimental)");
 if(active){
  ui_text_clip(32,100,FS_BODY,COL_TEXT_BRIGHT,fresh&&st.stage==3?"Ready - press PS and open a game":fresh?(st.stage==6?"RTC preflight: no call or audio":"Connecting / stopping..."):"Waiting for service heartbeat...",896);
  char line[160];snprintf(line,sizeof line,"Stage %u | RX %u | Mic %s | rc %d",st.stage,st.rx,st.mic?"ON":"muted",st.rc);ui_text_clip(32,150,FS_BODY,COL_TEXT,line,896);
  ui_text_clip(32,210,FS_BODY,COL_TEXT_MUTED,"Square: stop | Circle: return to chat | Keep LiveArea card.",896);
  ui_text_clip(32,250,FS_SMALL,COL_TEXT_MUTED,fresh?"Service heartbeat detected. Do not remove busy.":"No fresh heartbeat. Plugin can restore a previously connected call.",896);
  ui_text_clip(32,280,FS_SMALL,COL_TEXT_MUTED,"Stop first; after full reboot hold SELECT + Square for 3 seconds to clear stale reservation.",896);
 }else{
  #ifdef VF_BG_PREFLIGHT_ONLY
  ui_text_clip(32,100,FS_BODY,COL_TEXT_BRIGHT,"Open an idle one-to-one DM. No friend needs to start a call.",896);
#else
  ui_text_clip(32,100,FS_BODY,COL_TEXT_BRIGHT,"Open a friend's DM while they are already in a conventional call.",896);
#endif
  #ifdef VF_BG_PREFLIGHT_ONLY
  ui_text_clip(32,150,FS_BODY,COL_TEXT,"X: RTC preflight only | Triangle: disabled | Circle: cancel",896);
#else
  ui_text_clip(32,150,FS_BODY,COL_TEXT,"X: listen only | Triangle: mic + recovery consent | Circle: cancel",896);
#endif
  #ifdef VF_BG_PREFLIGHT_ONLY
  ui_text_clip(32,200,FS_SMALL,COL_TEXT_MUTED,"Crash isolation: stay in app. Do not open a game. No actual voice call.",896);
#else
  ui_text_clip(32,200,FS_SMALL,COL_TEXT_MUTED,"No P2P/video. Optional plugin restores same call (including mic). Max 5 min.",896);
#endif
 }
 ui_text_clip(32,320,FS_SMALL,COL_TEXT_BRIGHT,bg_message,896);
 char logline[160];if(vf_log_health()<0)snprintf(logline,sizeof logline,"Main logger failed: 0x%08x",(unsigned)vf_log_error());else snprintf(logline,sizeof logline,"Main log: ux0:data/VitaFlux/logs/ or VitaFlux-diagnostics");ui_text_clip(32,410,FS_SMALL,COL_TEXT_MUTED,logline,896);
 ui_text_clip(32,440,FS_SMALL,COL_TEXT_MUTED,"Service logs: ux0:data/VitaFlux-bg-v3/logs/",896);
 vita2d_end_drawing();vita2d_swap_buffers();
}

extern void vf_rtc_pthread_boot(void);
int main(void){
 if(!update_recover_startup()){sceKernelExitProcess(0);return 0;}
 vf_log_init();console_logf("[ui] startup");bg_ui_mux=sceKernelCreateMutex("vf_bg_ui",0,0,NULL);
 vf_rtc_pthread_boot();vf_native_voice_init_controls();vf_video_cap_init();
 sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),SCE_KERNEL_CPU_MASK_USER_0);
 if(vita2d_init_advanced_with_msaa(16*1024*1024,SCE_GXM_MULTISAMPLE_2X)<0){console_logf("[gpu] init failed");return 1;}
 console_logf("[gpu] pool=16 MiB MSAA=2x");char a[256],b[256],c[256];net_app_path(a,sizeof a,"data/fonts/Inter-Regular.ttf");net_app_path(b,sizeof b,"data/fonts/Inter-SemiBold.ttf");net_app_path(c,sizeof c,"data/emoji_atlas.png");if(!ui_init(a,b,c)){vita2d_fini();return 1;}
 settings_load();draw_brand_splash();update_confirm_boot();sounds_init();settings_apply_mic_source();if(!unlock_app()){sceKernelExitProcess(0);return 0;}vault_ok=startup_vault();vf_log_retry();int add=take_add_account();console_logf("[vault] open result=%d",vault_ok);if(!add&&vault_ok&&tokenstore_load(s.token,sizeof s.token)&&vf_token(s.token)){snprintf(status,sizeof status,"Restoring saved session...");}else{vf_clear(s.token,sizeof s.token);if(!vault_ok)snprintf(status,sizeof status,"Storage unavailable; login may be temporary");}int net=net_init();console_logf("[net] init=%d",net);if(net<0)snprintf(status,sizeof status,"Network init failed");else{char ca[256];net_app_path(ca,sizeof ca,"data/cacert.pem");ca_bundle_init(ca);if(ca_bundle_get())update_start(ca);}unsigned prev=0;int run=1;int down=0,sx=0,sy=0,py=0,drag=0;vf_touch_gesture hold={0};int touch_mode=-1,touch_guard=0;uint64_t stats_at=0,last_stamp=0;unsigned samples=0,contacts=0,fresh=0;int last_touch_error=0,home_sampling_logged=0;sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);int touch_init=sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);console_logf("[touch] home sampling start rc=%d",touch_init);
 int call_locked=0,call_guard=0;uint64_t power_next=0,unlock_start=0;
 while(run){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);unsigned e=p.buttons&~prev;prev=p.buttons;
 if(stage==2)bg_ui_tick();
 if(stage==2&&!call_locked&&!call_guard&&!inlinekbd_active()&&!browser_video_modal_active()&&bg_input(e,p.buttons)){voice_audio_ptt_set(0);down=0;if(bg_prompt)bg_draw();else draw();sceKernelDelayThread(16000);continue;}
 uint64_t power_now=sceKernelGetSystemTimeWide();
 if(stage==2&&voice_active()){if(power_now>=power_next){sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);power_next=power_now+10000000ULL;}}else power_next=0;
 if(stage==2&&browser_wants_call_screen_lock()&&voice_media_ready()&&!browser_video_modal_active()&&!inlinekbd_active()){call_locked=1;unlock_start=0;down=0;touch_mode=-1;voice_audio_ptt_set(0);vita2d_start_drawing();vita2d_clear_screen();vita2d_draw_rectangle(0,0,960,544,0xff000000);vita2d_end_drawing();vita2d_swap_buffers();scePowerRequestDisplayOff();}
 if(call_locked){voice_audio_ptt_set(0);down=0;if(p.buttons&SCE_CTRL_START){if(!unlock_start)unlock_start=power_now;}else unlock_start=0;if(!voice_active()||(unlock_start&&power_now-unlock_start>=1000000ULL)){call_locked=0;call_guard=1;scePowerRequestDisplayOn();browser_notify(TR("Screen unlocked","Tela desbloqueada"));}else{sceKernelDelayThread(20000);continue;}}
 if(call_guard){touch_mode=-1;SceTouchData lt={0};int held=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&lt,1)>0&&lt.reportNum>0;if(!p.buttons&&!held)call_guard=0;down=0;voice_audio_ptt_set(0);sceKernelDelayThread(20000);continue;}
 if(stage<2){if(e&SCE_CTRL_CIRCLE){if(stage==1||auth_thread>=0)cancel();else run=0;}else if(e&SCE_CTRL_CROSS){auth_auto=1;auth_next=0;}if(net>=0)auth_tick();}
 else{
 static int cache_account_ready=0;if(!cache_account_ready){char uid[24];store_lock();snprintf(uid,sizeof uid,"%s",store_me_id());store_unlock();if(vf_id(uid)){imagecache_set_account(uid);cache_account_ready=1;console_logf("[media] image cache account ready");}}
 if(vf_loading_pending()){imagecache_pump();draw();sceKernelDelayThread(16000);continue;}
 if(remember_account&&tokenstore_unlocked()){char uid[24],nm[96],av[40];store_lock();snprintf(uid,sizeof uid,"%s",store_me_id());snprintf(nm,sizeof nm,"%s",store_me_name());snprintf(av,sizeof av,"%s",store_me_avatar());store_unlock();if(vf_id(uid)){remember_account=0;tokenstore_save_account(s.token,nm,uid,av);}}
 voice_audio_ptt_set(!inlinekbd_active()&&!browser_video_modal_active()&&voice_active()&&(p.buttons&SCE_CTRL_SELECT));
 extern int vf_incoming_silent(void);
 sounds_ring(voice_incoming(NULL)&&!vf_incoming_silent());sounds_ringback(voice_outgoing_waiting());
 browser_gpu_maintenance();imagecache_pump();
 SceTouchData t={0};int touch_rc=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&t,1);int touch=touch_rc>0&&t.reportNum>0;
 int mode=browser_video_modal_active()?1:inlinekbd_active()?2:0;uint64_t touch_now=clock_ms();
 if(mode!=touch_mode){touch_guard=touch_mode>=0&&down;down=0;drag=0;hold=(vf_touch_gesture){0};touch_mode=mode;}
 if(touch_rc>0){samples++;if(touch)contacts++;if(t.timeStamp!=last_stamp){fresh++;last_stamp=t.timeStamp;}if(!home_sampling_logged){console_logf("[touch] first sample contacts=%u",(unsigned)t.reportNum);home_sampling_logged=1;}}
 else if(touch_rc!=last_touch_error){console_logf("[touch] sample rc=%d",touch_rc);last_touch_error=touch_rc;}
 if(!stats_at)stats_at=touch_now;if(touch_now-stats_at>=5000){console_logf("[touch] samples=%u contact=%u fresh=%u",samples,contacts,fresh);stats_at=touch_now;samples=contacts=fresh=0;}
 if(touch_guard&&touch_rc>0&&!touch)touch_guard=0;
 if(browser_video_modal_active()){
 if(touch){int x=t.report[0].x*960/1920,y=t.report[0].y*544/1088;
   if(!down){sx=x;sy=y;drag=0;}else if(abs(x-sx)>10||abs(y-sy)>10)drag=1;
   down=1;
 }else if(down){int tap=!drag;down=0;drag=0;if(tap)browser_video_modal_input(0,sx,sy,true);}
 else browser_video_modal_input(e,0,0,false);
}
 else if(!inlinekbd_active()){
 /* A touch gesture owns this frame, including release. Do not dispatch a
    second button action after a blocking recorder or native picker returns. */
 if(touch_guard){/* Wait for the previous modal's finger to lift. */}
 else if(touch_rc<=0){if(!down)browser_input(e,p.buttons,(int)p.ly-128);}
 else if(touch||down){
   if(touch){
     int x=t.report[0].x/2,y=t.report[0].y/2;
     if(!down){browser_scroll_cancel();sx=x;sy=py=y;drag=0;vf_touch_begin(&hold,x,y,touch_now);hold.contact_id=t.report[0].id;console_logf("[touch] contact begin");}
     else if(!drag&&!hold.opened){
       if(t.reportNum!=1||t.report[0].id!=hold.contact_id){drag=2;console_logf("[touch] contact cancelled multi_or_changed");}
       else if(vf_touch_move(&hold,x,y)){drag=1;console_logf("[touch] contact became drag ms=%u",(unsigned)vf_touch_elapsed(&hold,touch_now));}
       else if(vf_touch_due(&hold,touch_now)){
         int result=browser_long_press(hold.x,hold.y);hold.next_attempt=touch_now+100;
         if(!hold.attempted){hold.attempted=1;console_logf("[touch] hold dispatch result=%d",result);}
         if(result>0){hold.opened=1;console_logf("[touch] long press opened ms=%u",(unsigned)vf_touch_elapsed(&hold,touch_now));}
       }
     }
     hold.release_at=0;
     if(drag==1&&!hold.opened&&abs(y-py)>=3){browser_touch(x,y,y-py,false);py=y;}
     down=1;
   }else if(vf_touch_release_ready(&hold,touch_now)){
     unsigned elapsed=(unsigned)vf_touch_elapsed(&hold,hold.release_at);
     if(!drag&&!hold.opened&&elapsed>=VF_TOUCH_HOLD_MS){
       int result=browser_long_press(hold.x,hold.y);hold.opened=result>0;
       console_logf("[touch] hold dispatch result=%d",result);
       console_logf("[touch] release hold ms=%u opened=%d",elapsed,hold.opened);
     }
     int tap=!drag&&!hold.opened&&elapsed<VF_TOUCH_HOLD_MS;
     console_logf("[touch] contact end ms=%u opened=%d",elapsed,hold.opened);
     if(drag==1&&!hold.opened)browser_scroll_release();else browser_scroll_cancel();down=0;drag=0;if(tap)browser_touch(sx,sy,0,true);
   }
 }else{browser_input(e,p.buttons,(int)p.ly-128);}
 /* Re-sample after blocking modal handlers to discard the stop/send press. */
 SceCtrlData after={0};sceCtrlPeekBufferPositive(0,&after,1);prev=after.buttons;
 }else{if(touch&&!down&&!inlinekbd_system_modal())inlinekbd_format_touch(t.report[0].x/2,t.report[0].y/2);down=touch;}
 extern int vf_browser_update_relaunch(void);if(vf_browser_update_relaunch()){relaunch=1;run=0;}
 char switch_token[512]={0};if(browser_pending_switch(switch_token,sizeof switch_token)){if(voice_active()||bg_account_blocked())browser_notify(TR("Leave the call before switching accounts","Saia da chamada antes de trocar de conta"));else if(tokenstore_unlocked()&&vf_token(switch_token)&&tokenstore_save(switch_token)){voice_leave();relaunch=1;run=0;}else browser_notify(TR("Could not select saved account","Não foi possível selecionar a conta"));}vf_clear(switch_token,sizeof switch_token);
 int wants_logout=browser_wants_logout();if(wants_logout&&bg_account_blocked()){browser_notify(TR("Stop background voice before logging out","Encerre a chamada em segundo plano antes de sair"));}else if(wants_logout){char check[512]={0},uid[24];store_lock();snprintf(uid,sizeof uid,"%s",store_me_id());store_unlock();if(tokenstore_unlocked()){accounts_remove(uid);tokenstore_clear();}if(tokenstore_unlocked()&&tokenstore_load(check,sizeof check)){vf_clear(check,sizeof check);browser_notify("Could not clear saved session; try again");}else{vf_clear(check,sizeof check);console_logf("[vault] explicit logout");json_t *j=vf_request(&s,"POST","/v1/auth/logout",NULL,1);if(j)json_decref(j);run=0;}}else if(browser_wants_add_account()){if(voice_active()||bg_account_blocked())browser_notify(TR("Leave the call before adding an account","Saia da chamada antes de adicionar conta"));else if(tokenstore_unlocked()&&request_add_account()){relaunch=1;run=0;}else browser_notify(TR("Could not start account linking","Não foi possível iniciar vínculo da conta"));}
 }
 draw();if(stage==2&&!vf_loading_pending()){browser_ime_pump();if(g_settings.perf_overlay||console_perf_logging())perf_sample();if(g_settings.low_battery&&!p.buttons&&!down&&!voice_active()&&!browser_video_modal_active()&&!inlinekbd_active()&&!browser_wants_redraw())sceKernelDelayThread(40000);}}
 if(stage==2){tokenstore_lock();vf_clear(&s,sizeof s);console_logf("[ui] exit");if(relaunch)sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);sceKernelExitProcess(0);return 0;}
 if(auth_thread>=0){auth_cancelled=1;sceKernelWaitThreadEnd(auth_thread,NULL,NULL);sceKernelDeleteThread(auth_thread);vf_clear(&auth_copy,sizeof auth_copy);}if(stage==1)cancel();if(vf_loading_tried)vf_loading_release();tokenstore_lock();vf_clear(&s,sizeof s);reset(&guilds,NULL);reset(&channels,NULL);reset(&messages,NULL);inlinekbd_close();if(net>=0)net_finish();ui_fini();vita2d_fini();console_logf("[ui] exit");sceKernelExitProcess(0);return 0;
}
