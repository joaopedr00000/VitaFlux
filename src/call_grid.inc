
/* Shared expanded call grid. One page of six tiles; stream identities use
 * exact track SIDs and only the selected track opens a decoder. */
#include "call_grid.h"
#include "call_control_style.h"
#include <psp2/kernel/processmgr.h>
extern int vf_stream_preview_key(const char *,char *,size_t);
typedef struct {int media;call_tile person;vf_video_item video;} vf_grid_entry;
static vf_grid_entry vf_grid_entries[VF_GRID_MAX];
static vf_grid_rect vf_grid_rects[VF_GRID_PAGE];
static char vf_grid_cid[24],vf_grid_zoom[24];
static unsigned vf_grid_n,vf_grid_page,vf_grid_focus,vf_grid_control;
static int vf_grid_menu,vf_grid_controls;
static uint64_t vf_grid_at;
static int vf_grid_same(const vf_grid_entry *a,const vf_grid_entry *b){
 return a->media==b->media&&!strcmp(a->media?a->video.sid:a->person.id,b->media?b->video.sid:b->person.id);
}
static void vf_grid_refresh(void){
 const char *cid=voice_channel_id();
 if(strcmp(cid,vf_grid_cid)){snprintf(vf_grid_cid,24,"%s",cid);vf_grid_n=vf_grid_page=vf_grid_focus=vf_grid_control=0;vf_grid_menu=vf_grid_controls=0;vf_grid_zoom[0]=0;vf_grid_at=sceKernelGetProcessTimeWide();}
 vf_grid_entry saved={0};int have=vf_grid_focus<vf_grid_n;if(have)saved=vf_grid_entries[vf_grid_focus];
 call_tile people[32];int n=call_tiles(cid,people,32);vf_video_list videos;vf_video_snapshot(&videos);
 /* Own card first on every rejoin. Stable remote order, independent of wire order. */
 for(int i=1;i<n;i++){call_tile t=people[i];int j=i;while(j>0&&((t.self&&!people[j-1].self)||(t.self==people[j-1].self&&strcmp(t.id,people[j-1].id)<0))){people[j]=people[j-1];j--;}people[j]=t;}
 unsigned count=0;for(int i=0;i<n&&count<VF_GRID_MAX;i++){vf_grid_entry *e=&vf_grid_entries[count++];memset(e,0,sizeof *e);e->person=people[i];
  if(!e->person.self){int v=vf_video_find_source(&videos,e->person.id,1);if(v<0)v=vf_video_find_source(&videos,e->person.id,0);if(v>=0)e->video=videos.items[v];}
 }
 if(voice_media_ready())for(unsigned i=0;i<videos.count&&count<VF_GRID_MAX;i++)if(videos.items[i].source==3){vf_grid_entry *e=&vf_grid_entries[count++];memset(e,0,sizeof *e);e->media=1;e->video=videos.items[i];}
 if(vf_grid_zoom[0]){int found=0;for(unsigned i=0;i<count;i++)if(!vf_grid_entries[i].media&&!strcmp(vf_grid_entries[i].person.id,vf_grid_zoom)){found=1;break;}if(!found)vf_grid_zoom[0]=0;}
 vf_grid_n=count;if(have)for(unsigned i=0;i<count;i++)if(vf_grid_same(&saved,&vf_grid_entries[i])){vf_grid_focus=i;break;}
 if(vf_grid_focus>=count)vf_grid_focus=count?count-1:0;vf_grid_page=vf_grid_focus/VF_GRID_PAGE;
}
static void vf_grid_wake(void){vf_grid_at=sceKernelGetProcessTimeWide();}
static int vf_grid_is_visible(void){return vf_controls_visible(vf_grid_at,sceKernelGetProcessTimeWide(),vf_grid_menu);}
static void vf_grid_open(unsigned i){
 if(i>=vf_grid_n)return;
 vf_grid_entry *e=&vf_grid_entries[i];
 if(e->media&&voice_media_ready()){char sid[128];snprintf(sid,sizeof sid,"%s",e->video.sid);vf_video_grid_prepare(NULL,0);vf_video_modal_sid(sid);}
 else if(!e->media){if(!strcmp(vf_grid_zoom,e->person.id))vf_grid_zoom[0]=0;else snprintf(vf_grid_zoom,sizeof vf_grid_zoom,"%s",e->person.id);}
 vf_grid_at=sceKernelGetProcessTimeWide();
}
static void vf_grid_action(unsigned i){
 if(i==0){if(voice_media_ready())voice_set_muted(!voice_audio_muted());}
 else if(i==1)voice_set_deafened(!voice_deafened());
 else if(i==2)vf_video_camera_toggle();
 else if(i==3)vf_grid_menu=!vf_grid_menu;
 else if(i==4){voice_leave();s_call_panel=false;vf_grid_menu=0;}
 vf_grid_at=sceKernelGetProcessTimeWide();
}
static void vf_grid_page_step(int d){
 int p=(int)vf_grid_page+d;if(p>=0&&(unsigned)p<vf_grid_pages(vf_grid_n)){vf_grid_page=(unsigned)p;vf_grid_focus=vf_grid_page*VF_GRID_PAGE;}
}
static void vf_grid_input(unsigned pressed){
 if(!pressed)return;
 vf_grid_at=sceKernelGetProcessTimeWide();vf_grid_refresh();
 if(pressed&SCE_CTRL_CIRCLE){if(vf_grid_menu)vf_grid_menu=0;else if(vf_grid_zoom[0])vf_grid_zoom[0]=0;else{s_call_panel=false;vf_grid_cid[0]=0;}return;}
 if(pressed&SCE_CTRL_START){vf_grid_controls=!vf_grid_controls;return;}
 if((pressed&SCE_CTRL_SQUARE)&&!vf_grid_menu){vf_grid_action(0);return;}
 if(pressed&SCE_CTRL_TRIANGLE){vf_grid_action(1);return;}
 if(pressed&SCE_CTRL_SELECT&&!g_settings.push_to_talk){call_screen_lock_request();return;}
 if(vf_grid_menu){
  if((pressed&SCE_CTRL_SQUARE)&&vf_grid_focus<vf_grid_n&&!vf_grid_entries[vf_grid_focus].media&&!vf_grid_entries[vf_grid_focus].person.self){voice_peer_toggle_mute(vf_grid_entries[vf_grid_focus].person.id);return;}
  if(vf_grid_focus<vf_grid_n&&!vf_grid_entries[vf_grid_focus].media&&!vf_grid_entries[vf_grid_focus].person.self){
   const char *id=vf_grid_entries[vf_grid_focus].person.id;int gain=voice_peer_volume(id);
   if(pressed&SCE_CTRL_LTRIGGER)voice_peer_set_volume(id,gain>5?gain-5:0);
   if(pressed&SCE_CTRL_RTRIGGER)voice_peer_set_volume(id,gain<195?gain+5:200);
  }
  if(pressed&SCE_CTRL_CROSS){vf_grid_menu=0;vf_video_grid_prepare(NULL,0);vf_video_modal();vf_grid_at=sceKernelGetProcessTimeWide();}
  return;
 }
 if(vf_grid_controls){
  if((pressed&SCE_CTRL_LEFT)&&vf_grid_control)vf_grid_control--;
  if((pressed&SCE_CTRL_RIGHT)&&vf_grid_control<4)vf_grid_control++;
  if(pressed&SCE_CTRL_UP)vf_grid_controls=0;
  if(pressed&SCE_CTRL_CROSS)vf_grid_action(vf_grid_control);
  return;
 }
 if(vf_grid_zoom[0]){if(pressed&SCE_CTRL_CROSS)vf_grid_zoom[0]=0;return;}
 if(pressed&SCE_CTRL_LTRIGGER)vf_grid_page_step(-1);
 if(pressed&SCE_CTRL_RTRIGGER)vf_grid_page_step(1);
 if((pressed&SCE_CTRL_LEFT)&&vf_grid_focus)vf_grid_focus--;
 if((pressed&SCE_CTRL_RIGHT)&&vf_grid_focus+1<vf_grid_n)vf_grid_focus++;
 if((pressed&SCE_CTRL_UP)&&vf_grid_focus>=2)vf_grid_focus-=2;
 if(pressed&SCE_CTRL_DOWN){if(vf_grid_focus+2<vf_grid_n)vf_grid_focus+=2;else vf_grid_controls=1;}
 if(pressed&SCE_CTRL_CROSS)vf_grid_open(vf_grid_focus);
 vf_grid_page=vf_grid_focus/VF_GRID_PAGE;
}
static void vf_grid_touch(int x,int y,bool tap){
 if(!tap)return;int visible=vf_grid_is_visible();vf_grid_at=sceKernelGetProcessTimeWide();
 /* First touch on hidden controls wakes them, never accidentally hangs up. */
 if(!visible)return;
 if(x>=888&&y<60){if(vf_grid_zoom[0])vf_grid_zoom[0]=0;else{s_call_panel=false;vf_grid_cid[0]=0;}return;}
 if(vf_grid_menu&&y>=390&&y<460&&x>=260&&x<700){vf_grid_menu=0;vf_video_grid_prepare(NULL,0);vf_video_modal();vf_grid_at=sceKernelGetProcessTimeWide();return;}
 if(y>=474&&y<536&&x>=300&&x<660){vf_grid_action((unsigned)(x-300)/72);return;}
 if(y>=430&&y<465&&vf_grid_pages(vf_grid_n)>1&&(x<100||x>860)){vf_grid_page_step(x<100?-1:1);return;}
 if(vf_grid_zoom[0]){vf_grid_menu=0;vf_grid_at=0;return;}
 unsigned n=vf_grid_page_count(vf_grid_n,vf_grid_page);
 for(unsigned i=0;i<n;i++)if(vf_grid_hit(vf_grid_rects[i],x,y)){vf_grid_focus=vf_grid_page*VF_GRID_PAGE+i;vf_grid_controls=0;vf_grid_open(vf_grid_focus);return;}
 vf_grid_menu=0;vf_grid_at=0;
}
static int vf_grid_zoom_index(void){if(vf_grid_zoom[0])for(unsigned i=0;i<vf_grid_n;i++)if(!vf_grid_entries[i].media&&!strcmp(vf_grid_entries[i].person.id,vf_grid_zoom))return (int)i;return -1;}
/* Called before vita2d_start_drawing, so texture allocation/decode is never
 * performed inside an in-progress render pass. One remote camera at a time. */
