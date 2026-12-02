/* Contextual R: server member list supplied by Gateway, actual mention history.
 * The existing inbox/friends panel remains exclusively in the DM area. */
#include "guild_panel.h"
/* Reuse the DM notification drawer dimensions instead of a fullscreen modal. */
#define VGP_TOP ND_TOP
#define VGP_BOTTOM (SCREEN_H-48)
#define VGP_HEIGHT (VGP_BOTTOM-VGP_TOP)
static char vgp_uid[24],vgp_gid[24],vgp_cid[24],vgp_name[96];
static vf_guild_row vgp_rows[VF_GUILD_ROWS];
static vf_guild_mention vgp_mentions[VF_MENTION_ROWS],vgp_result[VF_MENTION_ROWS];
static char vgp_job_uid[24],vgp_job_gid[24];
static int vgp_tab,vgp_sel,vgp_scroll,vgp_n,vgp_total,vgp_online,vgp_mn=-1,vgp_partial,vgp_job_n,vgp_job_partial,vgp_busy,vgp_done;
static unsigned long long vgp_started;
static int vgp_worker(SceSize n,void *arg){
 (void)n;(void)arg;vgp_job_n=vf_guild_mentions(vgp_job_uid,vgp_job_gid,vgp_result,&vgp_job_partial);
 __atomic_store_n(&vgp_done,1,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vgp_poll(void){
 if(!vgp_busy||!__atomic_load_n(&vgp_done,__ATOMIC_ACQUIRE))return;
 vgp_busy=0;if(strcmp(vgp_job_uid,vgp_uid)||strcmp(vgp_job_gid,vgp_gid))return;
 vgp_mn=vgp_job_n;vgp_partial=vgp_job_partial;if(vgp_mn>=0)memcpy(vgp_mentions,vgp_result,(size_t)vgp_mn*sizeof *vgp_mentions);
}
static void vgp_load_mentions(void){
 vgp_poll();if(vgp_busy)return;vgp_mn=-1;vgp_busy=1;vgp_job_partial=0;
 snprintf(vgp_job_uid,sizeof vgp_job_uid,"%s",vgp_uid);snprintf(vgp_job_gid,sizeof vgp_job_gid,"%s",vgp_gid);
 __atomic_store_n(&vgp_done,0,__ATOMIC_RELEASE);SceUID t=sceKernelCreateThread("vf_mentions",vgp_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vgp_busy=0;}
}
static void vgp_context_open(void){
 if(s_guild<0){inbox_open(1);return;}
 char gid[24]="",cid[24]="",uid[24]="",name[96]="";store_lock();int gc=0;guild *gs=store_guilds(&gc);
 if(s_guild>=0&&s_guild<gc){guild *g=&gs[s_guild];snprintf(gid,24,"%s",g->id);snprintf(name,sizeof name,"%s",g->name);snprintf(uid,24,"%s",store_me_id());
  /* The selected guild is authoritative; never reuse the previous DM/channel. */
  for(int i=0;i<g->channel_count;i++){channel *c=&g->channels[i];if(c->hidden||c->type==CH_CATEGORY)continue;if(!cid[0]&&c->type!=CH_VOICE)snprintf(cid,24,"%s",c->id);
   if(s_have_open&&!strcmp(s_open_ch.id,c->id)){snprintf(cid,24,"%s",c->id);break;}}
 }store_unlock();
 if(!gid[0])return;
 vgp_poll();snprintf(vgp_uid,24,"%s",uid);snprintf(vgp_gid,24,"%s",gid);snprintf(vgp_cid,24,"%s",cid);snprintf(vgp_name,sizeof vgp_name,"%s",name);
 vgp_tab=vgp_sel=vgp_scroll=0;vgp_n=-1;vgp_mn=-1;vgp_partial=0;vgp_started=now_ms();s_inbox_mode=3;
 if(cid[0])vf_guild_panel_request(gid,cid);
}
static int vgp_count(void){return vgp_tab?(vgp_mn>0?vgp_mn:0):(vgp_n>0?vgp_n:0);}
static int vgp_h(int i){return vgp_tab?66:vgp_rows[i].kind==1?28:48;}
static int vgp_selectable(int i){return i>=0&&i<vgp_count()&&(vgp_tab||vgp_rows[i].kind==2);}
static int vgp_max(void){int h=0;for(int i=0;i<vgp_count();i++)h+=vgp_h(i);return h>VGP_HEIGHT?h-VGP_HEIGHT:0;}
static void vgp_clamp(void){int m=vgp_max();if(vgp_scroll<0)vgp_scroll=0;if(vgp_scroll>m)vgp_scroll=m;if(vgp_sel>=vgp_count())vgp_sel=vgp_count()?vgp_count()-1:0;}
static void vgp_follow(void){int y=0;for(int i=0;i<vgp_sel;i++)y+=vgp_h(i);if(y<vgp_scroll)vgp_scroll=y;else if(y+vgp_h(vgp_sel)>vgp_scroll+VGP_HEIGHT)vgp_scroll=y+vgp_h(vgp_sel)-VGP_HEIGHT;vgp_clamp();}
static void vgp_refresh(void){
 if(vgp_tab)vgp_load_mentions();else{vgp_started=now_ms();vgp_n=-1;if(vgp_cid[0])vf_guild_panel_request(vgp_gid,vgp_cid);}
}
static void vgp_change_tab(int tab){if(vgp_tab==tab)return;vgp_tab=tab;vgp_sel=vgp_scroll=0;if(tab&&vgp_mn<0)vgp_load_mentions();}
static void vgp_pick(int i){
 if(!vgp_selectable(i))return;
 if(!vgp_tab){vf_guild_row *r=&vgp_rows[i];s_inbox_mode=0;snprintf(s_cur_guild_id,24,"%s",vgp_gid);open_profile(r->id,r->label,r->avatar);return;}
 vf_guild_mention *r=&vgp_mentions[i];channel copy;int found=0;store_lock();int n=0;guild *gs=store_guilds(&n);
 for(int g=0;g<n&&!found;g++)if(!strcmp(gs[g].id,vgp_gid))for(int j=0;j<gs[g].channel_count;j++)if(!gs[g].channels[j].hidden&&!strcmp(gs[g].channels[j].id,r->cid)){copy=gs[g].channels[j];s_guild=g;snprintf(s_cur_guild_id,24,"%s",vgp_gid);found=1;break;}
 store_unlock();if(found){s_inbox_mode=0;s_pending_open=false;s_side_scroll=0;snprintf(s_jump_to,24,"%s",r->id);open_channel(&copy);}else set_toast(TR("Channel unavailable","Canal indisponível"));
}
static void vgp_input(unsigned p,int ly){
 if(p&(SCE_CTRL_RTRIGGER|SCE_CTRL_CIRCLE)){s_inbox_mode=0;return;}
 if(p&(SCE_CTRL_LEFT|SCE_CTRL_RIGHT|SCE_CTRL_TRIANGLE)){vgp_change_tab(!vgp_tab);return;}
 if(p&SCE_CTRL_SQUARE){vgp_refresh();return;}
 if(p&(SCE_CTRL_UP|SCE_CTRL_DOWN)){int dir=(p&SCE_CTRL_DOWN)?1:-1;int i=vgp_sel+dir;while(i>=0&&i<vgp_count()&&!vgp_selectable(i))i+=dir;if(vgp_selectable(i)){vgp_sel=i;vgp_follow();}}
 if(p&SCE_CTRL_CROSS)vgp_pick(vgp_sel);
 if(ly>35||ly< -35){vgp_scroll+=ly/10;vgp_clamp();}
}
static void vgp_touch(int x,int y,int dy,bool tap){
 /* Identical dismissal behavior to the personal notification panel. */
 if(x<ND_X){if(tap)s_inbox_mode=0;return;}
 if(tap&&y<48&&x>SCREEN_W-48){s_inbox_mode=0;return;}
 if(tap&&y>=50&&y<88){vgp_change_tab(x>=ND_X+ND_W/2);return;}
 if(!tap&&y>=VGP_TOP&&y<VGP_BOTTOM){vgp_scroll-=dy;vgp_clamp();return;}
 if(tap&&y>=VGP_TOP&&y<VGP_BOTTOM){int row_y=VGP_TOP-vgp_scroll;for(int i=0;i<vgp_count();i++){int h=vgp_h(i);if(y>=row_y&&y<row_y+h){if(vgp_selectable(i)){vgp_sel=i;vgp_pick(i);}return;}row_y+=h;}}
}
static void vgp_draw(void){
 vgp_poll();store_lock();int valid=!strcmp(vgp_uid,store_me_id())&&store_find_guild(vgp_gid)!=NULL;int unread=0;guild *g=valid?store_find_guild(vgp_gid):NULL;
 if(g)for(int i=0;i<g->channel_count;i++)if(!g->channels[i].hidden&&g->channels[i].mentions>0)unread+=g->channels[i].mentions;store_unlock();
 if(!valid){s_inbox_mode=0;return;}
 if(!vgp_tab){vgp_n=vf_guild_panel_snapshot(vgp_uid,vgp_gid,vgp_cid,vgp_rows,&vgp_total,&vgp_online);if(vgp_n>0&&!vgp_selectable(vgp_sel)){for(int i=0;i<vgp_n;i++)if(vgp_selectable(i)){vgp_sel=i;break;}}}
 int x=ND_X,w=ND_W,tabw=(ND_W-30)/2;
 ui_rect(x-2,0,2,SCREEN_H,COL_DIVIDER);ui_rect(x,0,w,SCREEN_H,COL_SIDEBAR);
 vgp_clamp();vita2d_enable_clipping();vita2d_set_clip_rectangle(x,VGP_TOP,SCREEN_W-6,VGP_BOTTOM);
 int y=VGP_TOP-vgp_scroll;
 const char *empty=NULL;
 if(!vgp_tab&&vgp_n<0)empty=!vgp_cid[0]?TR("No readable channel","Nenhum canal disponível"):now_ms()-vgp_started>8000?TR("Unavailable. Square: retry.","Indisponível. Quadrado: tentar."):TR("Loading members...","Carregando membros...");
 else if(vgp_tab&&vgp_mn<0)empty=vgp_busy?TR("Loading mentions...","Carregando menções..."):TR("Unavailable. Square: retry.","Indisponível. Quadrado: tentar.");
 else if(!vgp_count())empty=vgp_tab?TR("No recent mentions","Sem menções recentes"):TR("No members in this list","Nenhum membro nesta lista");
 if(empty)ui_text_clip(x+12,VGP_TOP+18,FS_SMALL,COL_TEXT_MUTED,empty,w-24);
 for(int i=0;i<vgp_count();i++){
  int h=vgp_h(i);if(y+h>VGP_TOP&&y<VGP_BOTTOM){
   if(vgp_tab){vf_guild_mention *m=&vgp_mentions[i];ui_rounded_rect(x+8,y+2,w-20,h-4,7,i==vgp_sel?COL_SELECTED:COL_ELEVATED);
    char channel_name[112];snprintf(channel_name,sizeof channel_name,"#%s",m->channel);
    ui_text_bold_clip(x+16,y+5,FS_SMALL,COL_TEXT_BRIGHT,m->author,w-38);
    ui_text_clip(x+16,y+24,FS_TINY,COL_TEXT_MUTED,channel_name,w-38);
    ui_text_clip(x+16,y+42,FS_TINY,COL_TEXT_BRIGHT,m->text[0]?m->text:TR("Open message","Abrir mensagem"),w-38);
   }else{vf_guild_row *r=&vgp_rows[i];if(r->kind==1){const char *name=!strcmp(r->id,"online")?TR("Online","Online"):!strcmp(r->id,"offline")?TR("Offline","Offline"):r->label[0]?r->label:TR("Role unavailable","Cargo indisponível");char title[440];snprintf(title,sizeof title,"%s — %d",name,r->count);ui_text_bold_clip(x+12,y+5,FS_TINY,COL_TEXT_MUTED,title,w-30);}
    else if(r->kind==2){unsigned bg=i==vgp_sel?COL_SELECTED:COL_SIDEBAR;ui_rounded_rect(x+8,y+2,w-20,h-4,7,bg);char url[160]="";if(r->avatar[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",r->id,r->avatar);else snprintf(url,sizeof url,"vf-default:%s",r->id);
     draw_avatar(x+30,y+23,16,url,r->label,COL_BLURPLE);
     /* Avatar helpers can alter clip state; restore the drawer's list clip. */
     vita2d_enable_clipping();vita2d_set_clip_rectangle(x,VGP_TOP,SCREEN_W-6,VGP_BOTTOM);
     if(r->status>=0)draw_status_dot(x+42,y+35,r->status,bg);
     unsigned color=r->rgb?vf_role_color(r->rgb):COL_TEXT_BRIGHT;if(r->status==0){unsigned rr=color&255u,gg=(color>>8)&255u,bb=(color>>16)&255u;color=RGBA8((rr+50)/2,(gg+50)/2,(bb+50)/2,255);}
     int reserved=(r->bot?46:0)+(r->owner?25:0),limit=w-70-reserved;int nx=x+53;int ny=y+(r->activity[0]&&r->status>0?4:14);
     ui_text_bold_clip(nx,ny,FS_SMALL,color,r->label,limit);
     int tw=ui_text_bold_w(FS_SMALL,r->label);if(tw>limit)tw=limit;int bx=nx+tw+6;
     if(r->owner){unsigned gold=RGBA8(235,199,90,255);int cy=ny+3;ui_rect(bx,cy+10,15,3,gold);vita2d_draw_line(bx,cy,bx+3,cy+10,gold);vita2d_draw_line(bx+3,cy+10,bx+7,cy-1,gold);vita2d_draw_line(bx+7,cy-1,bx+12,cy+10,gold);vita2d_draw_line(bx+12,cy+10,bx+15,cy,gold);bx+=22;}
     if(r->bot){ui_rounded_rect(bx,ny+1,36,17,4,COL_BLURPLE);ui_text_bold_clip(bx+4,ny+1,FS_TINY,COL_WHITE,"BOT",30);}
     if(r->activity[0]&&r->status>0)ui_text_clip(nx,y+26,FS_TINY,COL_TEXT_MUTED,r->activity,w-72);
    }}
  }y+=h;
 }
 vita2d_disable_clipping();
 /* Header and footer are painted last to mask partially scrolled rows. */
 ui_rect(x,0,w,VGP_TOP,COL_SIDEBAR);
 ui_text_bold_clip(x+12,12,FS_HEADER,COL_TEXT_BRIGHT,vgp_name,w-58);pi_draw(PI_X,SCREEN_W-24,25,22,COL_TEXT_MUTED);
 char label[96];
 ui_rounded_rect(x+10,50,tabw,36,7,vgp_tab?COL_ELEVATED:COL_BLURPLE);
 ui_rounded_rect(x+20+tabw,50,tabw,36,7,vgp_tab?COL_BLURPLE:COL_ELEVATED);
 ui_text_clip(x+19,59,FS_SMALL,COL_WHITE,TR("Members","Membros"),tabw-18);
 if(unread)snprintf(label,sizeof label,"%s (%d)",TR("Mentions","Menções"),unread);else snprintf(label,sizeof label,"%s",TR("Mentions","Menções"));
 ui_text_clip(x+29+tabw,59,FS_SMALL,COL_WHITE,label,tabw-18);
 int max=vgp_max();if(max){int sh=VGP_HEIGHT*VGP_HEIGHT/(VGP_HEIGHT+max);if(sh<22)sh=22;ui_rounded_rect(SCREEN_W-5,VGP_TOP+(VGP_HEIGHT-sh)*vgp_scroll/max,3,sh,2,COL_TEXT_MUTED);}
 ui_rect(x,VGP_BOTTOM,w,SCREEN_H-VGP_BOTTOM,COL_SIDEBAR);ui_rect(x,VGP_BOTTOM,w,1,COL_DIVIDER);
 char footer[160];if(vgp_tab&&vgp_partial)snprintf(footer,sizeof footer,"%s",TR("Recent history limited","Histórico recente limitado"));
 else if(!vgp_tab&&vgp_n>=0&&vgp_online<0)snprintf(footer,sizeof footer,"%s: %d | %s",TR("Members","Membros"),vgp_total,TR("Refreshing...","Atualizando..."));
 else if(!vgp_tab&&vgp_n>=0)snprintf(footer,sizeof footer,"%s: %d | %s: %d",TR("Members","Membros"),vgp_total,TR("Online","Online"),vgp_online);
 else snprintf(footer,sizeof footer,"%s",TR("Left/Right: tabs","Esquerda/Direita: abas"));
 ui_text_clip(x+12,VGP_BOTTOM+5,FS_TINY,COL_TEXT_MUTED,footer,w-24);
 ui_text_clip(x+12,SCREEN_H-21,FS_TINY,COL_TEXT_MUTED,TR("Square: refresh | R/O: close","Quadrado: atualizar | R/O: fechar"),w-24);
}
