/* Native settings workspace: original Fluxer-inspired hierarchy, two scroll
 * regions, controller focus and actual local/remote settings. */
enum { VF_PAGE_PROFILE=11,VF_PAGE_PRIVACY=12,VF_PAGE_NOTIF=13,VF_PAGE_CHAT=14,VF_PAGE_THEMES=15,VF_PAGE_BLOCKED=16,VF_PAGE_CONNECTIONS=17,VF_PAGE_PREMIUM=18,VF_PAGE_GIFTS=19,VF_PAGE_DEVICES=20,VF_PAGE_AUTHORIZED=21 };
enum { VF_ACT_PRONOUN=2000,VF_ACT_TIMEZONE,VF_ACT_REMOVE_AVATAR,VF_ACT_REMOVE_BANNER,VF_ACT_BLOCKED,VF_ACT_REFRESH,VF_ACT_REMOTE_RELOAD,VF_ACT_PROFILE_ALL,VF_ACT_PROFILE_SMALL,VF_ACT_PROFILE_FRIENDS,VF_ACT_FRIEND_ALL,VF_ACT_FRIEND_MUTUAL,VF_ACT_FRIEND_GUILD,VF_ACT_DM_MEMBER,VF_ACT_DM_BOT,VF_ACT_CALL_SOURCE,VF_ACT_CALL_SILENT,VF_ACT_GROUP_SOURCE,VF_ACT_VOICE_FOCUSED,VF_ACT_VOICE_DIRECT,VF_ACT_VOICE_CUSTOM,VF_ACT_SEARCH,VF_ACT_REFRESH_BLOCKED,VF_ACT_BLOCK_BASE=2200,VF_ACT_COLOR_BASE=2300,VF_ACT_THEME_DARK=2320,VF_ACT_THEME_LIGHT,VF_ACT_TZ_VISIBILITY,VF_ACT_TZ_CLEAR,VF_ACT_SENSITIVE_FRIEND,VF_ACT_SENSITIVE_OTHER,VF_ACT_SENSITIVE_GUILD,VF_ACT_EXTRA_REFRESH,VF_ACT_EXPORT,VF_ACT_EXPORT_REFRESH,VF_ACT_CAM_TEST,VF_ACT_CAM_MIRROR,VF_ACT_CAM_DEVICE,VF_ACT_VOICE_SHARE,VF_ACT_BADGES_REFRESH,VF_ACT_DEVICES,VF_ACT_AUTHORIZED,VF_ACT_LIST_REFRESH,VF_ACT_CONN_VIS=2400,VF_ACT_CONN_REMOVE=2440,VF_ACT_BADGE_BASE=2500,VF_ACT_OAUTH_BASE=2600 };
#include "settings_extra.h"
#include "settings_rules.h"
#include "ui/camera.h"
extern int vf_remote_settings(int,int,int,int *);
static int vf_remote_values[11],vf_remote_result[11],vf_remote_valid,vf_remote_busy,vf_remote_done,vf_remote_rc;
static int vf_remote_field,vf_remote_op,vf_remote_value;
static int vf_remote_worker(SceSize sz,void *arg){
    (void)sz;(void)arg;
    vf_remote_rc=vf_remote_settings(vf_remote_field,vf_remote_op,vf_remote_value,vf_remote_result);
    __atomic_store_n(&vf_remote_done,1,__ATOMIC_RELEASE);
    return sceKernelExitDeleteThread(0);
}
static void vf_remote_start(int field,int op,int value){
    if(vf_remote_busy)return;
    vf_remote_field=field;vf_remote_op=op;vf_remote_value=value;vf_remote_busy=1;
    __atomic_store_n(&vf_remote_done,0,__ATOMIC_RELEASE);
    SceUID t=sceKernelCreateThread("vf_settings",vf_remote_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vf_remote_busy=0;set_toast(TR("Settings request failed","Falha ao consultar configurações"));}
}
static void vf_remote_poll(void){
    if(!vf_remote_busy||!__atomic_load_n(&vf_remote_done,__ATOMIC_ACQUIRE))return;
    vf_remote_busy=0;
    if(vf_remote_rc==200){memcpy(vf_remote_values,vf_remote_result,sizeof vf_remote_values);vf_remote_valid=1;if(vf_remote_field>=0)set_toast(TR("Synced with Fluxer","Sincronizado com Fluxer"));}
    else{vf_remote_valid=0;set_toast(TR("Server rejected or unavailable; refresh","Servidor recusou ou indisponível; atualize"));}
}
static discord_relationship vf_blocked[64],vf_blocked_result[64];
static int vf_block_count=-1,vf_block_result,vf_block_busy,vf_block_done,vf_block_armed=-1,vf_block_op;
static char vf_block_id[24];
static int vf_block_worker(SceSize sz,void *arg){
    (void)sz;(void)arg;
    if(vf_block_op&&discord_friend_remove(vf_block_id,s_token,s_cacert)/100!=2){vf_block_result=-1;}
    else{
        discord_relationship *all=calloc(512,sizeof *all);
        int n=all?discord_get_relationships(all,512,s_token,s_cacert):-1;
        vf_block_result=n<0?-1:0;
        if(n>=0)for(int i=0;i<n&&vf_block_result<64;i++)if(all[i].type==2)vf_blocked_result[vf_block_result++]=all[i];
        free(all);
    }
    __atomic_store_n(&vf_block_done,1,__ATOMIC_RELEASE);
    return sceKernelExitDeleteThread(0);
}
static void vf_block_start(int op,const char *id){
    if(vf_block_busy)return;
    vf_block_op=op;snprintf(vf_block_id,sizeof vf_block_id,"%s",id?id:"");
    vf_block_busy=1;vf_block_armed=-1;__atomic_store_n(&vf_block_done,0,__ATOMIC_RELEASE);
    SceUID t=sceKernelCreateThread("vf_blocklist",vf_block_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vf_block_busy=0;vf_block_count=-1;}
}
static void vf_block_poll(void){
    if(!vf_block_busy||!__atomic_load_n(&vf_block_done,__ATOMIC_ACQUIRE))return;
    vf_block_busy=0;vf_block_count=vf_block_result;
    if(vf_block_count>=0)memcpy(vf_blocked,vf_blocked_result,(size_t)vf_block_count*sizeof *vf_blocked);
    else set_toast(TR("Could not load blocked users","Não foi possível carregar bloqueados"));
}
static void vf_refresh_profile(void){
    if(s_me_loading)return;
    s_me_loading=true;SceUID t=sceKernelCreateThread("vf_profile",me_prof_worker,0x60,0x100000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);s_me_loading=false;}
}
static vf_connection_row vf_connections[32],vf_connections_result[32],vf_conn_action;
static vf_account_service vf_gifts,vf_export,vf_service_result;
static int vf_conn_count=-1,vf_conn_result,vf_extra_busy,vf_extra_done,vf_extra_rc,vf_extra_op,vf_extra_visibility,vf_conn_armed=-1,vf_export_armed;
static int vf_extra_worker(SceSize sz,void *arg){
    (void)sz;(void)arg;vf_extra_rc=200;
    if(vf_extra_op<=2){
        if(vf_extra_op){vf_extra_rc=vf_connection_change(&vf_conn_action,vf_extra_op,vf_extra_visibility);}
        vf_conn_result=vf_connection_fetch(vf_connections_result,32);
    }else vf_extra_rc=vf_account_service_get(vf_extra_op==3?0:1,vf_extra_op==5,&vf_service_result);
    __atomic_store_n(&vf_extra_done,1,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_extra_start(int op,const vf_connection_row *row,int value){
    if(vf_extra_busy)return;
    vf_extra_busy=1;vf_extra_op=op;vf_extra_visibility=value;if(row)vf_conn_action=*row;vf_conn_armed=-1;vf_export_armed=0;
    __atomic_store_n(&vf_extra_done,0,__ATOMIC_RELEASE);
    SceUID t=sceKernelCreateThread("vf_account_extra",vf_extra_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vf_extra_busy=0;set_toast(TR("Request failed","Falha na solicitação"));}
}
static void vf_extra_poll(void){
    if(!vf_extra_busy||!__atomic_load_n(&vf_extra_done,__ATOMIC_ACQUIRE))return;
    vf_extra_busy=0;
    if(vf_extra_op<=2){vf_conn_count=vf_conn_result;if(vf_conn_count>=0)memcpy(vf_connections,vf_connections_result,(size_t)vf_conn_count*sizeof *vf_connections);}
    else if(vf_extra_op==3)vf_gifts=vf_service_result;else vf_export=vf_service_result;
    if(vf_extra_rc<200||vf_extra_rc>=300)set_toast(TR("Request rejected or unavailable","Solicitação recusada ou indisponível"));
    else if(vf_extra_op==1||vf_extra_op==2||vf_extra_op==5)set_toast(TR("Server accepted","Servidor confirmou"));
}
static int vf_account_expanded=1,vf_privacy_expanded;
static vf_account_row vf_rows[3][64],vf_rows_result[64],vf_rows_action;
static int vf_rows_count[3]={-1,-1,-1},vf_rows_kind,vf_rows_change,vf_rows_result_n,vf_rows_rc,vf_rows_busy,vf_rows_done,vf_oauth_armed=-1;
static int vf_rows_worker(SceSize sz,void *arg){
    (void)sz;(void)arg;vf_rows_rc=200;
    if(vf_rows_change)vf_rows_rc=vf_account_row_change(vf_rows_kind,&vf_rows_action);
    vf_rows_result_n=vf_account_rows(vf_rows_kind,vf_rows_result,64);
    __atomic_store_n(&vf_rows_done,1,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_rows_start(int kind,int change,const vf_account_row *row){
    if(vf_rows_busy)return;
    vf_rows_kind=kind;vf_rows_change=change;if(row)vf_rows_action=*row;
    vf_rows_busy=1;vf_oauth_armed=-1;__atomic_store_n(&vf_rows_done,0,__ATOMIC_RELEASE);
    SceUID t=sceKernelCreateThread("vf_account_rows",vf_rows_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(t<0||sceKernelStartThread(t,0,NULL)<0){if(t>=0)sceKernelDeleteThread(t);vf_rows_busy=0;vf_rows_count[kind]=-1;}
}
static void vf_rows_poll(void){
    if(!vf_rows_busy||!__atomic_load_n(&vf_rows_done,__ATOMIC_ACQUIRE))return;
    vf_rows_busy=0;vf_rows_count[vf_rows_kind]=vf_rows_result_n;
    if(vf_rows_result_n>=0)memcpy(vf_rows[vf_rows_kind],vf_rows_result,(size_t)vf_rows_result_n*sizeof *vf_rows_result);
    if(vf_rows_rc<200||vf_rows_rc>=300||vf_rows_result_n<0)set_toast(TR("Request failed or unavailable","Solicitação falhou ou indisponível"));
    else if(vf_rows_change)set_toast(TR("Server confirmed","Servidor confirmou"));
}
static void vf_page_changed(int page){
    vf_nav_selected=page;vf_pending_jump=0;
    if(page==0||page==VF_PAGE_BLOCKED)vf_account_expanded=1;
    if(page==VF_PAGE_PRIVACY)vf_privacy_expanded=1;
    vf_remote_poll();vf_block_poll();vf_extra_poll();vf_block_armed=-1;vf_conn_armed=-1;vf_export_armed=0;
    if(page==VF_PAGE_PRIVACY){vf_remote_valid=0;vf_remote_start(-1,0,0);}
    if(page==VF_PAGE_BLOCKED)vf_block_start(0,NULL);
    if(page==VF_PAGE_CONNECTIONS)vf_extra_start(0,NULL,0);
    if(page==VF_PAGE_GIFTS)vf_extra_start(3,NULL,0);
    vf_rows_poll();vf_oauth_armed=-1;
    if(page==VF_PAGE_PROFILE)vf_rows_start(0,0,NULL);
    if(page==VF_PAGE_DEVICES)vf_rows_start(1,0,NULL);
    if(page==VF_PAGE_AUTHORIZED)vf_rows_start(2,0,NULL);
}
static const char *vf_page_name(int p){
    switch(p){
    case 0:return TR("Account","Conta");case 1:return TR("App lock","Senha local");case 2:return TR("Voice & video","Voz e vídeo");case 3:return TR("Appearance","Aparência");case 4:return TR("Accessibility","Acessibilidade");case 5:return TR("Advanced","Avançado");case 6:return TR("Language & time","Idioma e horário");case 7:return TR("Log out","Sair");case 8:return TR("Device security","Segurança local");case 9:return TR("Diagnostics","Diagnóstico");case 10:return TR("About & updates","Sobre e atualizações");case VF_PAGE_PROFILE:return TR("Profile","Perfil");case VF_PAGE_PRIVACY:return TR("Privacy","Privacidade");case VF_PAGE_NOTIF:return TR("Notifications","Notificações");case VF_PAGE_CHAT:return TR("Chat","Chat");case VF_PAGE_THEMES:return TR("Themes","Temas");case VF_PAGE_BLOCKED:return TR("Blocked users","Usuários bloqueados");case VF_PAGE_CONNECTIONS:return TR("Connections","Conexões");case VF_PAGE_PREMIUM:return "Fluxer Plutonium";case VF_PAGE_GIFTS:return TR("Gifts","Presentes");case VF_PAGE_DEVICES:return TR("Devices","Dispositivos");case VF_PAGE_AUTHORIZED:return TR("Authorized apps","Aplicativos autorizados");case 100:return TR("Login details","Detalhes de login");case 101:return TR("Security","Segurança");case 102:return TR("Sessions","Sessões");case 103:return TR("Danger zone","Zona de perigo");case 110:return TR("Profile privacy","Privacidade do perfil");case 111:return TR("Friends and DMs","Amigos e DMs");case 112:return TR("Communication","Comunicação");case 113:return TR("Sensitive content","Conteúdo sensível");case 114:return TR("Data export","Exportação de dados");default:return "";}
}
static int vf_nav_group(int p){if(p==0||p==VF_PAGE_BLOCKED||p==VF_PAGE_PRIVACY||p==VF_PAGE_CONNECTIONS||p==8)return 1;if(p==VF_PAGE_PREMIUM||p==VF_PAGE_GIFTS)return 4;if(p==3||p==VF_PAGE_THEMES||p==VF_PAGE_NOTIF||p==VF_PAGE_CHAT||p==2||p==4||p==6)return 2;return 3;}
static const char *vf_group_name(int g){return g==1?TR("Your account","Sua conta"):g==4?TR("Billing","Cobrança"):g==2?TR("App settings","Configurações do app"):TR("Advanced & support","Avançado e suporte");}
static const char *vf_page_keywords(int p){switch(p){case VF_PAGE_PROFILE:return "avatar banner pronouns pronomes bio biografia cor hex status";case 0:return "email login password senha segurança sessão";case VF_PAGE_PRIVACY:return "amigos friends mensagens dm chamadas calls grupos";case 2:return "camera câmera mic audio áudio volume eco ptt";case 3:case 4:return "font fonte zoom escala";case VF_PAGE_THEMES:return "dark light claro escuro cor";case 9:return "logs cpu ram";default:return "";}}
static int vf_nav_match(int p){return !vf_settings_query[0]||istrstr(vf_page_name(p),vf_settings_query)||istrstr(vf_page_keywords(p),vf_settings_query);}
static int vf_clamp(int v,int max){return vf_settings_clamp(v,max);}
static void vf_nav_reveal(int idx){
    if(idx<0||idx>=vf_nav_count||vf_nav_pages[idx]==VF_PAGE_PROFILE)return;
    int y=vf_nav_y[idx];if(y<146)vf_nav_scroll=vf_clamp(vf_nav_scroll+y-146,vf_nav_max);
    else if(y+vf_nav_h[idx]>536)vf_nav_scroll=vf_clamp(vf_nav_scroll+y+vf_nav_h[idx]-536,vf_nav_max);
}
static void vf_scroll(int delta){s_set_scroll=vf_clamp(s_set_scroll+delta,vf_content_max);}
static void vf_focus_reveal(void){
    if(s_settings_focus<0||s_settings_focus>=s_setting_n)return;
    setting_hit h=s_setting_hits[s_settings_focus];
    s_set_scroll=vf_settings_reveal(s_set_scroll,vf_content_max,h.y,h.h,74,532);
}
static int vf_refocus_after_scroll;
static void vf_focus_visible(void){
    if(!s_settings_content_focus)return;
    for(int i=0;i<s_setting_n;i++){setting_hit h=s_setting_hits[i];if(h.y>=66&&h.y+h.h<=536){s_settings_focus=i;return;}}
    s_settings_focus=0;
}
static void vf_settings_search(void){
    char q[96];if(ime_get_text(TR("Search settings","Pesquisar configurações"),vf_settings_query,q,sizeof q)){
        snprintf(vf_settings_query,sizeof vf_settings_query,"%s",q);vf_nav_scroll=0;s_settings_content_focus=false;
    }
}
static int vf_subpage(int id){return id>=100&&id<=103?0:id>=110&&id<=114?VF_PAGE_PRIVACY:-1;}
static void vf_nav_choose(int id,int tap){
    int page=vf_subpage(id);
    if(page>=0){if(s_settings_page!=page)settings_select_page(page);vf_nav_selected=id;vf_pending_jump=id;s_settings_content_focus=false;return;}
    if(tap&&id==s_settings_page&&(id==0||id==VF_PAGE_PRIVACY)){if(id==0)vf_account_expanded=!vf_account_expanded;else vf_privacy_expanded=!vf_privacy_expanded;vf_nav_selected=id;return;}
    settings_select_page(id);
}
#include "timezone_choices.h"
static int vf_tz_open,vf_tz_sel,vf_tz_scroll;
#define VF_TZ_VISIBLE 9
static void vf_tz_reveal(void){
 if(vf_tz_sel<vf_tz_scroll)vf_tz_scroll=vf_tz_sel;
 if(vf_tz_sel>=vf_tz_scroll+VF_TZ_VISIBLE)vf_tz_scroll=vf_tz_sel-VF_TZ_VISIBLE+1;
}
static void vf_tz_begin(void){
 vf_tz_sel=vf_tz_index(vf_timezone);if(vf_tz_sel<0)vf_tz_sel=vf_tz_index("Etc/UTC");
 vf_tz_scroll=vf_tz_sel;vf_tz_scroll=vf_clamp(vf_tz_scroll,VF_TZ_COUNT-VF_TZ_VISIBLE);vf_tz_open=1;
}
static void vf_tz_apply(void){
 if(vf_tz_sel<0||vf_tz_sel>=VF_TZ_COUNT)return;
 const char *id=vf_timezones[vf_tz_sel].iana;
 if(vf_profile_text(1,id)==200){if(!vf_timezone[0])vf_tzflags=0;snprintf(vf_timezone,sizeof vf_timezone,"%s",id);vf_tz_open=0;set_toast(TR("Profile saved","Perfil salvo"));}
 else set_toast(TR("Server rejected change","Servidor recusou a alteração"));
}
static void vf_tz_input(unsigned p){
 if(p&SCE_CTRL_CIRCLE){vf_tz_open=0;return;}
 if(p&SCE_CTRL_UP)vf_tz_sel=vf_clamp(vf_tz_sel-1,VF_TZ_COUNT-1);
 if(p&SCE_CTRL_DOWN)vf_tz_sel=vf_clamp(vf_tz_sel+1,VF_TZ_COUNT-1);
 if(p&SCE_CTRL_LTRIGGER)vf_tz_sel=vf_clamp(vf_tz_sel-VF_TZ_VISIBLE,VF_TZ_COUNT-1);
 if(p&SCE_CTRL_RTRIGGER)vf_tz_sel=vf_clamp(vf_tz_sel+VF_TZ_VISIBLE,VF_TZ_COUNT-1);
 vf_tz_reveal();if(p&SCE_CTRL_CROSS)vf_tz_apply();
}
static void vf_tz_touch(int x,int y,int dy,bool tap){
 if(!tap){vf_tz_scroll=vf_clamp(vf_tz_scroll-dy/24,VF_TZ_COUNT-VF_TZ_VISIBLE);return;}
 if(x<194||x>=766||y<22||y>=522){vf_tz_open=0;return;}
 if(y<70&&x>=710){vf_tz_open=0;return;}
 if(y>=92&&y<92+VF_TZ_VISIBLE*40){int i=vf_tz_scroll+(y-92)/40;if(i<VF_TZ_COUNT)vf_tz_sel=i;return;}
 if(y>=466&&y<510){if(x>=480)vf_tz_apply();else vf_tz_open=0;}
}
static void vf_tz_draw(void){
 if(!vf_tz_open)return;
 ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,180));ui_rounded_rect(194,22,572,500,12,COL_SIDEBAR);
 ui_text_bold_clip(212,37,FS_HEADER,COL_TEXT_BRIGHT,TR("Edit timezone","Editar fuso horário"),490);pi_draw(PI_X,739,48,22,COL_TEXT_MUTED);
 ui_text_clip(212,67,FS_TINY,COL_TEXT_MUTED,TR("UTC offsets • regional zones may observe DST","Fusos UTC • zonas regionais podem ter horário de verão"),535);
 for(int k=0;k<VF_TZ_VISIBLE;k++){int i=vf_tz_scroll+k;if(i>=VF_TZ_COUNT)break;int y=92+k*40;char label[24];vf_tz_label(i,label,sizeof label);
  ui_rounded_rect(208,y,542,36,6,i==vf_tz_sel?COL_SELECTED:COL_ELEVATED);
  ui_text_bold_clip(220,y+7,FS_SMALL,COL_TEXT_BRIGHT,label,115);
  ui_text_clip(345,y+8,FS_SMALL,COL_TEXT_MUTED,vf_timezones[i].iana,355);
  if(!strcmp(vf_timezone,vf_timezones[i].iana))pi_draw(PI_CHECK,726,y+18,18,COL_GREEN);
 }
 ui_rounded_rect(208,466,252,44,8,COL_ELEVATED);ui_text_clip(228,478,FS_BODY,COL_TEXT_BRIGHT,TR("Cancel","Cancelar"),220);
 ui_rounded_rect(480,466,270,44,8,COL_BLURPLE);ui_text_clip(500,478,FS_BODY,COL_WHITE,TR("Save timezone","Salvar fuso"),235);
}

static void vf_settings_input(unsigned pressed,unsigned held,int ly){
    if(vf_tz_open){vf_tz_input(pressed);return;}
    (void)held;vf_remote_poll();vf_block_poll();vf_extra_poll();
    if(pressed&SCE_CTRL_CIRCLE){if(s_settings_page==1||s_settings_page==VF_PAGE_DEVICES||s_settings_page==VF_PAGE_AUTHORIZED||s_settings_page==VF_PAGE_BLOCKED)settings_select_page(0);else s_settings_open=false;return;}
    if(pressed&SCE_CTRL_TRIANGLE){vf_settings_search();return;}
    if(pressed&SCE_CTRL_RIGHT){s_settings_content_focus=true;vf_focus_reveal();}
    if(pressed&SCE_CTRL_LEFT)s_settings_content_focus=false;
    if(s_settings_content_focus){
        if((pressed&SCE_CTRL_UP)&&s_settings_focus>0){s_settings_focus--;vf_focus_reveal();}
        if((pressed&SCE_CTRL_DOWN)&&s_settings_focus+1<s_setting_n){s_settings_focus++;vf_focus_reveal();}
        if((pressed&SCE_CTRL_CROSS)&&s_settings_focus<s_setting_n){setting_hit h=s_setting_hits[s_settings_focus];if(h.y>=66&&h.y+h.h<=536)settings_action(h.id,h.x+h.w/2,1);else vf_focus_reveal();}
        if(pressed&(SCE_CTRL_LTRIGGER|SCE_CTRL_RTRIGGER)){
            setting_hit h={0};if(s_settings_focus<s_setting_n)h=s_setting_hits[s_settings_focus];
            if(h.id==SA_MIC_GAIN||h.id==SA_OUT_GAIN){int gain=h.id==SA_MIC_GAIN?g_settings.mic_gain:g_settings.output_gain;gain+=(pressed&SCE_CTRL_RTRIGGER)?5:-5;gain=vf_clamp(gain,200);settings_action(h.id,h.x+(gain*(h.w-1)+100)/200,1);}
            else{vf_scroll((pressed&SCE_CTRL_RTRIGGER)?360:-360);vf_refocus_after_scroll=1;}
        }
        if(ly>34||ly< -34){vf_scroll(ly/9);vf_refocus_after_scroll=1;}
    }else{
        int i=settings_nav_index();
        if((pressed&SCE_CTRL_UP)&&i>0){vf_nav_reveal(i-1);vf_nav_choose(vf_nav_pages[i-1],0);}
        if((pressed&SCE_CTRL_DOWN)&&i+1<vf_nav_count){vf_nav_reveal(i+1);vf_nav_choose(vf_nav_pages[i+1],0);}
        if(pressed&SCE_CTRL_CROSS){s_settings_content_focus=true;vf_focus_reveal();}
        if(ly>34||ly< -34){vf_nav_scroll=vf_clamp(vf_nav_scroll+ly/9,vf_nav_max);}
    }
}
static void vf_settings_touch(int x,int y,int dy,bool tap){
    if(vf_tz_open){vf_tz_touch(x,y,dy,tap);return;}
    if(tap&&x>=900&&y<62){if(s_settings_page==1||s_settings_page==VF_PAGE_DEVICES||s_settings_page==VF_PAGE_AUTHORIZED||s_settings_page==VF_PAGE_BLOCKED)settings_select_page(0);else s_settings_open=false;return;}
    if(x<SETTINGS_NAV_W){
        if(!tap){if(y>=146)vf_nav_scroll=vf_clamp(vf_nav_scroll-dy,vf_nav_max);return;}
        if(y<54){vf_settings_search();return;}
        if(y>=56&&y<132){settings_select_page(VF_PAGE_PROFILE);s_settings_content_focus=true;return;}
        if(y>=146&&y<536)for(int i=0;i<vf_nav_count;i++)if(vf_nav_pages[i]!=VF_PAGE_PROFILE&&y>=vf_nav_y[i]&&y<vf_nav_y[i]+vf_nav_h[i]){vf_nav_choose(vf_nav_pages[i],1);return;}
        return;
    }
    if(y<66||y>=536)return;
    if(!tap&&vf_content_max>0){
        /* Horizontal slider drag versus vertical page drag; switches only react to taps. */
        if(dy>=-5&&dy<=5)for(int i=0;i<s_setting_n;i++){setting_hit h=s_setting_hits[i];if((h.id==SA_MIC_GAIN||h.id==SA_OUT_GAIN)&&x>=h.x&&x<h.x+h.w&&y>=h.y&&y<h.y+h.h){settings_action(h.id,x,1);return;}}
        vf_scroll(-dy);s_settings_content_focus=true;vf_refocus_after_scroll=1;return;
    }
    for(int i=0;i<s_setting_n;i++){setting_hit h=s_setting_hits[i];
        if(x>=h.x&&x<h.x+h.w&&y>=h.y&&y<h.y+h.h&&(tap||h.id==SA_MIC_GAIN||h.id==SA_OUT_GAIN)){
            s_settings_focus=i;s_settings_content_focus=true;settings_action(h.id,x,tap);return;}}
}
static void vf_draw_navigation(const char *name,const char *avatar){
    const int w=SETTINGS_NAV_W-18;
    ui_rounded_rect(9,9,w,42,8,COL_ELEVATED);
    ui_text_clip(20,21,FS_SMALL,COL_TEXT_MUTED,vf_settings_query[0]?vf_settings_query:TR("Search settings...","Pesquisar configurações..."),w-28);
    ui_rounded_rect(9,58,w,74,9,s_settings_page==VF_PAGE_PROFILE?COL_SELECTED:COL_ELEVATED);
    draw_avatar(43,95,25,avatar,name,COL_BLURPLE);draw_status_dot(62,113,s_my_status,COL_ELEVATED);
    ui_text_bold_clip(78,72,FS_SMALL,COL_TEXT_BRIGHT,name,w-76);
    ui_text_clip(78,99,FS_TINY,COL_TEXT_MUTED,TR("Edit your profile","Editar seu perfil"),w-76);
    vf_nav_count=0;vf_nav_pages[vf_nav_count]=VF_PAGE_PROFILE;vf_nav_y[vf_nav_count]=58;vf_nav_h[vf_nav_count++]=74;
    int logical=146,group=0;
    /* Build a single logical list with group headings and expanded submenus. */
    for(int i=0;i<SETTINGS_PAGE_COUNT;i++){
        int p=s_settings_pages[i];if(p==VF_PAGE_PROFILE||!vf_nav_match(p))continue;
        int g=vf_nav_group(p);if(g!=group){logical+=29;group=g;}
        vf_nav_pages[vf_nav_count]=p;vf_nav_y[vf_nav_count]=logical;vf_nav_h[vf_nav_count++]=38;logical+=40;
        if(!vf_settings_query[0]&&((p==0&&vf_account_expanded)||(p==VF_PAGE_PRIVACY&&vf_privacy_expanded))){
            const int account[]={100,101,102,103,VF_PAGE_BLOCKED},privacy[]={110,111,112,113,114};
            const int *sub=p==0?account:privacy;
            for(int k=0;k<5;k++){vf_nav_pages[vf_nav_count]=sub[k];vf_nav_y[vf_nav_count]=logical;vf_nav_h[vf_nav_count++]=34;logical+=36;}
        }
    }
    vf_nav_max=logical>536?logical-536:0;vf_nav_scroll=vf_clamp(vf_nav_scroll,vf_nav_max);
    vita2d_enable_clipping();vita2d_set_clip_rectangle(0,146,SETTINGS_NAV_W-2,536);
    group=0;
    for(int i=1;i<vf_nav_count;i++){
        int p=vf_nav_pages[i],sub=vf_subpage(p)>=0||p==VF_PAGE_BLOCKED;
        int y=vf_nav_y[i]-vf_nav_scroll,h=vf_nav_h[i];vf_nav_y[i]=y;
        if(!sub){int g=vf_nav_group(p);if(g!=group){ui_text_bold_clip(20,y-24,FS_TINY,COL_TEXT_MUTED,vf_group_name(g),w-22);group=g;}}
        int active=p==vf_nav_selected||(p==0&&s_settings_page==1);
        int parent=p==s_settings_page||(p==0&&s_settings_page==VF_PAGE_BLOCKED);
        int bx=sub?24:9,bw=sub?w-15:w;
        if(active||parent){ui_rounded_rect(bx,y,bw,h,8,COL_SELECTED);if(active)ui_rect(bx,y+7,3,h-14,COL_BLURPLE);}
        unsigned color=p==7?COL_RED:active||parent?COL_TEXT_BRIGHT:COL_TEXT_MUTED;
        if(sub){ui_rect(19,y,1,h+2,COL_DIVIDER);ui_text_clip(38,y+8,FS_TINY,color,vf_page_name(p),w-34);}
        else{
            phosphor_icon icon=p==0||p==8?PI_SHIELD:p==2?PI_MICROPHONE:p==3||p==VF_PAGE_THEMES?PI_PAINT_BRUSH:p==4?PI_TEXT_AA:p==6?PI_TRANSLATE:p==7?PI_SIGN_OUT:p==9?PI_CODE:PI_USER;
            pi_draw(icon,29,y+19,19,color);ui_text_clip(47,y+9,FS_SMALL,color,vf_page_name(p),w-66);
            if(p==0||p==VF_PAGE_PRIVACY)ui_text_clip(w-12,y+9,FS_SMALL,color,(p==0?vf_account_expanded:vf_privacy_expanded)?"-":"+",18);
        }
    }
    vita2d_disable_clipping();
    if(vf_nav_max){int h=390*390/(390+vf_nav_max);if(h<24)h=24;ui_rounded_rect(SETTINGS_NAV_W-6,146+(390-h)*vf_nav_scroll/vf_nav_max,3,h,2,COL_TEXT_MUTED);}
}
static void vf_switch(int id,int x,int y,int w,const char *label,int on){
    if(on>=0)setting_register(id,x,y,w,48);
    ui_rounded_rect(x,y,w,48,8,COL_ELEVATED);
    ui_text_bold_clip(x+12,y+13,FS_SMALL,on<0?COL_TEXT_MUTED:COL_TEXT_BRIGHT,label,w-89);
    unsigned bg=on>0?COL_BLURPLE:RGBA8(111,113,127,255);
    ui_rounded_rect(x+w-64,y+11,50,26,13,bg);
    int k=x+w-(on>0?27:51);vita2d_draw_fill_circle(k,y+24,10,COL_WHITE);
    if(on>0){vita2d_draw_line(k-5,y+24,k-1,y+28,bg);vita2d_draw_line(k-1,y+28,k+5,y+20,bg);}
    else if(on==0){vita2d_draw_line(k-4,y+20,k+4,y+28,bg);vita2d_draw_line(k+4,y+20,k-4,y+28,bg);}
    else ui_rect(k-4,y+23,8,2,bg);
}
static int vf_jump_y=-1;
static void vf_anchor(int id,int y){if(vf_pending_jump==id)vf_jump_y=y+s_set_scroll-76;}
static void vf_section(int x,int *y,int w,const char *title,const char *desc){
    ui_rect(x,*y,w,1,COL_DIVIDER);*y+=15;
    ui_text_bold_clip(x,*y,FS_HEADER,COL_TEXT_BRIGHT,title,w);*y+=31;
    if(desc&&*desc){int h=ui_wrap_height(FS_SMALL,desc,w,FS_SMALL+5);ui_text_wrapped(x,*y,FS_SMALL,COL_TEXT_MUTED,desc,w,FS_SMALL+5);*y+=h+12;}
}
static void vf_btn(int id,int x,int *y,int w,const char *label,unsigned bg){setting_button(id,x,*y,w,44,label,bg,bg==COL_BLURPLE||bg==COL_RED?COL_WHITE:COL_TEXT_BRIGHT);*y+=52;}
static void vf_tog(int id,int x,int *y,int w,const char *label,int on){vf_switch(id,x,*y,w,label,on);*y+=56;}
static void vf_radio(int id,int x,int *y,int w,const char *label,int selected,int enabled){
    if(enabled)setting_register(id,x,*y,w,44);
    ui_rounded_rect(x,*y,w,44,8,COL_ELEVATED);
    vita2d_draw_fill_circle(x+21,*y+22,10,selected?COL_BLURPLE:COL_TEXT_MUTED);
    if(selected)vita2d_draw_fill_circle(x+21,*y+22,4,COL_WHITE);
    ui_text_clip(x+40,*y+11,FS_SMALL,enabled?COL_TEXT_BRIGHT:COL_TEXT_MUTED,label,w-50);*y+=50;
}
static void vf_line(int x,int *y,int w,const char *label){int h=ui_wrap_height(FS_SMALL,label,w,FS_SMALL+5);ui_text_wrapped(x,*y,FS_SMALL,COL_TEXT_MUTED,label,w,FS_SMALL+5);*y+=h+12;}
static unsigned vf_profile_color(void){unsigned rgb=(unsigned)(vf_accent_preview<0?s_me_accent:(unsigned)vf_accent_preview)&0xffffffu;return 0xff000000u|((rgb&255u)<<16)|(rgb&0xff00u)|((rgb>>16)&255u);}
static int vf_ready_value(int i){return vf_remote_valid&&!vf_remote_busy?vf_remote_values[i]:-1;}
static int vf_bit(int val,int bit){return val<0?-1:(val&bit)!=0;}
static int vf_invert(int val){return val<0?-1:!val;}
static const char *vf_permission_text(int n){
    if(n<0)return TR("Unavailable","Indisponível");n&=31;
    if(n&8)return TR("Friends only","Somente amigos");if(n&16)return TR("Nobody","Ninguém");if(n&4)return TR("Everyone","Todos");
    if((n&3)==3)return TR("Friends and shared communities","Amigos e comunidades");if(n&1)return TR("Friends of friends","Amigos de amigos");if(n&2)return TR("Community members","Membros da comunidade");return TR("Default","Padrão");
}
static const int vf_palette[]={0x4339d9,0x5865f2,0x3498db,0x2ecc71,0xf1c40f,0xe67e22,0xe74c3c,0xe84393,0x9b59b6,0x202225,0xffffff,0x000000};
static int vf_new_action(int id){
    if(id==VF_ACT_VOICE_SHARE){if(vf_ready_value(10)>=0)vf_remote_start(10,3,0);return 1;}
    if(id==VF_ACT_DEVICES){settings_select_page(VF_PAGE_DEVICES);return 1;}
    if(id==VF_ACT_AUTHORIZED){settings_select_page(VF_PAGE_AUTHORIZED);return 1;}
    if(id==VF_ACT_LIST_REFRESH){vf_rows_start(s_settings_page==VF_PAGE_DEVICES?1:2,0,NULL);return 1;}
    if(id==VF_ACT_BADGES_REFRESH){vf_rows_start(0,0,NULL);return 1;}
    if(id>=VF_ACT_BADGE_BASE&&id<VF_ACT_BADGE_BASE+64){int i=id-VF_ACT_BADGE_BASE;if(!vf_rows_busy&&i<vf_rows_count[0])vf_rows_start(0,1,&vf_rows[0][i]);return 1;}
    if(id>=VF_ACT_OAUTH_BASE&&id<VF_ACT_OAUTH_BASE+64){int i=id-VF_ACT_OAUTH_BASE;if(!vf_rows_busy&&i<vf_rows_count[2]){if(vf_oauth_armed==i)vf_rows_start(2,1,&vf_rows[2][i]);else{vf_oauth_armed=i;set_toast(TR("Press again to revoke access","Pressione novamente para revogar acesso"));}}return 1;}
    if(id>=VF_ACT_CONN_VIS&&id<VF_ACT_CONN_VIS+32){
        int i=id-VF_ACT_CONN_VIS;if(!vf_extra_busy&&i<vf_conn_count){int current=vf_connections[i].visibility;int next=current==0?2:current==2?6:current==6?1:0;vf_extra_start(1,&vf_connections[i],next);}return 1;
    }
    if(id>=VF_ACT_CONN_REMOVE&&id<VF_ACT_CONN_REMOVE+32){
        int i=id-VF_ACT_CONN_REMOVE;if(!vf_extra_busy&&i<vf_conn_count){if(vf_conn_armed==i)vf_extra_start(2,&vf_connections[i],0);else{vf_conn_armed=i;set_toast(TR("Press again to disconnect","Pressione novamente para desconectar"));}}return 1;
    }
    if(id==VF_ACT_EXTRA_REFRESH){if(s_settings_page==VF_PAGE_CONNECTIONS)vf_extra_start(0,NULL,0);else if(s_settings_page==VF_PAGE_GIFTS)vf_extra_start(3,NULL,0);return 1;}
    if(id==VF_ACT_EXPORT_REFRESH){vf_extra_start(4,NULL,0);return 1;}
    if(id==VF_ACT_EXPORT){if(vf_export_armed)vf_extra_start(5,NULL,0);else{vf_export_armed=1;set_toast(TR("Press again to request your data archive","Pressione novamente para solicitar seus dados"));}return 1;}
    if(id==VF_ACT_TZ_VISIBILITY||id==VF_ACT_TZ_CLEAR){
        if(s_me_loading||!vf_details_ok||!vf_timezone[0])return 1;
        if(id==VF_ACT_TZ_CLEAR){if(vf_profile_text(4,"")==200){vf_timezone[0]=0;vf_tzflags=0;set_toast(TR("Timezone cleared","Fuso removido"));}else set_toast(TR("Server rejected change","Servidor recusou a alteração"));return 1;}
        int next=vf_tzflags==0?2:vf_tzflags==2?6:vf_tzflags==6?1:0;char buf[12];snprintf(buf,sizeof buf,"%d",next);
        if(vf_profile_text(3,buf)==200){vf_tzflags=next;set_toast(TR("Visibility saved","Visibilidade salva"));}else set_toast(TR("Server rejected change","Servidor recusou a alteração"));return 1;
    }
    if(id>=VF_ACT_SENSITIVE_FRIEND&&id<=VF_ACT_SENSITIVE_GUILD){
        int field=7+id-VF_ACT_SENSITIVE_FRIEND,v=vf_ready_value(field);if(v>=0)vf_remote_start(field,0,(v+1)%(field==9?2:3));return 1;
    }
    if(id==VF_ACT_CAM_TEST){if(voice_active()){set_toast(TR("Leave the call before camera test","Saia da chamada antes do teste de câmera"));return 1;}camera_preview_lab();return 1;}
    if(id==VF_ACT_CAM_MIRROR||id==VF_ACT_CAM_DEVICE){if(voice_active()){set_toast(TR("Leave the call before changing camera settings","Saia da chamada antes de mudar a câmera"));return 1;}if(id==VF_ACT_CAM_MIRROR)g_settings.camera_mirror=!g_settings.camera_mirror;else g_settings.camera_device=!g_settings.camera_device;settings_save();return 1;}
    if(id>=VF_ACT_COLOR_BASE&&id<VF_ACT_COLOR_BASE+12){if(!s_me_loading)vf_accent_preview=vf_palette[id-VF_ACT_COLOR_BASE];return 1;}
    if(id==VF_ACT_THEME_DARK||id==VF_ACT_THEME_LIGHT){g_settings.theme=id==VF_ACT_THEME_LIGHT;theme_set(g_settings.theme);settings_save();return 1;}
    if(id>=VF_ACT_BLOCK_BASE&&id<VF_ACT_BLOCK_BASE+64){int i=id-VF_ACT_BLOCK_BASE;if(!vf_block_busy&&i<vf_block_count){if(vf_block_armed==i)vf_block_start(1,vf_blocked[i].id);else{vf_block_armed=i;set_toast(TR("Press again to unblock","Pressione novamente para desbloquear"));}}return 1;}
    if(id==VF_ACT_BLOCKED){settings_select_page(VF_PAGE_BLOCKED);return 1;}
    if(id==VF_ACT_REFRESH_BLOCKED){vf_block_start(0,NULL);return 1;}
    if(id==VF_ACT_REFRESH){vf_refresh_profile();return 1;}
    if(id==VF_ACT_SEARCH){vf_settings_search();return 1;}
    if(id==VF_ACT_TIMEZONE){if(!s_me_loading&&vf_details_ok)vf_tz_begin();else set_toast(TR("Refresh profile first","Atualize o perfil primeiro"));return 1;}
    if(id==VF_ACT_PRONOUN){
        if(s_me_loading||!vf_details_ok){set_toast(TR("Refresh profile first","Atualize o perfil primeiro"));return 1;}
        char v[161];const char *initial=id==VF_ACT_PRONOUN?vf_pronouns:vf_timezone;
        if(ime_get_text(id==VF_ACT_PRONOUN?TR("Pronouns","Pronomes"):TR("IANA timezone (e.g. America/Sao_Paulo)","Fuso IANA (ex. America/Sao_Paulo)"),initial,v,sizeof v)){
            if((id==VF_ACT_PRONOUN&&vf_codepoints(v)>40)||(id==VF_ACT_TIMEZONE&&(!v[0]||strlen(v)>128))){set_toast(TR("Invalid length","Tamanho inválido"));return 1;}
            int rc=vf_profile_text(id==VF_ACT_PRONOUN?0:1,v);
            if(rc==200){if(id==VF_ACT_PRONOUN)snprintf(vf_pronouns,sizeof vf_pronouns,"%s",v);else {if(!vf_timezone[0])vf_tzflags=0;snprintf(vf_timezone,sizeof vf_timezone,"%.128s",v);}set_toast(TR("Profile saved","Perfil salvo"));}
            else set_toast(TR("Server rejected change","Servidor recusou a alteração"));
        }return 1;
    }
    if(id==VF_ACT_REMOVE_AVATAR||id==VF_ACT_REMOVE_BANNER){static int armed=-1;if(armed!=id){armed=id;set_toast(TR("Press again to remove","Pressione novamente para remover"));return 1;}armed=-1;int rc=id==VF_ACT_REMOVE_AVATAR?vf_profile_text(2,""):vf_profile_banner(NULL);if(rc==200){vf_refresh_profile();set_toast(TR("Removed","Removido"));}else set_toast(TR("Removal failed","Falha ao remover"));return 1;}
    if(id==VF_ACT_VOICE_FOCUSED||id==VF_ACT_VOICE_DIRECT||id==VF_ACT_VOICE_CUSTOM){
        if(id==VF_ACT_VOICE_CUSTOM)return 1;
        if(voice_active()||voice_mic_test_active()){set_toast(TR("Stop call or test first","Encerre a chamada ou teste primeiro"));return 1;}
        __atomic_store_n(&g_settings.noise_reduction,id==VF_ACT_VOICE_FOCUSED,__ATOMIC_RELAXED);
#if VD_HAVE_AEC
        __atomic_store_n(&g_settings.echo_cancel,id==VF_ACT_VOICE_FOCUSED,__ATOMIC_RELAXED);
#endif
        settings_save();return 1;
    }
    if(id==VF_ACT_REMOTE_RELOAD){vf_remote_start(-1,0,0);return 1;}
    if(id>=VF_ACT_PROFILE_ALL&&id<=VF_ACT_GROUP_SOURCE){
        if(!vf_remote_valid||vf_remote_busy){set_toast(TR("Wait for server settings","Aguarde configurações do servidor"));return 1;}
        if(id<=VF_ACT_PROFILE_FRIENDS)vf_remote_start(0,0,id-VF_ACT_PROFILE_ALL);
        else if(id<=VF_ACT_FRIEND_GUILD)vf_remote_start(1,1,id==VF_ACT_FRIEND_ALL?4:id==VF_ACT_FRIEND_MUTUAL?1:2);
        else if(id==VF_ACT_DM_MEMBER||id==VF_ACT_DM_BOT)vf_remote_start(id==VF_ACT_DM_MEMBER?2:3,3,0);
        else if(id==VF_ACT_CALL_SILENT)vf_remote_start(4,1,32);
        else{int field=id==VF_ACT_CALL_SOURCE?4:5;int current=vf_remote_values[field]&31;const int modes[]={8,1,2,3,4,16};int i=0;while(i<6&&modes[i]!=current)i++;vf_remote_start(field,field==4?2:0,modes[(i+1)%6]);}
        return 1;
    }
    return 0;
}
static int vf_draw_workspace(int cx,int cw,const char *name,const char *username,const char *uid,const char *avatar){
    int page=s_settings_page;if(page==1||page==7||page==8||page==9||page==10)return 0;
    vf_remote_poll();vf_block_poll();vf_extra_poll();vf_rows_poll();
    s_set_scroll=vf_clamp(s_set_scroll,vf_content_max);int y=76-s_set_scroll,w=cw-10,x=cx;
    vita2d_enable_clipping();vita2d_set_clip_rectangle(cx-4,66,SCREEN_W-8,536);
    if(page==VF_PAGE_PROFILE){
        unsigned accent=vf_profile_color();char tag[112];snprintf(tag,sizeof tag,"%s%s%s",username,vf_discriminator[0]?"#":"",vf_discriminator);
        vf_line(x,&y,w,TR("Global profile • changes sync to your Fluxer account","Perfil global • alterações sincronizadas com a conta Fluxer"));
        int left=(w-16)*54/100,right=w-left-16,rx=x+left+16,top=y;
        ui_text_bold_clip(x,y,FS_HEADER,COL_TEXT_BRIGHT,TR("Personalize profile","Personalização do perfil"),left);y+=34;
        ui_text_bold_clip(rx,top,FS_SMALL,COL_TEXT_MUTED,TR("Profile preview","Prévia do perfil"),right);
        ui_rounded_rect(rx,top+29,right,224,10,accent);ui_rounded_rect(rx+2,top+31,right-4,220,9,COL_ELEVATED);
        draw_profile_banner(rx+2,top+31,right-4,66,uid,vf_accent_preview>=0?"":s_me_banner,accent);
        vita2d_draw_fill_circle(rx+47,top+105,33,COL_ELEVATED);draw_avatar(rx+47,top+105,29,avatar,name,COL_BLURPLE);draw_status_dot(rx+69,top+126,s_my_status,COL_ELEVATED);
        ui_text_bold_clip(rx+12,top+145,FS_HEADER,COL_TEXT_BRIGHT,name,right-24);
        ui_text_clip(rx+12,top+175,FS_SMALL,COL_TEXT_MUTED,tag,right-24);
        ui_text_clip(rx+12,top+201,FS_TINY,COL_TEXT_MUTED,vf_pronouns[0]?vf_pronouns:s_me_bio,right-24);
        ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,TR("Username","Nome de usuário"),left);y+=27;vf_line(x,&y,left,tag);
        ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,TR("Display name","Nome de exibição"),left);y+=26;vf_btn(SA_NAME,x,&y,left,name,COL_ELEVATED);
        ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,TR("Pronouns","Pronomes"),left);y+=26;vf_btn(VF_ACT_PRONOUN,x,&y,left,vf_pronouns[0]?vf_pronouns:TR("Edit pronouns","Editar pronomes"),COL_ELEVATED);
        if(y<top+264)y=top+264;
        vf_section(x,&y,w,TR("Profile local time","Hora local do perfil"),TR("Choose a UTC offset and who may see your local time.","Escolha um fuso UTC e quem pode ver sua hora local."));
        if(vf_timezone[0]){char tzline[190],offset[24];int ti=vf_tz_index(vf_timezone);if(ti>=0){vf_tz_label(ti,offset,sizeof offset);snprintf(tzline,sizeof tzline,"%s • %s",offset,vf_timezone);}else snprintf(tzline,sizeof tzline,"%s",vf_timezone);vf_line(x,&y,w,tzline);}
        vf_btn(VF_ACT_TIMEZONE,x,&y,w,TR("Edit timezone","Editar fuso horário"),COL_ELEVATED);
        if(vf_timezone[0]){vf_btn(VF_ACT_TZ_VISIBILITY,x,&y,w,vf_tzflags==0?TR("Time: hidden","Hora: oculta"):vf_tzflags==2?TR("Time: friends","Hora: amigos"):vf_tzflags==6?TR("Time: friends and communities","Hora: amigos e comunidades"):vf_tzflags==1?TR("Time: everyone","Hora: todos"):TR("Time: custom visibility","Hora: visibilidade personalizada"),COL_ELEVATED);vf_btn(VF_ACT_TZ_CLEAR,x,&y,w,TR("Clear timezone","Remover fuso"),COL_ELEVATED);}
        vf_section(x,&y,w,TR("Avatar and banner","Avatar e banner"),TR("Banners require Plutonium. Server checks entitlements.","Banners exigem Plutonium. O servidor verifica a assinatura."));
        int half=(w-10)/2;setting_button(SA_AVATAR,x,y,half,44,TR("Change avatar","Alterar avatar"),COL_BLURPLE,COL_WHITE);setting_button(VF_ACT_REMOVE_AVATAR,x+half+10,y,w-half-10,44,TR("Remove avatar","Remover avatar"),COL_ELEVATED,COL_TEXT_BRIGHT);y+=52;
        setting_button(VF_SA_BANNER,x,y,half,44,TR("Change banner","Alterar banner"),COL_ELEVATED,COL_TEXT_BRIGHT);setting_button(VF_ACT_REMOVE_BANNER,x+half+10,y,w-half-10,44,TR("Remove banner","Remover banner"),COL_ELEVATED,COL_TEXT_BRIGHT);y+=60;
        vf_section(x,&y,w,TR("Accent color","Cor de destaque"),TR("Preview updates before saving.","A prévia muda antes de salvar."));
        char hex[16];snprintf(hex,sizeof hex,"#%06X",(unsigned)(vf_accent_preview<0?s_me_accent:(unsigned)vf_accent_preview)&0xffffffu);
        int ww=(w-18)/3;setting_button(VF_SA_ACCENT_HEX,x,y,ww,44,hex,COL_ELEVATED,COL_TEXT_BRIGHT);setting_button(VF_SA_ACCENT_PALETTE,x+ww+9,y,ww,44,TR("Palette","Paleta"),COL_ELEVATED,COL_TEXT_BRIGHT);setting_button(VF_SA_ACCENT_SAVE,x+2*(ww+9),y,w-2*(ww+9),44,TR("Save color","Salvar cor"),vf_accent_preview>=0?COL_BLURPLE:COL_ELEVATED,COL_TEXT_BRIGHT);y+=54;
        int cell=(w-50)/6;for(int i=0;i<12;i++){int bx=x+(i%6)*(cell+10),by=y+(i/6)*49;unsigned rgb=(unsigned)vf_palette[i],color=RGBA8((rgb>>16)&255,(rgb>>8)&255,rgb&255,255);setting_register(VF_ACT_COLOR_BASE+i,bx,by,cell,40);ui_rounded_rect(bx,by,cell,40,8,COL_ELEVATED);ui_rounded_rect(bx+4,by+4,cell-8,32,6,color);if((int)rgb==(vf_accent_preview<0?(int)s_me_accent:vf_accent_preview))ui_text_bold_clip(bx+8,by+9,FS_TINY,COL_WHITE,"*",cell-16);}y+=104;
        ui_rounded_rect(x,y,w,78,10,accent);ui_rounded_rect(x+3,y+3,w-6,72,8,COL_ELEVATED);ui_rect(x+3,y+3,8,72,accent);draw_avatar(x+45,y+39,27,avatar,name,COL_BLURPLE);ui_text_bold_clip(x+84,y+23,FS_SMALL,COL_TEXT_BRIGHT,name,w-100);y+=92;
        vf_section(x,&y,w,TR("About me","Sobre mim"),NULL);
        const char *bio=s_me_loading?TR("Loading profile...","Carregando perfil..."):s_me_bio[0]?s_me_bio:TR("No bio yet","Sem biografia");
        int bh=ui_richtext_height(FS_SMALL,bio,w-28,FS_SMALL+5)+44;if(bh<95)bh=95;
        ui_rounded_rect(x,y,w,bh,10,COL_ELEVATED);ui_richtext_draw(x+14,y+12,FS_SMALL,COL_TEXT,bio,w-28,FS_SMALL+5);
        char count[40];snprintf(count,sizeof count,"%u / 320",vf_codepoints(s_me_bio));ui_text_clip(x+w-105,y+bh-25,FS_TINY,COL_TEXT_MUTED,count,94);y+=bh+10;
        vf_btn(SA_BIO,x,&y,w,TR("Edit biography","Editar biografia"),COL_BLURPLE);
        vf_section(x,&y,w,TR("Presence","Status"),NULL);
        const char *labels[]={TR("Online","Online"),TR("Idle","Ausente"),TR("Do not disturb","Ocupado"),TR("Invisible","Invisível")};const int status[]={1,2,3,0};
        for(int i=0;i<4;i++){int bx=x+(i%2)*(half+10),by=y+(i/2)*50;setting_register(SA_STATUS+i,bx,by,half,42);ui_rounded_rect(bx,by,half,42,8,s_my_status==status[i]?COL_BLURPLE:COL_ELEVATED);draw_status_dot(bx+17,by+21,status[i],COL_ELEVATED);ui_text_clip(bx+34,by+10,FS_SMALL,COL_TEXT_BRIGHT,labels[i],half-42);}y+=104;
        vf_btn(SA_CUSTOM,x,&y,w,s_me_custom[0]?s_me_custom:TR("Custom status","Status personalizado"),COL_ELEVATED);
        vf_btn(VF_ACT_REFRESH,x,&y,w,TR("Refresh profile","Atualizar perfil"),COL_ELEVATED);
        vf_section(x,&y,w,TR("Badges","Selos"),TR("Choose which owned badges appear on your profile.","Escolha quais selos aparecem no seu perfil."));
        vf_btn(VF_ACT_BADGES_REFRESH,x,&y,w,vf_rows_busy?TR("Loading...","Carregando..."):TR("Refresh badges","Atualizar selos"),COL_ELEVATED);
        if(vf_rows_count[0]<0)vf_line(x,&y,w,TR("Badges unavailable","Selos indisponíveis"));
        else if(!vf_rows_count[0])vf_line(x,&y,w,TR("No badges yet","Você ainda não tem selos"));
        else for(int i=0;i<vf_rows_count[0]&&s_setting_n<94;i++)vf_tog(VF_ACT_BADGE_BASE+i,x,&y,w,vf_rows[0][i].name,vf_rows_busy?-1:!vf_rows[0][i].marked);
    }else if(page==0){
        vf_anchor(100,y);vf_section(x,&y,w,TR("Login details","Detalhes de login"),NULL);
        ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,TR("Email address","Endereço de e-mail"),w);y+=28;
        vf_line(x,&y,w,s_me_loading?TR("Loading...","Carregando..."):vf_details_ok&&vf_masked_mail[0]?vf_masked_mail:TR("Not available","Indisponível"));
        vf_line(x,&y,w,TR("Change email, username and account password in the official client (secure verification).","Altere e-mail, nome de usuário e senha no cliente oficial (verificação segura)."));
        vf_anchor(101,y);vf_section(x,&y,w,TR("Security","Segurança"),NULL);
        vf_line(x,&y,w,vf_mfa<0?TR("Two-factor status unavailable","Estado do 2FA indisponível"):vf_mfa?TR("Two-factor authentication enabled","Autenticação de dois fatores ativa"):TR("Two-factor authentication disabled","Autenticação de dois fatores desativada"));
        vf_line(x,&y,w,TR("Manage authenticators, recovery codes, passkeys and other sessions in Fluxer.","Gerencie autenticadores, códigos de recuperação, chaves de acesso e outras sessões no Fluxer."));
        vf_btn(SA_LOCK,x,&y,w,TR("Local unlock password","Senha de desbloqueio local"),COL_ELEVATED);
        vf_anchor(102,y);vf_section(x,&y,w,TR("Sessions","Sessões"),NULL);
        vf_btn(SA_SWITCH,x,&y,w,TR("Switch saved account","Trocar conta salva"),COL_ELEVATED);
        vf_btn(VF_ACT_DEVICES,x,&y,w,TR("Connected devices","Dispositivos conectados"),COL_ELEVATED);
        vf_btn(VF_ACT_AUTHORIZED,x,&y,w,TR("Authorized applications","Aplicativos autorizados"),COL_ELEVATED);
        vf_btn(VF_ACT_BLOCKED,x,&y,w,TR("Blocked users","Usuários bloqueados"),COL_ELEVATED);
        vf_anchor(103,y);vf_section(x,&y,w,TR("Danger zone","Zona de perigo"),TR("Account deletion and deactivation require the official secure flow. Local logout is available below.","Excluir ou desativar a conta exige o fluxo seguro oficial. Sair localmente está disponível abaixo."));
        vf_btn(SA_LOGOUT,x,&y,w,TR("Log out","Sair da conta"),COL_RED);
        vf_btn(VF_ACT_REFRESH,x,&y,w,TR("Refresh account","Atualizar conta"),COL_ELEVATED);
    }else if(page==VF_PAGE_DEVICES||page==VF_PAGE_AUTHORIZED){
        int kind=page==VF_PAGE_DEVICES?1:2;
        vf_section(x,&y,w,kind==1?TR("Active sessions","Sessões ativas"):TR("Authorized applications","Aplicativos autorizados"),
            kind==1?TR("Review sessions. Terminate other sessions using secure verification in the official client.","Consulte sessões. Encerre outras sessões com verificação segura no cliente oficial."):TR("Review permissions and revoke access to applications.","Confira permissões e revogue o acesso de aplicativos."));
        vf_btn(VF_ACT_LIST_REFRESH,x,&y,w,vf_rows_busy?TR("Loading...","Carregando..."):TR("Refresh","Atualizar"),COL_ELEVATED);
        if(vf_rows_count[kind]<0)vf_line(x,&y,w,TR("List unavailable","Lista indisponível"));
        else if(!vf_rows_count[kind])vf_line(x,&y,w,TR("Nothing to show","Nada para exibir"));
        else for(int i=0;i<vf_rows_count[kind];i++){vf_account_row *r=&vf_rows[kind][i];ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,r->name,w);y+=26;
            if(kind==1&&r->marked)vf_line(x,&y,w,TR("Current session","Sessão atual"));
            if(r->detail[0])vf_line(x,&y,w,r->detail);
            if(kind==2)vf_btn(VF_ACT_OAUTH_BASE+i,x,&y,w,vf_oauth_armed==i?TR("Confirm revoke","Confirmar revogação"):TR("Revoke access","Revogar acesso"),COL_ELEVATED);
            y+=8;
        }
    }else if(page==VF_PAGE_CONNECTIONS){
        vf_section(x,&y,w,TR("Linked accounts","Contas vinculadas"),TR("Manage existing connections and profile visibility. New OAuth/domain verification uses the official client.","Gerencie conexões existentes e visibilidade. Novos vínculos OAuth e verificação de domínio usam o cliente oficial."));
        vf_btn(VF_ACT_EXTRA_REFRESH,x,&y,w,vf_extra_busy?TR("Loading...","Carregando..."):TR("Refresh connections","Atualizar conexões"),COL_ELEVATED);
        if(vf_conn_count<0)vf_line(x,&y,w,TR("Connections unavailable","Conexões indisponíveis"));else if(!vf_conn_count)vf_line(x,&y,w,TR("No linked accounts","Nenhuma conta vinculada"));
        else for(int i=0;i<vf_conn_count;i++){
            vf_connection_row *r=&vf_connections[i];ui_text_bold_clip(x,y,FS_SMALL,COL_TEXT_BRIGHT,r->name,w);y+=27;
            vf_line(x,&y,w,r->verified?TR("Verified connection","Conexão verificada"):TR("Unverified connection","Conexão não verificada"));
            int hw=(w-10)/2;const char *vis=r->visibility==0?TR("Hidden","Oculta"):r->visibility==2?TR("Friends","Amigos"):r->visibility==6?TR("Friends & communities","Amigos e comunidades"):r->visibility==1?TR("Everyone","Todos"):TR("Custom visibility","Visibilidade personalizada");
            setting_button(VF_ACT_CONN_VIS+i,x,y,hw,44,vis,COL_ELEVATED,COL_TEXT_BRIGHT);setting_button(VF_ACT_CONN_REMOVE+i,x+hw+10,y,w-hw-10,44,vf_conn_armed==i?TR("Confirm disconnect","Confirmar remoção"):TR("Disconnect","Desconectar"),COL_ELEVATED,COL_TEXT_BRIGHT);y+=64;
        }
    }else if(page==VF_PAGE_PREMIUM){
        vf_section(x,&y,w,"Fluxer Plutonium",TR("Subscription status from your Fluxer account.","Estado da assinatura da sua conta Fluxer."));
        vf_line(x,&y,w,vf_premium<0?TR("Subscription status unavailable","Estado da assinatura indisponível"):vf_premium==0?TR("No active subscription","Sem assinatura ativa"):vf_premium==1?TR("Premium subscription active","Assinatura premium ativa"):TR("Premium account active","Conta premium ativa"));
        vf_btn(VF_ACT_REFRESH,x,&y,w,TR("Refresh account","Atualizar conta"),COL_ELEVATED);
        vf_line(x,&y,w,TR("Purchases and billing are handled in the official client. No payment is collected by VitaFluxer.","Compras e cobrança são feitas no cliente oficial. O VitaFluxer não recebe pagamentos."));
    }else if(page==VF_PAGE_GIFTS){
        vf_section(x,&y,w,TR("Gift inventory","Inventário de presentes"),TR("Gift codes are not displayed or stored on the Vita.","Códigos de presente não são exibidos nem armazenados no Vita."));
        vf_btn(VF_ACT_EXTRA_REFRESH,x,&y,w,vf_extra_busy?TR("Loading...","Carregando..."):TR("Refresh gift inventory","Atualizar inventário"),COL_ELEVATED);
        if(vf_gifts.available){char counts[96];snprintf(counts,sizeof counts,TR("Total: %d | Unredeemed: %d","Total: %d | Não resgatados: %d"),vf_gifts.total,vf_gifts.unredeemed);vf_line(x,&y,w,counts);}
        else vf_line(x,&y,w,TR("Inventory unavailable on this instance","Inventário indisponível nesta instância"));
        vf_line(x,&y,w,TR("Use Fluxer to buy, share or redeem gifts.","Use o Fluxer para comprar, compartilhar ou resgatar presentes."));
    }else if(page==VF_PAGE_BLOCKED){
        vf_btn(VF_ACT_REFRESH_BLOCKED,x,&y,w,TR("Refresh list","Atualizar lista"),COL_ELEVATED);
        if(vf_block_busy)vf_line(x,&y,w,TR("Loading blocked users...","Carregando usuários bloqueados..."));
        else if(vf_block_count<0)vf_line(x,&y,w,TR("Could not load list","Não foi possível carregar a lista"));
        else if(!vf_block_count)vf_line(x,&y,w,TR("No blocked users in the returned list","Nenhum usuário bloqueado na lista retornada"));
        else for(int i=0;i<vf_block_count;i++){
            ui_rounded_rect(x,y,w,64,8,COL_ELEVATED);ui_text_bold_clip(x+12,y+8,FS_SMALL,COL_TEXT_BRIGHT,vf_blocked[i].name,w-185);ui_text_clip(x+12,y+35,FS_TINY,COL_TEXT_MUTED,vf_blocked[i].username,w-185);
            setting_button(VF_ACT_BLOCK_BASE+i,x+w-155,y+10,145,44,vf_block_armed==i?TR("Confirm","Confirmar"):TR("Unblock","Desbloquear"),COL_SIDEBAR,COL_TEXT_BRIGHT);y+=72;
        }
        vf_line(x,&y,w,TR("Up to 64 blocked users from 512 returned relationships.","Até 64 bloqueados entre 512 relações retornadas."));
    }else if(page==VF_PAGE_PRIVACY){
        vf_btn(VF_ACT_REMOTE_RELOAD,x,&y,w,vf_remote_busy?TR("Synchronizing...","Sincronizando..."):TR("Refresh server settings","Atualizar configurações do servidor"),COL_ELEVATED);
        if(!vf_remote_valid&&!vf_remote_busy)vf_line(x,&y,w,TR("Unavailable. No settings are assumed.","Indisponível. Nenhuma preferência é presumida."));
        int p=vf_ready_value(0),f=vf_ready_value(1);
        vf_anchor(110,y);vf_section(x,&y,w,TR("Profile privacy","Privacidade do perfil"),TR("Who can view your full profile?","Quem pode ver seu perfil completo?"));
        vf_radio(VF_ACT_PROFILE_ALL,x,&y,w,TR("Friends and all shared communities","Amigos e todas as comunidades"),p==0,p>=0);
        vf_radio(VF_ACT_PROFILE_SMALL,x,&y,w,TR("Friends and small communities","Amigos e comunidades pequenas"),p==1,p>=0);
        vf_radio(VF_ACT_PROFILE_FRIENDS,x,&y,w,TR("Friends only","Apenas amigos"),p==2,p>=0);
        vf_anchor(111,y);vf_section(x,&y,w,TR("Friends and direct messages","Amigos e mensagens diretas"),TR("Friend request permissions","Permissões de pedidos de amizade"));
        vf_tog(VF_ACT_FRIEND_ALL,x,&y,w,TR("Everyone","Todos"),vf_bit(f,4));
        vf_tog(VF_ACT_FRIEND_MUTUAL,x,&y,w,TR("Friends of friends","Amigos de amigos"),vf_bit(f,1));
        vf_tog(VF_ACT_FRIEND_GUILD,x,&y,w,TR("Community members","Membros da comunidade"),vf_bit(f,2));
        vf_line(x,&y,w,TR("Defaults for newly joined communities; existing community settings are unchanged.","Padrões para novas comunidades; as comunidades atuais não são alteradas."));
        vf_tog(VF_ACT_DM_MEMBER,x,&y,w,TR("Allow DMs from community members","Permitir DMs de membros da comunidade"),vf_invert(vf_ready_value(2)));
        vf_tog(VF_ACT_DM_BOT,x,&y,w,TR("Allow DMs from community bots","Permitir DMs de bots da comunidade"),vf_invert(vf_ready_value(3)));
        vf_anchor(112,y);vf_section(x,&y,w,TR("Communication","Comunicação"),TR("Who can call you? Tap to choose the next permission.","Quem pode ligar? Toque para alternar a permissão."));
        int calls=vf_ready_value(4),groups=vf_ready_value(5);
        if(calls>=0)vf_btn(VF_ACT_CALL_SOURCE,x,&y,w,vf_permission_text(calls),COL_ELEVATED);else vf_line(x,&y,w,TR("Unavailable","Indisponível"));
        vf_tog(VF_ACT_CALL_SILENT,x,&y,w,TR("Receive calls silently","Receber chamadas silenciosamente"),vf_bit(calls,32));
        vf_line(x,&y,w,TR("Who can add you to a group without asking?","Quem pode adicionar você a um grupo sem pedir?"));
        if(groups>=0)vf_btn(VF_ACT_GROUP_SOURCE,x,&y,w,vf_permission_text(groups),COL_ELEVATED);else vf_line(x,&y,w,TR("Unavailable","Indisponível"));
        vf_section(x,&y,w,TR("Activity sharing","Compartilhamento de atividade"),TR("Updates voice activity sharing with all friends; Fluxer enforces a 24-hour cooldown.","Atualiza o compartilhamento de atividade de voz com todos os amigos; o Fluxer limita a alteração a cada 24 horas."));
        vf_tog(VF_ACT_VOICE_SHARE,x,&y,w,TR("Share voice activity with friends","Compartilhar atividade de voz com amigos"),vf_ready_value(10));
        vf_anchor(113,y);vf_section(x,&y,w,TR("Sensitive content","Conteúdo sensível"),TR("These account settings sync to Fluxer. This Vita build does not apply the sensitive-media classifier or blur locally.","Estas preferências são sincronizadas com o Fluxer. Esta versão do Vita não aplica o classificador nem o desfoque local de mídia sensível."));
        const char *filters[]={TR("Show","Mostrar"),TR("Blur","Desfocar"),TR("Block","Bloquear")};
        const char *labels[]={TR("Friend DMs","DMs de amigos"),TR("Other DMs","DMs de outras pessoas"),TR("Community messages","Mensagens de comunidades")};
        for(int i=0;i<3;i++){int v=vf_ready_value(7+i);char text[128];snprintf(text,sizeof text,"%s: %s",labels[i],v>=0&&v<3?filters[v]:TR("Unavailable","Indisponível"));if(v>=0)vf_btn(VF_ACT_SENSITIVE_FRIEND+i,x,&y,w,text,COL_ELEVATED);else vf_line(x,&y,w,text);}
        vf_anchor(114,y);vf_section(x,&y,w,TR("Data export","Exportação de dados"),TR("Request a server archive and check its status. Download it using the official client; the Vita does not store archive URLs.","Solicite um arquivo de dados ao servidor e consulte seu estado. Baixe pelo cliente oficial; o Vita não armazena URLs do arquivo."));
        if(vf_export.available)vf_line(x,&y,w,vf_export.status);
        vf_btn(VF_ACT_EXPORT_REFRESH,x,&y,w,TR("Check export status","Consultar estado da exportação"),COL_ELEVATED);
        vf_btn(VF_ACT_EXPORT,x,&y,w,vf_export_armed?TR("Confirm export request","Confirmar solicitação"):TR("Request data export","Solicitar exportação de dados"),COL_BLURPLE);
        vf_section(x,&y,w,TR("Additional privacy","Privacidade adicional"),TR("Data deletion requires the official client.","Exclusão de dados exige o cliente oficial."));
    }else if(page==2){
        vf_section(x,&y,w,TR("Audio • input and output","Áudio • entrada e saída"),NULL);
        vf_btn(SA_MIC_SOURCE,x,&y,w,g_settings.mic_source==2?TR("Microphone: wired headset","Microfone: fone com fio"):g_settings.mic_source==1?TR("Microphone: built-in","Microfone: interno do Vita"):TR("Microphone: automatic","Microfone: automático"),COL_ELEVATED);
        vf_section(x,&y,w,TR("Volume","Volume"),NULL);
        setting_slider(SA_MIC_GAIN,x+10,y,w-20,TR("Input volume","Volume de entrada"),g_settings.mic_gain);y+=90;
        setting_slider(SA_OUT_GAIN,x+10,y,w-20,TR("Output volume","Volume de saída"),g_settings.output_gain);y+=90;
        vf_section(x,&y,w,TR("Voice processing","Processamento de voz"),TR("Echo cancellation remains experimental.","Cancelamento de eco permanece experimental."));
        int focused=g_settings.noise_reduction&&g_settings.echo_cancel,direct=!g_settings.noise_reduction&&!g_settings.echo_cancel;
        vf_radio(VF_ACT_VOICE_FOCUSED,x,&y,w,TR("Focused voice","Voz focada"),focused,1);
        vf_radio(VF_ACT_VOICE_DIRECT,x,&y,w,TR("Direct input","Entrada direta"),direct,1);
        vf_line(x,&y,w,TR("Customize the individual controls below.","Personalize os controles individuais abaixo."));
        vf_tog(SA_NOISE,x,&y,w,TR("Noise reduction","Supressão de ruído"),g_settings.noise_reduction);
#if VD_HAVE_AEC
        vf_tog(SA_ECHO,x,&y,w,TR("Echo cancellation (experimental)","Cancelamento de eco (experimental)"),g_settings.echo_cancel);
#else
        vf_tog(SA_ECHO,x,&y,w,TR("Echo cancellation unavailable","Cancelamento de eco indisponível"),-1);
#endif
        vf_tog(SA_PTT,x,&y,w,TR("Push to talk (SELECT)","Apertar para falar (SELECT)"),g_settings.push_to_talk);
        char sens[80];snprintf(sens,sizeof sens,TR("Speech detection: %d%%","Sensibilidade de voz: %d%%"),g_settings.mic_sensitivity);vf_btn(SA_SENS,x,&y,w,sens,COL_ELEVATED);
        vf_section(x,&y,w,TR("Microphone test","Teste de microfone"),TR("Use headphones for the loopback test.","Use fones para o teste de retorno."));
        int peak=vf_clamp(voice_mic_test_level(),100);
        for(int i=0;i<20;i++){int bw=(w-40)/20,hh=10+i*2;ui_rect(x+i*(bw+2),y+52-hh,bw-1,hh,i*5<peak?COL_GREEN:COL_ELEVATED);}y+=62;
        vf_btn(SA_MIC_TEST,x,&y,w,voice_mic_test_active()?TR("Stop test","Parar teste"):TR("Start microphone test","Iniciar teste do microfone"),COL_BLURPLE);
        vf_btn(SA_AUDIO_TEST,x,&y,w,TR("Test headphones","Testar fones"),COL_ELEVATED);
        vf_section(x,&y,w,TR("Video","Vídeo"),TR("Camera test is local, not transmitted or saved.","O teste da câmera é local, não transmite nem salva imagens."));
        vf_btn(VF_ACT_CAM_DEVICE,x,&y,w,g_settings.camera_device?TR("Camera: rear","Câmera: traseira"):TR("Camera: front","Câmera: frontal"),COL_ELEVATED);
        vf_tog(VF_ACT_CAM_MIRROR,x,&y,w,TR("Mirror front camera preview","Espelhar prévia da câmera frontal"),g_settings.camera_mirror);
        vf_btn(VF_ACT_CAM_TEST,x,&y,w,TR("Start camera test","Iniciar teste da câmera"),COL_BLURPLE);
        vf_line(x,&y,w,TR("Camera transmit: 320x240 / 15 FPS. H.264 viewing target: 360p / 30 FPS. Higher resolutions and screen capture are not supported in this build.","Câmera: 320x240 / 15 FPS. Recepção H.264: alvo 360p / 30 FPS. Resoluções maiores e captura de tela não são suportadas nesta versão."));
    }else if(page==VF_PAGE_THEMES){
        vf_section(x,&y,w,TR("Theme","Tema"),TR("Local to this PS Vita.","Local neste PS Vita."));
        vf_radio(VF_ACT_THEME_DARK,x,&y,w,TR("Dark","Escuro"),!g_settings.theme,1);
        vf_radio(VF_ACT_THEME_LIGHT,x,&y,w,TR("Light","Claro"),g_settings.theme,1);
        vf_line(x,&y,w,g_settings.theme?TR("Current: light","Atual: claro"):TR("Current: dark","Atual: escuro"));
        vf_btn(SA_PREF+1,x,&y,w,TR("Change interface accent","Alterar cor da interface"),COL_ELEVATED);
        ui_rounded_rect(x,y,w,44,9,COL_BLURPLE);y+=56;
    }else if(page==3||page==4||page==VF_PAGE_CHAT){
        vf_section(x,&y,w,TR("Messages and readability","Mensagens e leitura"),NULL);
        const char *sizes[]={TR("Small","Pequena"),TR("Medium","Média"),TR("Large","Grande")};
        char v[100];snprintf(v,sizeof v,TR("Font size: %s","Tamanho da fonte: %s"),sizes[vf_clamp(g_settings.font_size,2)]);vf_btn(SA_PREF+2,x,&y,w,v,COL_ELEVATED);
        vf_tog(SA_PREF+3,x,&y,w,TR("Compact messages","Mensagens densas"),g_settings.density);
        vf_tog(SA_PREF+5,x,&y,w,TR("Open last channel at startup","Abrir último canal ao iniciar"),g_settings.open_last);
        vf_line(x,&y,w,TR("Three font presets; arbitrary PC zoom is not supported.","Três tamanhos de fonte; zoom livre do PC não está disponível."));
    }else if(page==VF_PAGE_NOTIF){
        vf_section(x,&y,w,TR("Message notifications","Notificações de mensagens"),TR("This preference applies to this Vita. Calls are configured in Privacy.","Esta preferência vale neste Vita. Configure chamadas em Privacidade."));
        vf_tog(SA_PREF+8,x,&y,w,TR("Mute message sounds","Silenciar sons de mensagens"),g_settings.mute_message_sounds);
    }else if(page==6){
        vf_section(x,&y,w,TR("Language and time","Idioma e horário"),NULL);
        vf_btn(SA_PREF+7,x,&y,w,vd_lang_name(g_settings.language),COL_ELEVATED);
        vf_tog(SA_PREF+4,x,&y,w,TR("24-hour clock","Relógio de 24 horas"),g_settings.clock_24h);
    }else if(page==5){
        vf_section(x,&y,w,TR("System and performance","Sistema e desempenho"),NULL);
        vf_tog(SA_PREF+6,x,&y,w,TR("Battery saver","Economia de bateria"),g_settings.low_battery);
        vf_tog(SA_PREF+9,x,&y,w,TR("Performance monitor","Monitor de desempenho"),g_settings.perf_overlay);
    }
    vita2d_disable_clipping();
    if(vf_refocus_after_scroll){vf_refocus_after_scroll=0;vf_focus_visible();}
    int content=y+s_set_scroll+12;vf_content_max=content>536?content-536:0;
    if(vf_pending_jump&&vf_jump_y>=0){s_set_scroll=vf_clamp(vf_jump_y,vf_content_max);vf_pending_jump=0;vf_jump_y=-1;}
    s_set_scroll=vf_clamp(s_set_scroll,vf_content_max);
    if(vf_content_max){int h=470*470/(470+vf_content_max);if(h<26)h=26;ui_rounded_rect(SCREEN_W-7,66+(470-h)*s_set_scroll/vf_content_max,4,h,2,COL_TEXT_MUTED);}
    return 1;
}
