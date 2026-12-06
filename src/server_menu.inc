/* Remote layout edits run off-thread; legacy local groups may be imported explicitly. */
#include "folder_sync.h"
extern int vf_folder_remote_edit(int,const char (*)[24],int,const char *,unsigned,const vf_folder_local *,int);
static int vf_folder_busy,vf_folder_op,vf_folder_job_n,vf_folder_import_n;
static char vf_folder_job_ids[MAX_GUILDS][24],vf_folder_job_name[96];
static vf_folder_local vf_folder_import_rows[MAX_GUILDS];
static int vf_folder_worker(SceSize n,void *arg){
 (void)n;(void)arg;
 int rc=vf_folder_remote_edit(vf_folder_op,vf_folder_job_ids,vf_folder_job_n,vf_folder_job_name,0x5865f2,vf_folder_import_rows,vf_folder_import_n);
 set_toast(rc==200?TR("Folders synced","Pastas sincronizadas"):rc==409?TR("Layout changed on another device. Try again.","Layout alterado em outro dispositivo. Tente novamente."):rc==-2?TR("No applicable folder changes","Nenhuma alteração de pasta aplicável"):TR("Could not sync folders","Não foi possível sincronizar pastas"));
 __atomic_store_n(&vf_folder_busy,0,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_folder_spawn(int op,const char (*ids)[24],int n,const char *name){
 if(n<0||n>MAX_GUILDS||__atomic_exchange_n(&vf_folder_busy,1,__ATOMIC_ACQ_REL)){set_toast(TR("Folder sync busy","Sincronização em andamento"));return;}
 vf_folder_op=op;vf_folder_job_n=n;vf_folder_import_n=0;snprintf(vf_folder_job_name,sizeof vf_folder_job_name,"%s",name?name:"");
 if(n)memcpy(vf_folder_job_ids,ids,(size_t)n*24);
 if(op==VF_FOLDER_IMPORT){folder_load();store_lock();for(int i=0;i<fp.no&&vf_folder_import_n<MAX_GUILDS;i++)if(store_find_guild(fp.overrides[i].guild_id)&&fp.overrides[i].folder_id[0]){
  vf_folder_local *r=&vf_folder_import_rows[vf_folder_import_n++];snprintf(r->id,24,"%s",fp.overrides[i].guild_id);snprintf(r->folder,32,"%s",fp.overrides[i].folder_id);snprintf(r->name,96,"%s",fp.overrides[i].name);r->color=fp.overrides[i].color;
 }store_unlock();}
 SceUID t=sceKernelCreateThread("vf_folder_sync",vf_folder_worker,0x60,0x80000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
 if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);__atomic_store_n(&vf_folder_busy,0,__ATOMIC_RELEASE);set_toast(TR("Request failed","Falha na solicitação"));}
}
static int vf_server_scroll,vf_server_menu,vf_server_sel,vf_folder_sel,vf_folder_scroll,vf_folder_n;
static char vf_server_gid[24],vf_server_uid[24],vf_server_name[96],vf_last_server_tap[24];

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
static int vf_server_open_context(int gi){
 char gid[24]="",uid[24]="",name[96]="";store_lock();int n=0;guild *gs=store_guilds(&n);
 if(gi>=0&&gi<n){snprintf(gid,24,"%s",gs[gi].id);snprintf(name,96,"%s",gs[gi].name);snprintf(uid,24,"%s",store_me_id());}store_unlock();
 if(!gid[0]||!uid[0])return 0;
 vf_last_server_tap[0]=0;snprintf(vf_server_gid,24,"%s",gid);snprintf(vf_server_uid,24,"%s",uid);snprintf(vf_server_name,96,"%s",name);vf_server_menu=3;vf_server_sel=0;return 1;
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
 char ids[MAX_GUILDS][24];int n=0;
 store_lock();for(int i=0;i<vf_folder_n;i++)if(vf_folder_rows[i].selected&&store_find_guild(vf_folder_rows[i].id))snprintf(ids[n++],24,"%s",vf_folder_rows[i].id);store_unlock();
 if(n<2){set_toast(TR("Select at least two servers","Selecione pelo menos dois servidores"));return;}
 vf_folder_spawn(VF_FOLDER_CREATE,ids,n,name);vf_server_menu=0;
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
 case 7:return TR("Copy server ID","Copiar ID do servidor");
 case 9:return TR("Report server","Denunciar servidor");
 default:return TR("Import local folders (no overwrite)","Importar pastas locais (sem sobrescrever)");
 }
}
static void vf_server_action_do(int i){
 int gi=vf_server_current();if(gi<0){vf_server_menu=0;return;}
 vf_server_menu=0;
 if(i==0){vf_folder_begin();return;}
 if(i==1||i==2){
  char ids[1][24],next[96]="";snprintf(ids[0],24,"%s",vf_server_gid);
  if(i==1&&!ime_get_text(TR("Rename folder","Renomear pasta"),"",next,sizeof next))return;
  vf_folder_spawn(i==1?VF_FOLDER_RENAME:VF_FOLDER_REMOVE,ids,1,next);return;
 }
 if(i==9){vf_social_report("guild","",vf_server_gid);return;}
 if(i==8){vf_folder_spawn(VF_FOLDER_IMPORT,NULL,0,NULL);return;}
 if(i==3||i==4){vf_mute_start(i==3);return;}
 if(i==5){s_guild=gi;mark_guild_read();return;}
 if(i==6){s_guild=gi;open_serverinfo(vf_server_gid);return;}
 if(i==7){int rc=clipboard_set_utf8(vf_server_gid);set_toast(rc==0?TR("Copied","Copiado"):TR("Copy failed","Falha ao copiar"));}
}
static void vf_server_quick(int i){
 if(i==0){vf_server_action_do(5);return;}
 if(i==1){vf_server_menu=4;vf_server_sel=0;return;}
 vf_server_menu=1;vf_server_sel=0;vf_server_scroll=0;
}
static void vf_server_input(unsigned p){
 if(p&SCE_CTRL_CIRCLE){vf_server_menu=(vf_server_menu==1||vf_server_menu==4)?3:0;vf_server_sel=0;return;}
 if(vf_server_menu==3||vf_server_menu==4){int n=vf_server_menu==3?3:2;
  if(p&SCE_CTRL_UP)vf_server_sel=(vf_server_sel+n-1)%n;
  if(p&SCE_CTRL_DOWN)vf_server_sel=(vf_server_sel+1)%n;
  if(p&SCE_CTRL_CROSS){if(vf_server_menu==3)vf_server_quick(vf_server_sel);else vf_server_action_do(3+vf_server_sel);}return;
 }
 if(vf_server_menu==1){
  if(p&SCE_CTRL_UP)vf_server_sel=(vf_server_sel+9)%10;
  if(p&SCE_CTRL_DOWN)vf_server_sel=(vf_server_sel+1)%10;
  if(p&(SCE_CTRL_UP|SCE_CTRL_DOWN)){int first=vf_server_scroll/56;if(vf_server_sel<first)vf_server_scroll=vf_server_sel*56;else if(vf_server_sel>=first+7)vf_server_scroll=(vf_server_sel-6)*56;}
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
 if(vf_server_menu==3||vf_server_menu==4){if(!tap)return;int n=vf_server_menu==3?3:2;
  if(x<170||x>=790||y<114||y>=182+n*64){vf_server_menu=0;return;}
  if(y>=182){int i=(y-182)/64;if(i<n){if(vf_server_menu==3)vf_server_quick(i);else vf_server_action_do(3+i);}}return;
 }
 if(vf_server_menu==1){if(!tap){vf_server_scroll-=dy;if(vf_server_scroll<0)vf_server_scroll=0;if(vf_server_scroll>168)vf_server_scroll=168;return;}if(x<170||x>=790||y<30||y>=514){vf_server_menu=0;return;}
  if(y>=96&&y<96+7*56)vf_server_action_do(vf_server_scroll/56+(y-96)/56);else if(y<96&&x>730)vf_server_menu=3;return;}
 if(!tap){int max=vf_folder_n-VF_FOLDER_VISIBLE;if(max<0)max=0;vf_folder_scroll-=dy/20;if(vf_folder_scroll<0)vf_folder_scroll=0;if(vf_folder_scroll>max)vf_folder_scroll=max;return;}
 if(x<200||x>=760||y<16||y>=528){vf_server_menu=0;return;}
 if(y>=92&&y<92+VF_FOLDER_VISIBLE*44){int i=vf_folder_scroll+(y-92)/44;if(i<vf_folder_n){vf_folder_sel=i;vf_folder_rows[i].selected^=1;}return;}
 if(y>=462&&y<514){if(x>=480)vf_folder_commit();else vf_server_menu=0;}
}
static void vf_server_draw(void){
 if(!vf_server_menu)return;
 if(vf_server_current()<0){vf_server_menu=0;return;}
 ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,176));
 if(vf_server_menu==3||vf_server_menu==4){
  int quick=vf_server_menu==3,n=quick?3:2;ui_rounded_rect(170,114,620,68+n*64,20,COL_SIDEBAR);
  ui_text_bold_clip(192,136,FS_HEADER,COL_TEXT_BRIGHT,quick?vf_server_name:TR("Notification settings","Configurações de notificação"),576);
  for(int i=0;i<n;i++){int y=182+i*64;const char *label=quick?(i==0?vf_server_action(5):i==1?TR("Notification settings","Configurações de notificação"):TR("More options","Mais opções")):vf_server_action(3+i);
   ui_rounded_rect(182,y,596,58,15,i==vf_server_sel?COL_SELECTED:COL_ELEVATED);pi_draw(i==0?PI_CHECK:i==1?PI_BELL:PI_LIST,210,y+29,26,COL_TEXT_BRIGHT);ui_text_clip(238,y+17,FS_BODY,COL_TEXT_BRIGHT,label,520);}
  return;
 }
 if(vf_server_menu==1){
  ui_rounded_rect(170,30,620,484,20,COL_SIDEBAR);ui_text_bold_clip(192,50,FS_HEADER,COL_TEXT_BRIGHT,vf_server_name,520);pi_draw(PI_X,754,62,26,COL_TEXT_MUTED);
  for(int k=0;k<7;k++){int i=vf_server_scroll/56+k,y=96+k*56;unsigned col=i==9?COL_RED:COL_TEXT_BRIGHT;ui_rounded_rect(182,y,596,51,14,i==vf_server_sel?COL_SELECTED:COL_ELEVATED);pi_draw(i==5?PI_CHECK:i==3||i==4?PI_BELL:PI_LIST,210,y+25,24,col);ui_text_clip(238,y+13,FS_BODY,col,vf_server_action(i),520);}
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
 ui_rounded_rect(212,462,252,48,14,COL_ELEVATED);ui_text_clip(232,476,FS_BODY,COL_TEXT_BRIGHT,TR("Cancel","Cancelar"),220);
 ui_rounded_rect(480,462,268,48,14,COL_BLURPLE);ui_text_clip(495,476,FS_BODY,COL_WHITE,label,240);
}
