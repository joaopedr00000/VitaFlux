/* Local folders reuse ThePurpleChat's persisted account overrides and rail. */
static int vf_server_menu,vf_server_sel,vf_folder_sel,vf_folder_scroll,vf_folder_n;
static char vf_server_gid[24],vf_server_uid[24],vf_server_name[96],vf_last_server_tap[24];
static long long vf_last_server_at;
static struct {char id[24],name[96],icon[40];int selected,grouped;} vf_folder_rows[MAX_GUILDS];
static int vf_mute_busy,vf_mute_value;
static char vf_mute_gid[24],vf_mute_uid[24];
#define VF_FOLDER_VISIBLE 8
static int vf_mute_worker(SceSize n,void *arg){
 (void)n;(void)arg;
 store_lock();int ok=!strcmp(vf_mute_uid,store_me_id());store_unlock();
 if(ok){int rc=discord_set_guild_muted(vf_mute_gid,vf_mute_value,s_token,s_cacert);
 set_toast(rc>=200&&rc<300?(vf_mute_value?TR("Server muted","Servidor silenciado"):TR("Server unmuted","Servidor reativado")):TR("Could not change notification settings","Não foi possível alterar notificações"));}
 __atomic_store_n(&vf_mute_busy,0,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_mute_start(int mute){
 if(__atomic_exchange_n(&vf_mute_busy,1,__ATOMIC_ACQ_REL))return;
 snprintf(vf_mute_gid,24,"%s",vf_server_gid);snprintf(vf_mute_uid,24,"%s",vf_server_uid);vf_mute_value=mute;
 SceUID t=sceKernelCreateThread("vf_guild_mute",vf_mute_worker,0x60,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);__atomic_store_n(&vf_mute_busy,0,__ATOMIC_RELEASE);set_toast(TR("Request failed","Falha na solicitação"));}
}
static int vf_server_current(void){
 int found=-1;store_lock();int n=0;guild *gs=store_guilds(&n);
 if(!strcmp(vf_server_uid,store_me_id()))for(int i=0;i<n;i++)if(!strcmp(gs[i].id,vf_server_gid)){found=i;break;}store_unlock();return found;
}
static int vf_server_double(int gi){
 char gid[24]="",uid[24]="",name[96]="";store_lock();int n=0;guild *gs=store_guilds(&n);
 if(gi>=0&&gi<n){snprintf(gid,24,"%s",gs[gi].id);snprintf(name,96,"%s",gs[gi].name);snprintf(uid,24,"%s",store_me_id());}store_unlock();
 if(!gid[0]||!uid[0])return 0;
 long long now=now_ms();int dbl=!strcmp(gid,vf_last_server_tap)&&now>=vf_last_server_at&&now-vf_last_server_at<=550;
 snprintf(vf_last_server_tap,24,"%s",gid);vf_last_server_at=now;
 if(!dbl)return 0;
 vf_last_server_tap[0]=0;snprintf(vf_server_gid,24,"%s",gid);snprintf(vf_server_uid,24,"%s",uid);snprintf(vf_server_name,96,"%s",name);vf_server_menu=1;vf_server_sel=0;return 1;
}
static void vf_folder_begin(void){
 folder_load();vf_folder_n=0;vf_folder_scroll=vf_folder_sel=0;
 store_lock();int n=0;guild *gs=store_guilds(&n);
 if(!strcmp(vf_server_uid,store_me_id()))for(int i=0;i<n&&vf_folder_n<MAX_GUILDS;i++){
  int k=vf_folder_n++;snprintf(vf_folder_rows[k].id,24,"%s",gs[i].id);snprintf(vf_folder_rows[k].name,96,"%s",gs[i].name);snprintf(vf_folder_rows[k].icon,40,"%s",gs[i].icon);
  const guild_folder_entry *e=effective_folder(gs[i].id);vf_folder_rows[k].grouped=e&&e->folder_id[0];vf_folder_rows[k].selected=!strcmp(gs[i].id,vf_server_gid);
  if(vf_folder_rows[k].selected)vf_folder_sel=k;
 }store_unlock();
 vf_folder_scroll=vf_folder_sel>VF_FOLDER_VISIBLE-1?vf_folder_sel-VF_FOLDER_VISIBLE+1:0;vf_server_menu=2;
}
static int vf_folder_count(void){int n=0;for(int i=0;i<vf_folder_n;i++)n+=!!vf_folder_rows[i].selected;return n;}
static void vf_folder_commit(void){
 if(vf_folder_count()<2){set_toast(TR("Select at least two servers","Selecione pelo menos dois servidores"));return;}
 char name[96];if(!ime_get_text(TR("Folder name","Nome da pasta"),"",name,sizeof name)||!name[0])return;
 if(vf_server_current()<0){vf_server_menu=0;return;}
 folder_load();char fid[32];unsigned color=0x5865f2;
 /* RTC helper is already available in the inherited browser. Check IDs
  * under the store lock, including saved overrides for currently absent guilds. */
 unsigned long long serial=(unsigned long long)now_ms();
 int valid=0,needed=0;store_lock();
 for(;;serial++){
  snprintf(fid,sizeof fid,"local-%016llx",serial);
  int exists=0;
  for(int i=0;i<fp.no;i++)if(!strcmp(fp.overrides[i].folder_id,fid)){exists=1;break;}
  if(!exists)for(int i=0;i<fp.nf;i++)if(!strcmp(fp.opened[i],fid)){exists=1;break;}
  if(!exists)break;
 }
 for(int k=0;k<vf_folder_n;k++)if(vf_folder_rows[k].selected&&store_find_guild(vf_folder_rows[k].id)){valid++;int i=0;for(;i<fp.no;i++)if(!strcmp(fp.overrides[i].guild_id,vf_folder_rows[k].id))break;if(i==fp.no)needed++;}
 if(valid<2||fp.no+needed>MAX_GUILDS){store_unlock();set_toast(TR("Folder capacity reached","Limite de pastas atingido"));return;}
 for(int k=0;k<vf_folder_n;k++)if(vf_folder_rows[k].selected&&store_find_guild(vf_folder_rows[k].id))folder_override(vf_folder_rows[k].id,fid,name,color);
 store_unlock();if(!folder_open(fid))folder_toggle(fid);else folder_save();
 vf_server_menu=0;set_toast(TR("Folder created on this Vita","Pasta criada neste Vita"));
}
static const char *vf_server_action(int i){
 switch(i){
 case 0:return TR("Create server folder","Criar pasta de servidores");
 case 1:return TR("Rename current folder","Renomear pasta atual");
 case 2:return TR("Remove from folder","Retirar da pasta");
 case 3:return TR("Mute server","Silenciar servidor");
 case 4:return TR("Unmute server","Reativar notificações");
 case 5:return TR("Mark as read","Marcar como lido");
 case 6:return TR("Server information / invite / leave","Informações / convite / sair");
 default:return TR("Copy server ID","Copiar ID do servidor");
 }
}
static void vf_server_action_do(int i){
 int gi=vf_server_current();if(gi<0){vf_server_menu=0;return;}
 vf_server_menu=0;
 if(i==0){vf_folder_begin();return;}
 if(i==1||i==2){s_guild=gi;folder_edit_local(i==1?1:2);return;}
 if(i==3||i==4){vf_mute_start(i==3);return;}
 if(i==5){s_guild=gi;mark_guild_read();return;}
 if(i==6){s_guild=gi;open_serverinfo(vf_server_gid);return;}
 if(i==7){int rc=clipboard_set_utf8(vf_server_gid);set_toast(rc==0?TR("Copied","Copiado"):TR("Copy failed","Falha ao copiar"));}
}
static void vf_server_input(unsigned p){
 if(p&SCE_CTRL_CIRCLE){vf_server_menu=0;return;}
 if(vf_server_menu==1){
  if(p&SCE_CTRL_UP)vf_server_sel=(vf_server_sel+7)%8;
  if(p&SCE_CTRL_DOWN)vf_server_sel=(vf_server_sel+1)%8;
  if(p&SCE_CTRL_CROSS)vf_server_action_do(vf_server_sel);return;
 }
 if(p&SCE_CTRL_START){vf_folder_commit();return;}
 if(p&SCE_CTRL_UP&&vf_folder_sel>0)vf_folder_sel--;
 if(p&SCE_CTRL_DOWN&&vf_folder_sel+1<vf_folder_n)vf_folder_sel++;
 if(p&SCE_CTRL_CROSS&&vf_folder_sel<vf_folder_n)vf_folder_rows[vf_folder_sel].selected^=1;
 if(vf_folder_sel<vf_folder_scroll)vf_folder_scroll=vf_folder_sel;
 if(vf_folder_sel>=vf_folder_scroll+VF_FOLDER_VISIBLE)vf_folder_scroll=vf_folder_sel-VF_FOLDER_VISIBLE+1;
}
static void vf_server_touch(int x,int y,int dy,bool tap){
 if(vf_server_menu==1){if(!tap)return;if(x<220||x>=740||y<36||y>=508){vf_server_menu=0;return;}
  if(y>=95&&y<95+8*47)vf_server_action_do((y-95)/47);else if(y<88&&x>690)vf_server_menu=0;return;}
 if(!tap){int max=vf_folder_n-VF_FOLDER_VISIBLE;if(max<0)max=0;vf_folder_scroll-=dy/20;if(vf_folder_scroll<0)vf_folder_scroll=0;if(vf_folder_scroll>max)vf_folder_scroll=max;return;}
 if(x<200||x>=760||y<16||y>=528){vf_server_menu=0;return;}
 if(y>=92&&y<92+VF_FOLDER_VISIBLE*44){int i=vf_folder_scroll+(y-92)/44;if(i<vf_folder_n){vf_folder_sel=i;vf_folder_rows[i].selected^=1;}return;}
 if(y>=462&&y<514){if(x>=480)vf_folder_commit();else vf_server_menu=0;}
}
static void vf_server_draw(void){
 if(!vf_server_menu)return;
 if(vf_server_current()<0){vf_server_menu=0;return;}
 ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,176));
 if(vf_server_menu==1){
  ui_rounded_rect(220,36,520,472,12,COL_SIDEBAR);ui_text_bold_clip(238,50,FS_HEADER,COL_TEXT_BRIGHT,vf_server_name,438);pi_draw(PI_X,714,62,22,COL_TEXT_MUTED);
  for(int i=0;i<8;i++){int y=95+i*47;ui_rounded_rect(232,y,496,43,7,i==vf_server_sel?COL_SELECTED:COL_ELEVATED);ui_text_clip(250,y+11,FS_BODY,COL_TEXT_BRIGHT,vf_server_action(i),460);}
  return;
 }
 ui_rounded_rect(200,16,560,512,12,COL_SIDEBAR);ui_text_bold_clip(218,28,FS_HEADER,COL_TEXT_BRIGHT,TR("Create server folder","Criar pasta de servidores"),518);
 ui_text_clip(218,57,FS_TINY,COL_TEXT_MUTED,TR("Select servers • existing folders can be changed","Selecione servidores • pastas existentes podem mudar"),520);
 for(int k=0;k<VF_FOLDER_VISIBLE;k++){int i=vf_folder_scroll+k;if(i>=vf_folder_n)break;int y=92+k*44;char url[200]="";
  if(vf_folder_rows[i].icon[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/icons/%s/%s.png?size=64",vf_folder_rows[i].id,vf_folder_rows[i].icon);
  ui_rounded_rect(212,y,536,40,6,i==vf_folder_sel?COL_SELECTED:COL_ELEVATED);
  draw_avatar(237,y+20,15,url,vf_folder_rows[i].name,COL_BLURPLE);
  ui_text_clip(261,y+9,FS_SMALL,COL_TEXT_BRIGHT,vf_folder_rows[i].name,400);
  if(vf_folder_rows[i].grouped)pi_draw(PI_FOLDER_OPEN,682,y+20,20,COL_TEXT_MUTED);
  ui_rounded_rect(708,y+8,25,25,5,vf_folder_rows[i].selected?COL_BLURPLE:COL_CHAT);if(vf_folder_rows[i].selected)pi_draw(PI_CHECK,720,y+20,18,COL_WHITE);
 }
 char label[80];snprintf(label,sizeof label,TR("Create folder (%d)","Criar pasta (%d)"),vf_folder_count());
 ui_rounded_rect(212,462,252,48,8,COL_ELEVATED);ui_text_clip(232,476,FS_BODY,COL_TEXT_BRIGHT,TR("Cancel","Cancelar"),220);
 ui_rounded_rect(480,462,268,48,8,COL_BLURPLE);ui_text_clip(495,476,FS_BODY,COL_WHITE,label,240);
}