void vf_call_grid_prepare_frame(void){
 if(!s_call_panel||!voice_media_ready()){vf_grid_zoom[0]=0;vf_video_grid_prepare(NULL,0);return;}
 vf_grid_refresh();int zoom=vf_grid_zoom_index();const char *sid=NULL;
 if(zoom>=0){if(vf_grid_entries[zoom].video.sid[0])sid=vf_grid_entries[zoom].video.sid;}
 else{
  unsigned start=vf_grid_page*VF_GRID_PAGE,end=start+vf_grid_page_count(vf_grid_n,vf_grid_page);
  if(vf_grid_focus>=start&&vf_grid_focus<end&&!vf_grid_entries[vf_grid_focus].media&&vf_grid_entries[vf_grid_focus].video.sid[0])sid=vf_grid_entries[vf_grid_focus].video.sid;
  if(!sid)for(unsigned i=start;i<end;i++)if(!vf_grid_entries[i].media&&vf_grid_entries[i].video.sid[0]){sid=vf_grid_entries[i].video.sid;break;}
 }
 vf_video_grid_prepare(sid,1);
}
static void draw_call_panel(void){
 imagecache_frame_begin();ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(5,5,7,255));
 vf_grid_refresh();int zoom=vf_grid_zoom_index();unsigned n=zoom>=0?1:vf_grid_page_count(vf_grid_n,vf_grid_page);
 char name[80],uid[24],av[40];call_channel_info(voice_channel_id(),name,uid,av);
 ui_text_bold_clip(20,14,FS_TITLE,COL_TEXT_BRIGHT,name,690);
 ui_text_clip(20,39,FS_TINY,COL_TEXT_MUTED,voice_outgoing_waiting()?TR("Calling...","Chamando..."):voice_status(),690);
 ui_rounded_rect(890,10,60,44,8,COL_ELEVATED);pi_draw(PI_CARET_LEFT,920,32,24,COL_WHITE);
 for(unsigned i=0;i<n;i++){
  unsigned k=zoom>=0?(unsigned)zoom:vf_grid_page*VF_GRID_PAGE+i;vf_grid_entry *e=&vf_grid_entries[k];vf_grid_rect r=vf_grid_tile(n,i);vf_grid_rects[i]=r;
  int cx=r.x+r.w/2,cy=r.y+r.h/2;
  ui_rounded_rect(r.x,r.y,r.w,r.h,10,e->media?RGBA8(24,26,33,255):e->person.self?RGBA8(39,39,42,255):RGBA8(27,56,97,255));
  if(e->media){
   name[0]=av[0]=0;store_lock();store_user_identity(e->video.uid,name,av);store_unlock();
   if(!name[0])snprintf(name,sizeof name,"%s",TR("Participant","Participante"));
   char key[256];vita2d_texture *tex=NULL;
   if(e->video.source==3&&vf_stream_preview_key(e->video.uid,key,sizeof key))tex=imagecache_get(key);
   if(tex){float tw=vita2d_texture_get_width(tex),th=vita2d_texture_get_height(tex);if(tw>0&&th>0){float sc=r.w/tw;if(r.h/th<sc)sc=r.h/th;vita2d_draw_texture_scale(tex,cx-tw*sc/2,cy-th*sc/2,sc,sc);}}
   else pi_draw(e->video.source==3?PI_MONITOR:PI_CAMERA,cx,cy-26,34,COL_TEXT_MUTED);
   ui_rounded_rect(r.x+8,r.y+8,80,24,8,COL_RED);ui_text_bold_clip(r.x+15,r.y+12,FS_TINY,COL_WHITE,e->video.source==3?TR("LIVE","AO VIVO"):TR("CAMERA","CÂMERA"),66);
   int bw=r.w-24;if(bw>260)bw=260;ui_rounded_rect(cx-bw/2,cy-14,bw,38,10,RGBA8(9,9,12,220));call_center_text(cx,cy-5,FS_SMALL,COL_WHITE,e->video.source==3?TR("Watch stream","Assistir transmissão"):TR("Watch camera","Assistir câmera"),bw-10);
   ui_rounded_rect(r.x+8,r.y+r.h-28,r.w-16,22,5,RGBA8(9,9,12,210));ui_text_clip(r.x+15,r.y+r.h-25,FS_TINY,COL_WHITE,name,r.w-30);
  }else{
   int rad=r.h/4;if(rad>64)rad=64;
   int camera=e->person.self?vf_video_camera_active():!!e->video.sid[0];
   int drawn=camera&&vf_video_grid_draw(e->person.self,e->video.sid,r.x,r.y,r.w,r.h);
   if(!drawn)call_avatar_tile(&e->person,cx,cy-5,rad,r.w-12,0);
   if(camera){ui_rounded_rect(r.x+8,r.y+8,34,26,6,RGBA8(9,9,12,220));pi_draw(PI_CAMERA,r.x+25,r.y+21,18,COL_WHITE);}
   if(drawn&&e->person.muted){ui_rounded_rect(r.x+r.w-36,r.y+8,28,26,6,COL_RED);pi_draw(PI_MICROPHONE_SLASH,r.x+r.w-22,r.y+21,18,COL_WHITE);}
   ui_rounded_rect(r.x+8,r.y+r.h-28,r.w-16,22,5,RGBA8(9,9,12,210));
   ui_text_clip(r.x+15,r.y+r.h-25,FS_TINY,COL_WHITE,e->person.name,r.w-30);
  }
  if(k==vf_grid_focus&&!vf_grid_controls){int hit[4]={r.x,r.y,r.w,r.h};focus_outline(hit);}
 }
 if(!n)call_center_text(480,220,FS_BODY,COL_TEXT_MUTED,TR("Waiting for participants","Aguardando participantes"),880);
 char pages[32];snprintf(pages,sizeof pages,"%u / %u",vf_grid_page+1,vf_grid_pages(vf_grid_n));call_center_text(480,438,FS_SMALL,COL_TEXT_MUTED,pages,120);
 if(zoom<0&&vf_grid_pages(vf_grid_n)>1){pi_draw(PI_CARET_LEFT,50,445,24,COL_WHITE);pi_draw(PI_CARET_RIGHT,910,445,24,COL_WHITE);}
 if(vf_grid_is_visible()){
  ui_rounded_rect(292,463,376,76,15,VF_CALL_PANEL);
  const phosphor_icon icons[]={voice_audio_muted()?PI_MICROPHONE_SLASH:PI_MICROPHONE,voice_deafened()?PI_SPEAKER_SLASH:PI_SPEAKER_HIGH,PI_CAMERA,PI_LIST,PI_PHONE_DISCONNECT};
  for(int i=0;i<5;i++){int x=300+i*72,muted=(i==0&&voice_audio_muted())||(i==1&&voice_deafened());unsigned fg=vf_call_button_fg(i==4,muted);
   ui_rounded_rect(x+4,474,64,52,10,vf_call_button_bg(i==4,muted));
   if(i==3){for(int j=0;j<3;j++)vita2d_draw_fill_circle(x+24+j*12,500,3,fg);}else pi_draw(icons[i],x+36,500,25,fg);
   if(i==2&&!vf_video_camera_wanted()){vita2d_draw_line(x+24,488,x+48,512,VF_CALL_NORMAL_BG);vita2d_draw_line(x+23,489,x+47,513,fg);}
   if(vf_grid_controls&&(unsigned)i==vf_grid_control){int r[4]={x+4,474,64,52};focus_outline(r);}
  }
  if(vf_grid_menu){ui_rounded_rect(260,390,440,70,8,COL_ELEVATED);call_center_text(480,402,FS_SMALL,COL_WHITE,TR("Cameras / streams (X)","Câmeras / transmissões (X)"),420);if(vf_grid_focus<vf_grid_n&&!vf_grid_entries[vf_grid_focus].media&&!vf_grid_entries[vf_grid_focus].person.self){char gain[80];snprintf(gain,sizeof gain,"L/R: %s %d%% | %s",TR("User volume","Volume do usuário"),voice_peer_volume(vf_grid_entries[vf_grid_focus].person.id),TR("Square: mute","Quadrado: silenciar"));call_center_text(480,430,FS_TINY,COL_TEXT_MUTED,gain,420);}}
 }
 draw_toast();
}
