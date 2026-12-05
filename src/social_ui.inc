/* Bounded, native social tools. All REST calls execute off the draw thread. */
#include "social_features.h"
static int vf_saved_status,vf_social_mode,vf_social_busy,vf_social_done,vf_social_op,vf_social_rc,vf_social_n,vf_social_sel,vf_social_scroll,vf_social_more,vf_report_confirm;
static char vf_social_uid[24],vf_social_cid[24],vf_social_mid[24],vf_social_before[24],vf_report_target_ui[12],vf_report_locale_ui[12],vf_report_screen[64],vf_social_note[512];
static vf_saved_row vf_social_rows[12];
static vf_favorite_row vf_fav_rows[128];
static char vf_fav_gid[24];
static int vf_fav_n;
static int vf_bookmark_seen,vf_bookmark_state=-1;
static char vf_bookmark_uid[24],vf_bookmark_cid[24],vf_bookmark_mid[24];
static json_t *vf_report_data,*vf_report_steps;
static unsigned vf_report_checks;
static const char *vf_social_str(json_t *o,const char *k){const char *s=json_string_value(json_object_get(o,k));return s?s:"";}
static void vf_social_clear_report(void){if(vf_report_data)json_decref(vf_report_data);if(vf_report_steps)json_decref(vf_report_steps);vf_report_data=vf_report_steps=NULL;vf_report_confirm=0;vf_report_checks=0;}
static int vf_social_worker(SceSize n,void *arg){
 (void)n;(void)arg;int op=vf_social_op;
 if(op==1)vf_social_rc=vf_saved_list(vf_social_before,vf_social_rows,12);
 else if(op==2||op==3)vf_social_rc=vf_saved_change(vf_social_cid,vf_social_mid,op==2);
 else if(op==4)vf_report_data=vf_report_flow(vf_report_target_ui,vf_report_locale_ui,&vf_social_rc);
 else if(op==5)vf_social_rc=vf_report_submit(vf_report_target_ui,vf_social_cid,vf_social_mid,vf_social_str(vf_report_data,"revision_hash"),vf_report_locale_ui,vf_report_steps);
 else if(op==6)vf_social_rc=vf_favorite_list(vf_fav_rows,128);
 else if(op==7||op==8)vf_social_rc=vf_favorite_change(vf_social_cid,vf_fav_gid,op==7);
 else if(op==9)vf_social_rc=vf_saved_contains(vf_social_cid,vf_social_mid);
 __atomic_store_n(&vf_social_done,1,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_social_start(int op){
 if(vf_social_busy)return;vf_social_op=op;vf_social_busy=1;__atomic_store_n(&vf_social_done,0,__ATOMIC_RELEASE);
 SceUID t=sceKernelCreateThread("vf_social",vf_social_worker,0x65,0x80000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vf_social_rc=-1;__atomic_store_n(&vf_social_done,1,__ATOMIC_RELEASE);}
}
static void vf_social_poll(void){
 if(s_menu!=1)vf_bookmark_seen=0;
 if(!vf_social_busy||!__atomic_load_n(&vf_social_done,__ATOMIC_ACQUIRE))return;vf_social_busy=0;
 if(strcmp(vf_social_uid,store_me_id())){vf_social_clear_report();vf_social_mode=0;return;}
 int rc=vf_social_rc;
 if(vf_social_op==9){if(vf_bookmark_seen&&!strcmp(vf_bookmark_uid,vf_social_uid)&&!strcmp(vf_bookmark_cid,vf_social_cid)&&!strcmp(vf_bookmark_mid,vf_social_mid))vf_bookmark_state=rc;return;}
 if(vf_social_op==1){vf_saved_status=rc;vf_social_n=rc>=0?rc:0;vf_social_more=rc==12;vf_social_sel=vf_social_scroll=0;if(rc<0)set_toast(TR("Could not load saved messages","Não foi possível carregar mensagens salvas"));}
 else if(vf_social_op==2||vf_social_op==3){set_toast(rc==204?TR("Saved messages updated","Mensagens salvas atualizadas"):TR("Bookmark request failed","Falha ao alterar favorito"));if(vf_social_mode==1){vf_social_before[0]=0;vf_social_start(1);}}
 else if(vf_social_op==4){if(!vf_report_data||rc!=200){snprintf(vf_social_note,sizeof vf_social_note,"%s",TR("Report form unavailable","Formulário de denúncia indisponível"));vf_social_mode=3;}else{const char *id=vf_social_str(vf_report_data,"start_screen_id");snprintf(vf_report_screen,sizeof vf_report_screen,"%s",id);vf_report_steps=json_array();vf_social_sel=vf_social_scroll=0;}}
 else if(vf_social_op==6){vf_fav_n=rc>=0?rc:0;vf_social_sel=vf_social_scroll=0;if(rc<0)set_toast(TR("Could not load favorite channels","Não foi possível carregar canais favoritos"));for(int i=1;i<vf_fav_n;i++){vf_favorite_row row=vf_fav_rows[i];int j=i;while(j>0&&vf_fav_rows[j-1].position>row.position){vf_fav_rows[j]=vf_fav_rows[j-1];j--;}vf_fav_rows[j]=row;}}
 else if(vf_social_op==7||vf_social_op==8){set_toast(rc==200||rc==204?TR("Favorites synced","Favoritos sincronizados"):rc==409?TR("Settings changed on another device; try again","Configurações alteradas em outro dispositivo; tente novamente"):TR("Could not change favorites","Não foi possível alterar favoritos"));vf_social_start(6);}
 else if(vf_social_op==5){snprintf(vf_social_note,sizeof vf_social_note,"%s",rc==200?TR("Report submitted","Denúncia enviada"):rc==409?TR("Report changed or already submitted. Reopen to retry.","Formulário alterado ou denúncia duplicada. Reabra para tentar novamente."):TR("Report not submitted","Denúncia não enviada"));vf_social_mode=3;vf_social_clear_report();}
}
static int vf_bookmark_menu(const char *cid,const char *mid){
 const char *uid=store_me_id();if(!uid||!*uid||!cid||!*cid||!mid||!*mid)return -1;
 if(vf_bookmark_seen&&!strcmp(uid,vf_bookmark_uid)&&!strcmp(cid,vf_bookmark_cid)&&!strcmp(mid,vf_bookmark_mid))return vf_bookmark_state;
 if(vf_social_busy)return -2;
 vf_bookmark_seen=1;vf_bookmark_state=-2;snprintf(vf_bookmark_uid,24,"%s",uid);snprintf(vf_bookmark_cid,24,"%s",cid);snprintf(vf_bookmark_mid,24,"%s",mid);
 snprintf(vf_social_uid,24,"%s",uid);snprintf(vf_social_cid,24,"%s",cid);snprintf(vf_social_mid,24,"%s",mid);vf_social_start(9);return -2;
}
static void vf_social_open(void){
 vf_social_poll();if(vf_social_busy)return;vf_social_clear_report();snprintf(vf_social_uid,24,"%s",store_me_id());vf_social_mode=1;vf_saved_status=0;vf_social_n=0;vf_social_before[0]=0;vf_social_start(1);
}
static void vf_favorite_open(void){vf_social_poll();if(vf_social_busy)return;vf_social_clear_report();snprintf(vf_social_uid,24,"%s",store_me_id());vf_social_mode=4;vf_fav_n=0;vf_social_start(6);}
static void vf_favorite_add(void){
 if(vf_social_busy||!s_have_open||s_open_ch.hidden||s_open_ch.type==CH_CATEGORY)return;
 snprintf(vf_social_cid,24,"%s",s_open_ch.id);snprintf(vf_fav_gid,24,"%s",s_open_ch.type==CH_DM||s_open_ch.type==CH_GROUP_DM?"@me":s_open_gid);vf_social_start(7);
}
static void vf_social_bookmark(const char *cid,const char *mid,int save){
 vf_social_poll();if(vf_social_busy){set_toast(TR("Please retry","Tente novamente"));return;}
 snprintf(vf_social_uid,24,"%s",store_me_id());snprintf(vf_social_cid,24,"%s",cid);snprintf(vf_social_mid,24,"%s",mid);vf_social_start(save?2:3);
}
static void vf_social_report(const char *target,const char *cid,const char *id){
 vf_social_poll();if(vf_social_busy)return;vf_social_clear_report();snprintf(vf_social_uid,24,"%s",store_me_id());snprintf(vf_social_cid,24,"%s",cid?cid:"");snprintf(vf_social_mid,24,"%s",id);
 snprintf(vf_report_target_ui,sizeof vf_report_target_ui,"%s",target);snprintf(vf_report_locale_ui,sizeof vf_report_locale_ui,"%s",TR("en-US","pt-BR"));
 vf_social_mode=2;vf_social_sel=vf_social_scroll=0;vf_social_start(4);
}
static json_t *vf_social_screen(void){
 size_t i;json_t *v;json_array_foreach(json_object_get(vf_report_data,"screens"),i,v)if(!strcmp(vf_social_str(v,"id"),vf_report_screen))return v;return NULL;
}
static void vf_report_outcome(json_t *outcome){
 const char *type=vf_social_str(outcome,"type");
 if(!strcmp(type,"screen")){snprintf(vf_report_screen,sizeof vf_report_screen,"%s",vf_social_str(outcome,"screen_id"));vf_social_sel=vf_social_scroll=0;vf_report_checks=0;}
 else if(!strcmp(type,"submit")){vf_report_confirm=1;vf_social_sel=vf_social_scroll=0;}
 else if(!strcmp(type,"end")){const char *id=vf_social_str(outcome,"notice_id");snprintf(vf_social_note,sizeof vf_social_note,"%s",TR("No report was filed","Nenhuma denúncia foi enviada"));size_t i;json_t *v;json_array_foreach(json_object_get(vf_report_data,"notices"),i,v)if(!strcmp(id,vf_social_str(v,"id")))snprintf(vf_social_note,sizeof vf_social_note,"%s: %s",vf_social_str(v,"title"),vf_social_str(v,"body"));vf_social_mode=3;}
 else {snprintf(vf_social_note,sizeof vf_social_note,"%s",TR("Open the official client for this report option. No report sent.","Abra o cliente oficial para esta opção. Nenhuma denúncia enviada."));vf_social_mode=3;}
}
static int vf_social_count(void){
 if(vf_social_mode==1)return vf_social_n+1+vf_social_more;
 if(vf_social_mode==4)return vf_fav_n+2;
 if(vf_social_mode!=2)return 0;
 if(vf_report_confirm)return 1;
 json_t *sc=vf_social_screen(),*ck=json_object_get(sc,"checklist");size_t n=json_array_size(json_object_get(sc,"options"));
 if(json_is_object(ck)){n=json_array_size(json_object_get(ck,"items"));return n<=32?(int)n+1:0;}
 return n<=64?(n?(int)n:1):0;
}
static void vf_social_pick(int i){
 if(vf_social_busy||i<0||i>=vf_social_count())return;
 if(vf_social_mode==4){
  if(i==vf_fav_n){vf_favorite_add();return;}if(i==vf_fav_n+1){vf_social_start(6);return;}
  vf_favorite_row *r=&vf_fav_rows[i];channel copy;int found=0;store_lock();int n=0;guild *gs=store_guilds(&n);
  for(int g=0;g<n&&!found;g++)if(!strcmp(gs[g].id,r->gid))for(int k=0;k<gs[g].channel_count;k++)if(!gs[g].channels[k].hidden&&!strcmp(gs[g].channels[k].id,r->cid)){copy=gs[g].channels[k];s_guild=g;snprintf(s_cur_guild_id,24,"%s",gs[g].id);found=1;break;}
  if(!found&&!strcmp(r->gid,"@me")){channel *ch=store_find_channel(r->cid);if(ch&&!ch->hidden&&(ch->type==CH_DM||ch->type==CH_GROUP_DM)){copy=*ch;s_guild=-1;s_cur_guild_id[0]=0;found=1;}}
  store_unlock();if(found){vf_social_mode=0;s_pending_open=false;s_side_scroll=0;s_jump_to[0]=0;open_channel(&copy);}else set_toast(TR("Channel unavailable","Canal indisponível"));return;
 }
 if(vf_social_mode==1){
  if(i==vf_social_n){vf_social_before[0]=0;vf_social_start(1);return;}
  if(i==vf_social_n+1){snprintf(vf_social_before,24,"%s",vf_social_rows[vf_social_n-1].mid);vf_social_start(1);return;}
  vf_saved_row *r=&vf_social_rows[i];if(!r->available){set_toast(TR("Message unavailable","Mensagem indisponível"));return;}
  channel copy;int found=0;store_lock();int n=0;guild *gs=store_guilds(&n);
  for(int g=0;g<n&&!found;g++)for(int k=0;k<gs[g].channel_count;k++)if(!gs[g].channels[k].hidden&&!strcmp(gs[g].channels[k].id,r->cid)){copy=gs[g].channels[k];s_guild=g;snprintf(s_cur_guild_id,24,"%s",gs[g].id);found=1;break;}
  if(!found){channel *ch=store_find_channel(r->cid);if(ch&&!ch->hidden&&(ch->type==CH_DM||ch->type==CH_GROUP_DM)){copy=*ch;s_guild=-1;s_cur_guild_id[0]=0;found=1;}}
  store_unlock();if(found){vf_social_mode=0;s_pending_open=false;s_side_scroll=0;snprintf(s_jump_to,24,"%s",r->mid);open_channel(&copy);}else set_toast(TR("Channel unavailable","Canal indisponível"));return;
 }
 if(vf_report_confirm){vf_social_start(5);return;}
 json_t *sc=vf_social_screen(),*ck=json_object_get(sc,"checklist"),*opts=json_object_get(sc,"options"),*step=NULL,*outcome=NULL;
 if(!sc||!vf_report_steps||json_array_size(vf_report_steps)>=16){set_toast(TR("Invalid report form","Formulário inválido"));return;}
 if(json_is_object(ck)){
  json_t *items=json_object_get(ck,"items");unsigned n=(unsigned)json_array_size(items);if(n>32)return;
  if((unsigned)i<n){vf_report_checks^=1u<<i;return;}
  json_t *ids=json_array();for(unsigned k=0;k<n;k++)if(vf_report_checks&(1u<<k))json_array_append_new(ids,json_string(vf_social_str(json_array_get(items,k),"id")));
  if(json_array_size(ids)<(size_t)json_integer_value(json_object_get(ck,"min_checked"))||!json_array_size(ids)){json_decref(ids);set_toast(TR("Select the required items","Selecione os itens obrigatórios"));return;}
  step=json_pack("{s:s,s:o}","screen_id",vf_report_screen,"item_ids",ids);outcome=json_object_get(ck,"outcome");
 }else if(json_array_size(opts)){
  json_t *o=json_array_get(opts,i);outcome=json_object_get(o,"outcome");step=json_pack("{s:s,s:s}","screen_id",vf_report_screen,"option_id",vf_social_str(o,"id"));
 }else{const char *next=vf_social_str(sc,"next_screen_id");if(!*next)return;step=json_pack("{s:s}","screen_id",vf_report_screen);if(!step)return;if(json_array_append_new(vf_report_steps,step)<0)return;snprintf(vf_report_screen,sizeof vf_report_screen,"%s",next);vf_social_sel=vf_social_scroll=0;return;}
 if(!step)return;if(json_array_append_new(vf_report_steps,step)<0)return;vf_report_outcome(outcome);
}
static void vf_social_close(void){if(vf_social_busy)return;vf_social_mode=0;vf_social_clear_report();}
static void vf_social_remove(void){if(vf_social_busy)return;if(vf_social_mode==1&&vf_social_sel<vf_social_n)vf_social_bookmark(vf_social_rows[vf_social_sel].cid,vf_social_rows[vf_social_sel].mid,0);else if(vf_social_mode==4&&vf_social_sel<vf_fav_n){snprintf(vf_social_cid,24,"%s",vf_fav_rows[vf_social_sel].cid);snprintf(vf_fav_gid,24,"%s",vf_fav_rows[vf_social_sel].gid);vf_social_start(8);}}
static void vf_social_input(unsigned p){
 vf_social_poll();if(vf_social_busy)return;if((vf_social_mode==1||vf_social_mode==4)&&(p&(SCE_CTRL_LTRIGGER|SCE_CTRL_RTRIGGER))){if(vf_social_mode==1)vf_favorite_open();else vf_social_open();return;}if(p&SCE_CTRL_CIRCLE){vf_social_close();return;}if(p&SCE_CTRL_SQUARE){vf_social_remove();return;}
 int n=vf_social_count();if(p&SCE_CTRL_UP&&vf_social_sel>0)vf_social_sel--;if(p&SCE_CTRL_DOWN&&vf_social_sel+1<n)vf_social_sel++;if(vf_social_sel<vf_social_scroll)vf_social_scroll=vf_social_sel;if(vf_social_sel>=vf_social_scroll+5)vf_social_scroll=vf_social_sel-4;if(p&SCE_CTRL_CROSS)vf_social_pick(vf_social_sel);
}
static void vf_social_touch(int x,int y,int dy,bool tap){
 vf_social_poll();if(vf_social_busy)return;if(tap&&y>=116&&y<174&&(vf_social_mode==1||vf_social_mode==4)){if(x>=24&&x<474&&vf_social_mode!=1)vf_social_open();else if(x>=486&&x<936&&vf_social_mode!=4)vf_favorite_open();return;}if(tap&&y<60&&x>860){vf_social_close();return;}if(tap&&y>=488&&(vf_social_mode==1||vf_social_mode==4)){vf_social_remove();return;}
 if(!tap&&dy){int v=vf_social_scroll-dy/52;if(v<0)v=0;int max=vf_social_count()-5;if(max<0)max=0;if(v>max)v=max;vf_social_scroll=v;return;}
 if(tap&&y>=190&&y<480){int i=vf_social_scroll+(y-190)/58;if(i<vf_social_count()){vf_social_sel=i;vf_social_pick(i);}}
}
static void vf_social_draw(void){
 vf_social_poll();if(!vf_social_mode)return;ui_rect(0,0,SCREEN_W,SCREEN_H,COL_CHAT);ui_text_bold_clip(24,20,FS_TITLE,COL_TEXT_BRIGHT,vf_social_mode==1?TR("Saved messages / bookmarks","Mensagens salvas / favoritos"):vf_social_mode==4?TR("Favorite channels","Canais favoritos"):TR("Report","Denunciar"),820);ui_text_clip(900,20,FS_TITLE,COL_TEXT_MUTED,"X",40);
 if(vf_social_busy){ui_text_clip(24,84,FS_BODY,COL_TEXT_MUTED,TR("Loading...","Carregando..."),900);return;}
 if(vf_social_mode==3){ui_text_wrapped(24,90,FS_BODY,COL_TEXT_BRIGHT,vf_social_note,912,28);return;}
 json_t *sc=vf_social_screen(),*ck=json_object_get(sc,"checklist");
 if(vf_social_mode==2){ui_text_wrapped(24,65,FS_BODY,COL_TEXT_BRIGHT,vf_report_confirm?TR("Send this report to Fluxer?","Enviar esta denúncia ao Fluxer?"):vf_social_str(sc,"title"),912,26);if(!vf_report_confirm)ui_text_wrapped(24,120,FS_SMALL,COL_TEXT_MUTED,vf_social_str(sc,"subtitle"),912,23);}
 else ui_text_clip(24,84,FS_BODY,COL_TEXT_MUTED,vf_social_mode==4?TR("Select a channel to open it. Square removes it.","Selecione um canal para abri-lo. Quadrado remove."):TR("Select a message to jump to it. Square removes it.","Selecione uma mensagem para abri-la. Quadrado remove."),900);
 if(vf_social_mode==1||vf_social_mode==4){ui_rounded_rect(24,116,450,54,8,vf_social_mode==1?COL_BLURPLE:COL_ELEVATED);ui_rounded_rect(486,116,450,54,8,vf_social_mode==4?COL_BLURPLE:COL_ELEVATED);ui_text_clip(42,130,FS_BODY,COL_TEXT_BRIGHT,TR("Saved messages","Mensagens salvas"),410);ui_text_clip(504,130,FS_BODY,COL_TEXT_BRIGHT,TR("Favorite channels","Canais favoritos"),410);if(vf_social_mode==1&&vf_saved_status<0)ui_text_clip(24,174,FS_TINY,COL_RED,TR("Could not retrieve saved messages","Não foi possível consultar mensagens salvas"),900);}
 int n=vf_social_count();for(int i=vf_social_scroll;i<n&&i<vf_social_scroll+5;i++){
  int y=190+(i-vf_social_scroll)*58;char label[400]="";ui_rounded_rect(24,y,912,52,8,i==vf_social_sel?COL_SELECTED:COL_ELEVATED);
  if(vf_social_mode==1){if(i<vf_social_n){vf_saved_row *r=&vf_social_rows[i];snprintf(label,sizeof label,"%s",r->available?r->author:TR("Message unavailable","Mensagem indisponível"));ui_text_clip(40,y+6,FS_SMALL,COL_TEXT_BRIGHT,label,880);ui_text_clip(40,y+27,FS_SMALL,COL_TEXT_MUTED,r->available?(*r->preview?r->preview:TR("Attachment or message","Anexo ou mensagem")):"",880);continue;}snprintf(label,sizeof label,"%s",i==vf_social_n?TR("Refresh / first page","Atualizar / primeira página"):TR("Next page","Próxima página"));}
  else if(vf_social_mode==4){if(i==vf_fav_n)snprintf(label,sizeof label,"%s",TR("Add current channel","Adicionar canal atual"));else if(i==vf_fav_n+1)snprintf(label,sizeof label,"%s",TR("Refresh","Atualizar"));else{vf_favorite_row *r=&vf_fav_rows[i];store_lock();channel *ch=store_find_channel(r->cid);snprintf(label,sizeof label,"%s",r->label[0]?r->label:ch?ch->name:TR("Unavailable channel","Canal indisponível"));store_unlock();}}
  else if(vf_report_confirm)snprintf(label,sizeof label,"%s",TR("Confirm and submit","Confirmar e enviar"));
  else if(json_is_object(ck)){json_t *items=json_object_get(ck,"items");if(i<(int)json_array_size(items))snprintf(label,sizeof label,"[%c] %s",vf_report_checks&(1u<<i)?'x':' ',vf_social_str(json_array_get(items,i),"label"));else snprintf(label,sizeof label,"%s",TR("Continue","Continuar"));}
  else {json_t *o=json_array_get(json_object_get(sc,"options"),i);snprintf(label,sizeof label,"%s",o?vf_social_str(o,"label"):TR("Continue","Continuar"));}
  ui_text_clip(40,y+14,FS_BODY,COL_TEXT_BRIGHT,label,880);
 }
 if(vf_social_mode==1||vf_social_mode==4)ui_text_clip(24,502,FS_SMALL,COL_TEXT_MUTED,TR("Remove selected favorite (Square)","Remover favorito selecionado (Quadrado)"),900);
}
static unsigned long long vf_typing_at,vf_typing_changed;
static unsigned vf_typing_hash;
static char vf_typing_cid[24];
static void vf_social_typing_pump(void){
 if(!s_compose_active){vf_typing_cid[0]=0;vf_typing_changed=0;return;}
 const char *t=inlinekbd_text();unsigned hash=2166136261u;for(const unsigned char *q=(const unsigned char *)(t?t:"");*q;q++)hash=(hash^*q)*16777619u;
 unsigned long long now=now_ms();if(strcmp(vf_typing_cid,s_compose_cid)){snprintf(vf_typing_cid,24,"%s",s_compose_cid);vf_typing_hash=hash;vf_typing_changed=0;vf_typing_at=0;return;}
 if(hash!=vf_typing_hash){vf_typing_hash=hash;vf_typing_changed=t&&*t?now:0;}
 if(vf_typing_changed&&now-vf_typing_changed<10000&&(!vf_typing_at||now-vf_typing_at>=8000)){vf_typing_send(vf_typing_cid);vf_typing_at=now;}
}
