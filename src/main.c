#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <vita2d.h>
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fluxer.h"
#include "console.h"
void vf_log_init(void);
#include "net_common.h"
#include "model/settings.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "ui/inlinekbd.h"
static vf_session s;
static json_t *guilds,*channels,*messages;
static char status[160]="Press X to connect",user[96],channelid[24];
static int stage=0,focus=0,gi=0,ci=0,mi=0,light=0,compose=0;
static unsigned long long last_poll;
static const char *field(json_t *j,const char *k){const char *v=json_string_value(json_object_get(j,k));return v?v:"";}
static int count(json_t *j){size_t n=json_array_size(j);return n>200?200:(int)n;}
static void reset(json_t **p,json_t *v){if(*p)json_decref(*p);*p=v;}
static void err(const char *what){if(s.http==-10)snprintf(status,sizeof status,"%s: Wi-Fi disconnected",what);else if(s.http==-12)snprintf(status,sizeof status,"%s: invalid server document",what);else if(s.http<0)snprintf(status,sizeof status,"%s: network error %ld (see log.txt)",what,s.http);else snprintf(status,sizeof status,"%s: HTTP %ld",what,s.http);if(s.http==401&&s.token[0]){vf_clear(s.token,sizeof s.token);stage=0;reset(&guilds,NULL);reset(&channels,NULL);reset(&messages,NULL);}}
static void guild_list(void){json_t *j=vf_request(&s,"GET","/v1/users/@me/guilds",NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Communities");return;}reset(&guilds,j);gi=ci=mi=0;stage=2;snprintf(status,sizeof status,"Connected / X opens community");}
static void begin(void){if(!vf_discover(&s)){err("Discovery");return;}json_t *b=json_object(),*j=vf_request(&s,"POST","/v1/auth/handoff/initiate",b,0);json_decref(b);if(!j||!vf_handoff(&s,j)){if(j)json_decref(j);err("Sign-in initiation");return;}json_decref(j);stage=1;last_poll=0;snprintf(status,sizeof status,"Approve on an already signed-in Fluxer device");}
static void poll(void){unsigned long long t=sceKernelGetProcessTimeWide()/1000ull;if(last_poll&&t-last_poll<2500)return;last_poll=t;char path[128];snprintf(path,sizeof path,"/v1/auth/handoff/%s/status",s.code);json_t *b=json_pack("{s:s}","poll_secret",s.secret),*j=vf_request(&s,"POST",path,b,0);json_decref(b);if(!j){err("Check approval");return;}int rc=vf_poll(&s,j);json_decref(j);if(rc==0){snprintf(status,sizeof status,"Still pending. Press X after approval.");return;}if(rc<0){stage=0;vf_clear(s.secret,sizeof s.secret);vf_clear(s.code,sizeof s.code);snprintf(status,sizeof status,"Sign-in ended; start again.");return;}stage=2;j=vf_request(&s,"GET","/v1/users/@me",NULL,1);if(!j){err("Profile");return;}snprintf(user,sizeof user,"%s",field(j,"username"));json_decref(j);guild_list();}
static void cancel(void){if(s.code[0]&&s.secret[0]){char path[128];snprintf(path,sizeof path,"/v1/auth/handoff/%s",s.code);json_t *b=json_pack("{s:s}","poll_secret",s.secret),*j=vf_request(&s,"DELETE",path,b,0);json_decref(b);if(j)json_decref(j);}vf_clear(s.secret,sizeof s.secret);vf_clear(s.code,sizeof s.code);stage=0;snprintf(status,sizeof status,"Cancelled");}
static void open_guild(int dm){char path[160];if(dm)snprintf(path,sizeof path,"/v1/users/@me/channels");else{const char *id=field(json_array_get(guilds,gi),"id");if(!vf_id(id))return;snprintf(path,sizeof path,"/v1/guilds/%s/channels",id);}json_t *j=vf_request(&s,"GET",path,NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Channels");return;}json_t *a=json_array();size_t i;json_t *v;json_array_foreach(j,i,v){int type=(int)json_integer_value(json_object_get(v,"type"));if(vf_id(field(v,"id"))&&(type==0||type==1||type==3||type==5))json_array_append(a,v);if(json_array_size(a)>=200)break;}json_decref(j);reset(&channels,a);reset(&messages,NULL);channelid[0]=0;ci=mi=0;focus=1;snprintf(status,sizeof status,"Select a text channel");}
static void refresh(void){if(!vf_id(channelid))return;char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages?limit=30",channelid);json_t *j=vf_request(&s,"GET",p,NULL,1);if(!json_is_array(j)){if(j)json_decref(j);err("Messages");return;}reset(&messages,j);mi=0;focus=2;snprintf(status,sizeof status,"Loaded / SELECT refresh / Square compose");}
static void open_channel(void){const char *id=field(json_array_get(channels,ci),"id");if(!vf_id(id))return;snprintf(channelid,sizeof channelid,"%s",id);refresh();}
static void send_msg(const char *msg){if(!vf_id(channelid)||!*msg)return;char p[128];snprintf(p,sizeof p,"/v1/channels/%s/messages",channelid);json_t *b=json_pack("{s:s,s:{s:[]}}","content",msg,"allowed_mentions","parse");if(!b)return;json_t *j=vf_request(&s,"POST",p,b,1);json_decref(b);if(!j){err("Send failed; not retried");return;}json_decref(j);refresh();}
static const char *ch_name(json_t *c){const char *name=field(c,"name");if(*name)return name;name=field(json_array_get(json_object_get(c,"recipients"),0),"username");return *name?name:"Direct message";}
static void draw(void){
 vita2d_set_clear_color(COL_CHAT);vita2d_start_drawing();vita2d_clear_screen();
 ui_rect(0,0,960,52,COL_TOPBAR);ui_avatar_placeholder(30,26,19,"F",COL_BLURPLE);ui_text_bold(59,12,FS_TITLE,COL_TEXT_BRIGHT,"VitaFlux");ui_text_clip(680,16,FS_SMALL,COL_TEXT_MUTED,stage==2?user:"Independent Fluxer client",260);
 if(stage<2){ui_rounded_rect(120,100,720,320,14,COL_ELEVATED);ui_text_bold(150,130,FS_TITLE,COL_TEXT_BRIGHT,stage==1?"Link this device":"Connect to Fluxer");ui_text_clip(150,185,FS_BODY,COL_TEXT,status,660);if(stage==1){ui_text_bold(150,230,38,COL_BLURPLE,s.code);ui_text(150,300,FS_SMALL,COL_TEXT_MUTED,"Enter this code on your signed-in Fluxer device.");ui_text(150,330,FS_SMALL,COL_TEXT_MUTED,"X Check approval / O Cancel");}else ui_text(150,245,FS_BODY,COL_TEXT_MUTED,"X Start secure sign-in");}
 else{ui_rect(0,52,76,447,COL_GUILDBAR);ui_rect(76,52,234,447,COL_SIDEBAR);ui_rect(310,52,650,46,COL_TOPBAR);
  int gt=gi>6?gi-6:0;for(int i=gt;i<count(guilds)&&i<gt+7;i++){int y=84+(i-gt)*56;json_t *g=json_array_get(guilds,i);if(i==gi&&focus==0)ui_rounded_rect(5,y-24,65,49,8,COL_SELECTED);ui_avatar_placeholder(37,y,20,field(g,"name"),i==gi?COL_BLURPLE:COL_ELEVATED);}
  ui_text_bold_clip(90,67,FS_HEADER,COL_TEXT_BRIGHT,field(json_array_get(guilds,gi),"name"),210);
  int ct=ci>9?ci-9:0;for(int i=ct;i<count(channels)&&i<ct+10;i++){int y=109+(i-ct)*37;if(i==ci&&focus==1)ui_rounded_rect(82,y-4,220,34,6,COL_SELECTED);ui_text_clip(94,y,FS_CHANNEL,COL_TEXT,ch_name(json_array_get(channels,i)),198);}
  ui_text_bold_clip(324,64,FS_HEADER,COL_TEXT_BRIGHT,channelid[0]?ch_name(json_array_get(channels,ci)):"Select a conversation",620);
  int mt=mi;for(int i=mt;i<count(messages)&&i<mt+5;i++){json_t *m=json_array_get(messages,i),*a=json_object_get(m,"author");int y=112+(i-mt)*67;ui_avatar_placeholder(341,y+18,17,field(a,"username"),COL_BLURPLE);ui_text_bold_clip(368,y,FS_SMALL,COL_TEXT_BRIGHT,field(a,"username"),560);ui_text_clip(368,y+25,FS_BODY,COL_TEXT,field(m,"content"),568);}
  ui_rounded_rect(324,455,620,37,8,COL_ELEVATED);ui_text_clip(339,463,FS_SMALL,COL_TEXT_MUTED,status,590);}
 ui_rect(0,500,960,44,COL_TOPBAR);ui_text_clip(14,511,FS_SMALL,COL_TEXT_MUTED,stage==2?"L/R focus  X Open  O Exit  Square Type  Select Refresh  Triangle DMs  Start Theme":"X Continue   O Back",932);
 if(inlinekbd_active())inlinekbd_draw("Message");
 vita2d_end_drawing();inlinekbd_present();vita2d_swap_buffers();
}
int main(void){
 vf_log_init();console_logf("[ui] startup");
 if(vita2d_init()<0)return 1;char a[256],b[256],c[256];net_app_path(a,sizeof a,"data/fonts/Inter-Regular.ttf");net_app_path(b,sizeof b,"data/fonts/Inter-SemiBold.ttf");net_app_path(c,sizeof c,"data/emoji_atlas.png");if(!ui_init(a,b,c)){vita2d_fini();return 1;}
 theme_apply_all();g_pal.blurple=RGBA8(88,135,255,255);int net=net_init();console_logf("[net] init=%d",net);if(net<0)snprintf(status,sizeof status,"Network init failed");unsigned prev=0;int run=1;
 while(run){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);unsigned e=p.buttons&~prev;prev=p.buttons;
 if(inlinekbd_active()){int result=inlinekbd_pump();if(result==1&&compose)send_msg(inlinekbd_text());if(result){compose=0;inlinekbd_wipe();}}
 else if(stage<2){if(e&SCE_CTRL_CIRCLE){if(stage==1)cancel();else run=0;}else if(e&SCE_CTRL_CROSS&&net>=0){if(stage==0)begin();else poll();}}
 else{if(e&SCE_CTRL_CIRCLE){run=0;}if(e&SCE_CTRL_LTRIGGER)focus=(focus+2)%3;if(e&SCE_CTRL_RTRIGGER)focus=(focus+1)%3;int d=(e&SCE_CTRL_UP)?-1:(e&SCE_CTRL_DOWN)?1:0;int *idx=focus==0?&gi:focus==1?&ci:&mi;int n=count(focus==0?guilds:focus==1?channels:messages);if(d&&n){*idx+=d;if(*idx<0)*idx=0;if(*idx>=n)*idx=n-1;}
 if(e&SCE_CTRL_CROSS){if(focus==0)open_guild(0);else if(focus==1)open_channel();}
 if(e&SCE_CTRL_TRIANGLE)open_guild(1);if(e&SCE_CTRL_SELECT){if(channelid[0])refresh();else guild_list();}if(e&SCE_CTRL_SQUARE&&channelid[0]){compose=inlinekbd_open("");}if(e&SCE_CTRL_START){light=!light;theme_set(light);g_pal.blurple=RGBA8(88,135,255,255);}}
 draw();}
 if(stage==1)cancel();if(s.token[0]){json_t *j=vf_request(&s,"POST","/v1/auth/logout",NULL,1);if(j)json_decref(j);}vf_clear(&s,sizeof s);reset(&guilds,NULL);reset(&channels,NULL);reset(&messages,NULL);inlinekbd_close();if(net>=0)net_finish();ui_fini();vita2d_fini();console_logf("[ui] exit");sceKernelExitProcess(0);return 0;
}
