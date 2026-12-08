#include "flux_expressions.h"
#include "ui/ime.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "ui/phosphor.h"
#include "ui/imagecache.h"
#include "model/settings.h"
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define COLS 5
#define ROWS 3
#define PAGE (COLS*ROWS)
static void fit(vita2d_texture *t,int x,int y,int w,int h){
 if(!t)return;float a=vita2d_texture_get_width(t),b=vita2d_texture_get_height(t);if(a<=0||b<=0)return;
 float z=w/a;if(h/b<z)z=h/b;vita2d_draw_texture_scale(t,x+(w-a*z)/2,y+(h-b*z)/2,z,z);
}
void vf_expression_modal(const char *cid,const char *gid){
 char channel[24],guild[24],query[256]="";snprintf(channel,sizeof channel,"%s",cid?cid:"");snprintf(guild,sizeof guild,"%s",gid?gid:"");
 vf_expression *items=calloc(VF_EXPRESSION_MAX,sizeof *items);if(!items)return;
 int stickers=0,n=0,sel=0,offset=0,refresh=1,status=0,touch_prev=1,preview=0;
 SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned prev=pad.buttons;
 while(1){
  if(refresh){refresh=0;preview=0;sel=offset=0;status=0;n=vf_expression_list(stickers,guild,query,items,VF_EXPRESSION_MAX);}
  SceCtrlData cur={0};sceCtrlPeekBufferPositive(0,&cur,1);unsigned press=cur.buttons&~prev;prev=cur.buttons;
  SceTouchData td={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&td,1)>0&&td.reportNum;
  if(touch&&!touch_prev){int x=td.report[0].x/2,y=td.report[0].y/2;
   if(y>=476){if(x<240)press|=SCE_CTRL_TRIANGLE;else if(x<480)press|=SCE_CTRL_SQUARE;else if(x<720)press|=SCE_CTRL_CROSS;else press|=SCE_CTRL_CIRCLE;}
   else if(!preview&&y>=80&&y<464&&x>=10&&x<950){int k=offset+((y-80)/128)*COLS+(x-10)/188;if(k<n){sel=k;preview=1;}}
   else if(!preview&&y>=43&&y<80){if(x>820)press|=SCE_CTRL_RTRIGGER;else if(x<140)press|=SCE_CTRL_LTRIGGER;}
  }touch_prev=touch;
  if(press&SCE_CTRL_CIRCLE){if(preview){preview=0;continue;}break;}
  if((press&SCE_CTRL_TRIANGLE)&&guild[0]){stickers=!stickers;refresh=1;continue;}
  if((press&SCE_CTRL_SQUARE)&&!stickers){char value[256];if(ime_get_text(TR("Search GIFs","Buscar GIFs"),query,value,sizeof value)){snprintf(query,sizeof query,"%s",value);refresh=1;}sceCtrlPeekBufferPositive(0,&cur,1);prev=cur.buttons;touch_prev=1;continue;}
  if(!preview){
   if((press&SCE_CTRL_LEFT)&&sel>0)sel--;if((press&SCE_CTRL_RIGHT)&&sel+1<n)sel++;
   if((press&SCE_CTRL_UP)&&sel>=COLS)sel-=COLS;if((press&SCE_CTRL_DOWN)&&sel+COLS<n)sel+=COLS;
   if((press&SCE_CTRL_LTRIGGER)&&offset>0)sel=offset-PAGE;
   if((press&SCE_CTRL_RTRIGGER)&&offset+PAGE<n)sel=offset+PAGE;
   offset=(sel/PAGE)*PAGE;
  }
  if((press&SCE_CTRL_CROSS)&&!refresh&&n>0&&sel<n){if(!preview)preview=1;else{status=vf_expression_send(channel,stickers,&items[sel],query);if(status>=200&&status<300)break;}}
  imagecache_pump();imagecache_frame_begin();
  vita2d_start_drawing();vita2d_clear_screen();ui_rect(0,0,960,544,COL_CHAT);
  ui_text_bold(24,10,FS_TITLE,COL_TEXT_BRIGHT,stickers?TR("Server stickers","Stickers do servidor"):TR("GIFs - trending / search","GIFs - populares / busca"));
  if(preview&&n>0){vf_expression *e=&items[sel];ui_text_clip(24,48,FS_SMALL,COL_TEXT_MUTED,e->title,912);ui_rounded_rect(180,80,600,380,20,COL_ELEVATED);
   long long ms=sceKernelGetProcessTimeWide()/1000ull;vita2d_texture *t=e->preview[0]?imagecache_get_focus(e->preview,ms):NULL;if(!t&&e->preview[0])t=imagecache_get_anim(e->preview,ms);fit(t,190,90,580,340);
   if(!t)ui_text_clip(200,260,FS_BODY,COL_TEXT_MUTED,e->preview[0]?TR("Loading preview...","Carregando prévia..."):TR("Preview unavailable","Prévia indisponível"),550);
   ui_text_clip(200,432,FS_TINY,COL_TEXT_MUTED,status?TR("Send failed - try again","Falha ao enviar - tente novamente"):e->provider,550);
  }else{
   char page[64];snprintf(page,sizeof page,"L  %d/%d  R",offset/PAGE+1,n>0?(n+PAGE-1)/PAGE:1);ui_text_clip(820,48,FS_SMALL,COL_TEXT_MUTED,page,130);
   ui_text_clip(24,48,FS_SMALL,COL_TEXT_MUTED,n<0?TR("Unavailable","Indisponível"):n==0?TR("No results","Nenhum resultado"):TR("Select to preview","Selecione para visualizar"),760);
   for(int k=0;k<PAGE&&offset+k<n;k++){int i=offset+k,x=10+(k%COLS)*188,y=80+(k/COLS)*128;vf_expression *e=&items[i];ui_rounded_rect(x,y,180,122,14,i==sel?COL_BLURPLE:COL_ELEVATED);
    vita2d_texture *t=e->preview[0]?imagecache_get(e->preview):NULL;fit(t,x+5,y+5,170,88);if(!t)ui_text_clip(x+8,y+35,FS_SMALL,COL_TEXT_MUTED,e->preview[0]?"...":TR("No preview","Sem prévia"),160);
    ui_text_clip(x+8,y+95,FS_TINY,COL_TEXT_BRIGHT,e->title,164);}
  }
  const char *labels[]={TR("GIF / Sticker","GIF / Sticker"),TR("Search","Buscar"),preview?TR("Send","Enviar"):TR("Preview","Visualizar"),preview?TR("Back","Voltar"):TR("Close","Fechar")};
  for(int i=0;i<4;i++){ui_rounded_rect(i*240+4,476,232,56,16,i==2?COL_BLURPLE:COL_ELEVATED);const phosphor_icon icons[]={PI_STICKER,PI_MAGNIFYING_GLASS,preview?PI_PAPER_PLANE_RIGHT:PI_EYE,preview?PI_ARROW_LEFT:PI_X};pi_draw(icons[i],i*240+24,504,24,COL_TEXT_BRIGHT);ui_text_clip(i*240+45,492,FS_BODY,COL_TEXT_BRIGHT,labels[i],184);}
  vita2d_end_drawing();vita2d_swap_buffers();sceDisplayWaitVblankStart();
 }
 free(items);
}
