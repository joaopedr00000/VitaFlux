#include "flux_expressions.h"
#include "ui/ime.h"
#include "ui/ui.h"
#include "ui/theme.h"
#include "model/settings.h"
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/display.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
/* Text-only list, bounded to 24 results: no network thumbnails while browsing. */
void vf_expression_modal(const char *cid,const char *gid){
 char channel[24],guild[24],query[256]="";snprintf(channel,sizeof channel,"%s",cid?cid:"");snprintf(guild,sizeof guild,"%s",gid?gid:"");
 vf_expression *items=calloc(VF_EXPRESSION_MAX,sizeof *items);if(!items)return;
 int stickers=0,n=0,sel=0,offset=0,refresh=1,status=0,touch_prev=1;
 SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned prev=pad.buttons;
 while(1){
  if(refresh){refresh=0;sel=offset=0;status=0;n=vf_expression_list(stickers,guild,query,items,VF_EXPRESSION_MAX);}
  SceCtrlData cur={0};sceCtrlPeekBufferPositive(0,&cur,1);unsigned press=cur.buttons&~prev;prev=cur.buttons;
  SceTouchData td={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&td,1)>0&&td.reportNum;
  if(touch&&!touch_prev){int x=td.report[0].x/2,y=td.report[0].y/2;
   if(y>=476){if(x<240)press|=SCE_CTRL_TRIANGLE;else if(x<480)press|=SCE_CTRL_SQUARE;else if(x<720)press|=SCE_CTRL_CROSS;else press|=SCE_CTRL_CIRCLE;}
   else if(y>=82&&y<82+7*54&&offset+(y-82)/54<n){sel=offset+(y-82)/54;}
  }touch_prev=touch;
  if(press&SCE_CTRL_CIRCLE)break;
  if((press&SCE_CTRL_TRIANGLE)&&guild[0]){stickers=!stickers;refresh=1;}
  if((press&SCE_CTRL_SQUARE)&&!stickers){char text[256];if(ime_get_text(TR("Search GIFs","Buscar GIFs"),query,text,sizeof text)){snprintf(query,sizeof query,"%s",text);refresh=1;}sceCtrlPeekBufferPositive(0,&cur,1);prev=cur.buttons;}
  if((press&SCE_CTRL_UP)&&sel>0)sel--;
  if((press&SCE_CTRL_DOWN)&&sel+1<n)sel++;
  if(sel<offset)offset=sel;if(sel>=offset+7)offset=sel-6;
  if((press&SCE_CTRL_CROSS)&&!refresh&&n>0&&sel<n){status=vf_expression_send(channel,stickers,&items[sel],query);if(status>=200&&status<300)break;}
  vita2d_start_drawing();vita2d_clear_screen();ui_rect(0,0,960,544,COL_CHAT);
  ui_text_bold(24,10,FS_TITLE,COL_TEXT_BRIGHT,stickers?TR("Server stickers","Stickers do servidor"):TR("GIFs - trending / search","GIFs - populares / busca"));
  ui_text_clip(24,49,FS_SMALL,COL_TEXT_MUTED,n<0?TR("Unavailable - check connection or permissions","Indisponível - verifique conexão ou permissões"):n==0?TR("No results","Nenhum resultado"):status?TR("Send failed - try again","Falha ao enviar - tente novamente"):TR("Choose a result, then confirm Send","Escolha um resultado e confirme Enviar"),912);
  for(int i=offset;i<n&&i<offset+7;i++){int y=82+(i-offset)*54;ui_rounded_rect(24,y,912,48,7,i==sel?COL_BLURPLE:COL_ELEVATED);ui_text_bold_clip(38,y+9,FS_BODY,COL_TEXT_BRIGHT,items[i].title,710);ui_text_clip(760,y+12,FS_TINY,COL_TEXT_MUTED,stickers?"STICKER":items[i].provider,160);}
  const char *labels[]={TR("Triangle: GIF/Sticker","Triângulo: GIF/Sticker"),TR("Square: Search","Quadrado: Buscar"),TR("X: Send","X: Enviar"),TR("O: Close","O: Fechar")};
  for(int i=0;i<4;i++){ui_rounded_rect(i*240+4,476,232,56,8,COL_ELEVATED);ui_text_clip(i*240+12,492,FS_SMALL,COL_TEXT_BRIGHT,labels[i],216);}
  vita2d_end_drawing();vita2d_swap_buffers();sceDisplayWaitVblankStart();
 }
 free(items);
}
