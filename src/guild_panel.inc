/* Contextual R: server member list supplied by Gateway, actual mention history.
 * The existing inbox/friends panel remains exclusively in the DM area. */
#include "guild_panel.h"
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
static int vgp_h(int i){return vgp_tab?68:vgp_rows[i].kind==1?30:52;}
static int vgp_selectable(int i){return i>=0&&i<vgp_count()&&(vgp_tab||vgp_rows[i].kind==2);}
static int vgp_max(void){int h=0;for(int i=0;i<vgp_count();i++)h+=vgp_h(i);return h>408?h-408:0;}
static void vgp_clamp(void){int m=vgp_max();if(vgp_scroll<0)vgp_scroll=0;if(vgp_scroll>m)vgp_scroll=m;if(vgp_sel>=vgp_count())vgp_sel=vgp_count()?vgp_count()-1:0;}
static void vgp_follow(void){int y=0;for(int i=0;i<vgp_sel;i++)y+=vgp_h(i);if(y<vgp_scroll)vgp_scroll=y;else if(y+vgp_h(vgp_sel)>vgp_scroll+408)vgp_scroll=y+vgp_h(vgp_sel)-408;vgp_clamp();}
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
 if(tap&&y<54&&x>=900){s_inbox_mode=0;return;}
 if(tap&&y>=58&&y<104){vgp_change_tab(x>=480);return;}
 if(!tap&&y>=110){vgp_scroll-=dy;vgp_clamp();return;}
 if(tap&&y>=110&&y<518){int row_y=110-vgp_scroll;for(int i=0;i<vgp_count();i++){int h=vgp_h(i);if(y>=row_y&&y<row_y+h){vgp_sel=i;vgp_pick(i);return;}row_y+=h;}}
}
static void vgp_draw(void){
 vgp_poll();store_lock();int valid=!strcmp(vgp_uid,store_me_id())&&store_find_guild(vgp_gid)!=NULL;int unread=0;guild *g=valid?store_find_guild(vgp_gid):NULL;
 if(g)for(int i=0;i<g->channel_count;i++)if(!g->channels[i].hidden&&g->channels[i].mentions>0)unread+=g->channels[i].mentions;store_unlock();
 if(!valid){s_inbox_mode=0;return;}
 if(!vgp_tab){vgp_n=vf_guild_panel_snapshot(vgp_uid,vgp_gid,vgp_cid,vgp_rows,&vgp_total,&vgp_online);if(vgp_n>0&&!vgp_selectable(vgp_sel)){for(int i=0;i<vgp_n;i++)if(vgp_selectable(i)){vgp_sel=i;break;}}}
 ui_rect(0,0,960,544,COL_CHAT);ui_rect(0,0,960,54,COL_SIDEBAR);pi_draw(PI_USERS,31,27,24,COL_TEXT_MUTED);ui_text_bold_clip(52,15,FS_TITLE,COL_TEXT_BRIGHT,vgp_name,810);pi_draw(PI_X,932,28,24,COL_TEXT_MUTED);
 char label[96];snprintf(label,sizeof label,"%s%s",TR("Members","Membros"),"");
 ui_rounded_rect(18,60,456,42,8,vgp_tab?COL_CHAT:COL_ELEVATED);pi_draw(PI_USERS,39,81,22,vgp_tab?COL_TEXT_MUTED:COL_BLURPLE);ui_text_bold_clip(60,71,FS_BODY,vgp_tab?COL_TEXT_MUTED:COL_TEXT_BRIGHT,label,395);if(!vgp_tab)ui_rect(18,102,456,3,COL_BLURPLE);
 snprintf(label,sizeof label,"%s%s%d%s",TR("Mentions","Menções"),unread?" (":"",unread,unread?")":"");if(!unread)snprintf(label,sizeof label,"%s",TR("Mentions","Menções"));
 ui_rounded_rect(486,60,456,42,8,vgp_tab?COL_ELEVATED:COL_CHAT);pi_draw(PI_CHAT_CIRCLE,507,81,22,vgp_tab?COL_BLURPLE:COL_TEXT_MUTED);ui_text_bold_clip(528,71,FS_BODY,vgp_tab?COL_TEXT_BRIGHT:COL_TEXT_MUTED,label,395);if(vgp_tab)ui_rect(486,102,456,3,COL_BLURPLE);
 vgp_clamp();vita2d_enable_clipping();vita2d_set_clip_rectangle(18,110,942,518);
 int y=110-vgp_scroll;
 if(!vgp_tab&&vgp_n<0){const char *msg=!vgp_cid[0]?TR("No readable channel selected","Nenhum canal disponível"):now_ms()-vgp_started>8000?TR("Member list unavailable. Square: retry.","Lista indisponível. Quadrado: tentar novamente."):TR("Loading member list...","Carregando membros...");ui_text_clip(28,137,FS_BODY,COL_TEXT_MUTED,msg,900);}
 else if(vgp_tab&&vgp_mn<0)ui_text_clip(28,137,FS_BODY,COL_TEXT_MUTED,vgp_busy?TR("Loading mentions...","Carregando menções..."):TR("Mentions unavailable. Square: retry.","Menções indisponíveis. Quadrado: tentar novamente."),900);
 else if(!vgp_count())ui_text_clip(28,137,FS_BODY,COL_TEXT_MUTED,vgp_tab?TR("No recent mentions in this server","Sem menções recentes neste servidor"):TR("No members in this list","Nenhum membro nesta lista"),900);
 for(int i=0;i<vgp_count();i++){
  int h=vgp_h(i);if(y+h>110&&y<518){
   if(vgp_tab){vf_guild_mention *m=&vgp_mentions[i];ui_rounded_rect(20,y+2,916,h-4,8,i==vgp_sel?COL_SELECTED:COL_ELEVATED);
    char title[220];snprintf(title,sizeof title,"%s  •  #%s",m->author,m->channel);ui_text_bold_clip(34,y+8,FS_SMALL,COL_TEXT_BRIGHT,title,890);ui_text_clip(34,y+34,FS_SMALL,COL_TEXT_MUTED,m->text[0]?m->text:TR("Open message","Abrir mensagem"),890);
   }else{vf_guild_row *r=&vgp_rows[i];if(r->kind==1){const char *name=!strcmp(r->id,"online")?TR("Online","Online"):!strcmp(r->id,"offline")?TR("Offline","Offline"):r->label[0]?r->label:TR("Role unavailable","Cargo indisponível");char title[440];snprintf(title,sizeof title,"%s — %d",name,r->count);ui_text_bold_clip(27,y+5,FS_SMALL,COL_TEXT_MUTED,title,905);}
    else if(r->kind==2){unsigned bg=i==vgp_sel?COL_SELECTED:COL_CHAT;ui_rounded_rect(20,y+2,916,h-4,8,bg);char url[160]="";if(r->avatar[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",r->id,r->avatar);else snprintf(url,sizeof url,"vf-default:%s",r->id);
     draw_avatar(47,y+25,20,url,r->label,COL_BLURPLE);if(r->status>=0)draw_status_dot(61,y+39,r->status,bg);
     unsigned color=r->rgb?vf_role_color(r->rgb):COL_TEXT_BRIGHT;if(r->status==0){unsigned rr=color&255u,gg=(color>>8)&255u,bb=(color>>16)&255u;color=RGBA8((rr+50)/2,(gg+50)/2,(bb+50)/2,255);}
     int reserved=(r->bot?64:0)+(r->owner?40:0),limit=830-reserved;ui_text_bold_clip(78,y+6,FS_BODY,color,r->label,limit);
     int tw=ui_text_bold_w(FS_BODY,r->label);if(tw>limit)tw=limit;int bx=84+tw;
     if(r->owner){/* Compact vector crown, independent of font support. */unsigned gold=RGBA8(235,199,90,255);ui_rect(bx,y+18,18,4,gold);vita2d_draw_line(bx,y+9,bx+4,y+18,gold);vita2d_draw_line(bx+4,y+18,bx+9,y+8,gold);vita2d_draw_line(bx+9,y+8,bx+14,y+18,gold);vita2d_draw_line(bx+14,y+18,bx+18,y+9,gold);bx+=28;}
     if(r->bot){ui_rounded_rect(bx,y+8,42,18,4,COL_BLURPLE);ui_text_bold_clip(bx+5,y+8,FS_TINY,COL_WHITE,"BOT",34);}
     if(r->activity[0]&&r->status>0)ui_text_clip(78,y+29,FS_TINY,COL_TEXT_MUTED,r->activity,840);
    }}
  }y+=h;
 }
 vita2d_disable_clipping();
 int max=vgp_max();if(max){int sh=408*408/(408+max);if(sh<22)sh=22;ui_rounded_rect(948,110+(408-sh)*vgp_scroll/max,4,sh,2,COL_TEXT_MUTED);}
 char footer[220];if(vgp_tab&&vgp_partial)snprintf(footer,sizeof footer,"%s",TR("Recent history limited • Square: refresh • R/O: close","Histórico recente limitado • Quadrado: atualizar • R/O: fechar"));
 else if(!vgp_tab&&vgp_n>=0)snprintf(footer,sizeof footer,"%s: %d | %s: %d | %s",TR("Server members","Membros no servidor"),vgp_total,TR("Online","Online"),vgp_online,TR("First 200 rows • Square: refresh • R/O: close","Primeiras 200 linhas • Quadrado: atualizar • R/O: fechar"));
 else snprintf(footer,sizeof footer,"%s",TR("Left/Right: tabs • Square: refresh • R/O: close","Esquerda/Direita: abas • Quadrado: atualizar • R/O: fechar"));
 ui_text_clip(20,524,FS_TINY,COL_TEXT_MUTED,footer,930);
}
