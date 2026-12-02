# Native, scrollable settings workspace. Applied after the inherited UI patches.
from pathlib import Path
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
def one(old,new):
    global s
    if s.count(old)!=1: raise SystemExit("settings layout anchor mismatch: "+old[:120])
    s=s.replace(old,new,1)
one("static char     s_me_bio[256];", """static char     s_me_bio[1281];
static char vf_pronouns[161],vf_timezone[129],vf_masked_mail[192],vf_discriminator[8];
static int vf_mfa=-1,vf_premium=-1,vf_tzflags=-1,vf_details_ok;
extern int vf_profile_details(char *,size_t,char *,size_t,char *,size_t,char *,size_t,int *,int *,int *);
extern int vf_profile_text(int,const char *);
static unsigned vf_codepoints(const char *s){unsigned n=0;for(;*s;s++)if(((unsigned char)*s&0xc0)!=0x80)n++;return n;}""")
a=s.index('static int me_prof_worker(')
b=s.index('static void open_settings(',a)
worker=s[a:b]
if 'char bio[256]' not in worker: raise SystemExit('profile worker missing bio: '+worker[:500])
s=s[:a]+worker.replace('char bio[256]','char bio[1281]',1)+s[b:]
one('    s_me_loading = false;\n    return sceKernelExitDeleteThread(0);', '''    vf_details_ok=vf_profile_details(vf_pronouns,sizeof vf_pronouns,vf_timezone,sizeof vf_timezone,vf_masked_mail,sizeof vf_masked_mail,vf_discriminator,sizeof vf_discriminator,&vf_mfa,&vf_premium,&vf_tzflags)==200;
    s_me_loading = false;
    return sceKernelExitDeleteThread(0);''')
one('char buf[256];\n    if (ime_get_text(TR("Bio","Biografia"), s_me_bio, buf, sizeof(buf))) {','''char buf[1281];
    if (ime_get_text(TR("Bio","Biografia"), s_me_bio, buf, sizeof(buf))) {
        if(vf_codepoints(buf)>320){set_toast(TR("Bio exceeds 320 characters","Biografia excede 320 caracteres"));return;}''')
one('        console_dbgf("[ui] set bio -> %d", code);','''        set_toast(code>=200&&code<300?TR("Bio saved","Biografia salva"):TR("Could not save bio","Não foi possível salvar a biografia"));
        console_dbgf("[ui] set bio -> %d", code);''')
one('static const int s_settings_pages[]={0,2,3,4,5,6,8,9,10,7};','static const int s_settings_pages[]={11,0,12,17,8,18,19,3,15,13,14,2,4,6,5,9,10,7};')
one('static setting_hit s_setting_hits[24];','static setting_hit s_setting_hits[96];')
one('if(s_setting_n>=24)return;','if(s_setting_n>=96)return;')
one('static int settings_nav_index(void){for(int i=0;i<SETTINGS_PAGE_COUNT;i++)if(s_settings_pages[i]==s_settings_page)return i;return 0;}','''static int vf_nav_scroll,vf_nav_max,vf_content_max,vf_nav_count,vf_nav_selected,vf_pending_jump;
static int vf_nav_pages[48],vf_nav_y[48],vf_nav_h[48];
static char vf_settings_query[96];
static void vf_page_changed(int page);
static void vf_settings_input(unsigned pressed,unsigned held,int ly);
static void vf_settings_touch(int x,int y,int dy,bool tap);
static int vf_new_action(int id);
static int settings_nav_index(void){for(int i=0;i<vf_nav_count;i++)if(vf_nav_pages[i]==vf_nav_selected)return i;return 0;}''')
one('s_settings_page=page;s_settings_focus=0;s_settings_content_focus=false;s_setting_n=0;','s_settings_page=page;s_settings_focus=0;s_settings_content_focus=false;s_setting_n=0;s_set_scroll=0;vf_content_max=0;vf_page_changed(page);')
one('    s_set_scroll=0;\n    if(s_me_loading)return;', '    s_set_scroll=0;vf_nav_scroll=0;vf_settings_query[0]=0;vf_accent_preview=-1;\n    if(s_me_loading)return;')
a=s.index('    if(s_settings_open&&!s_accounts_open){')
b=s.index('    if(s_friends_open){',a)
s=s[:a]+'''    if(s_settings_open&&!s_accounts_open){vf_settings_input(pressed,held,ly);return;}
'''+s[b:]
a=s.index('    // Settings draw and input share the same rectangles.')
b=s.index('    // Action menu is modal:',a)
s=s[:a]+'''    // Settings use separately clipped navigation and content hit regions.
    if(s_settings_open){vf_settings_touch(x,y,dy,tap);return;}

'''+s[b:]
one('static void settings_action(int id,int x,int tap){\n', 'static void settings_action(int id,int x,int tap){\n    if(vf_new_action(id))return;\n')
a=s.index('static void draw_settings(void){')
s=s[:a]+Path("src/settings_workspace.inc").read_text()+"\n"+s[a:]
a=s.index('    ui_text_bold_clip(18,18,FS_HEADER,COL_TEXT_BRIGHT,TR("Settings","Configurações")',s.index('static void draw_settings(void){'))
b=s.index('    if(s_settings_page==0){',a)
s=s[:a]+'''    vf_draw_navigation(name,u);
    const int cx=SETTINGS_NAV_W+18,cw=SCREEN_W-cx-18;
    ui_text_bold_clip(cx,17,FS_TITLE,COL_TEXT_BRIGHT,vf_page_name(s_settings_page),cw-64);
    ui_rounded_rect(908,9,42,42,10,COL_ELEVATED);pi_draw(PI_X,929,30,24,COL_TEXT_BRIGHT);
    ui_rect(cx,62,cw,1,COL_DIVIDER);
    if(vf_draw_workspace(cx,cw,name,username,uid,u))return;
'''+s[b:]
# Remove old fixed account and voice layouts. The other legacy pages retain
# all working vault, diagnostic, update and confirmation actions.
a=s.index('    if(s_settings_page==0){',s.index('static void draw_settings(void){'))
b=s.index('    if(s_settings_page==1){',a)
s=s[:a]+s[b:]
a=s.index('    if(s_settings_page==2){',s.index('static void draw_settings(void){'))
b=s.index('    if(s_settings_page==8){',a)
s=s[:a]+s[b:]
# Show switches for diagnostic page and the existing local security monitor.
for old,new in [
 ('setting_button(SA_SECURITY_MONITOR,cx,426,cw,48,g_settings.perf_overlay?TR("Security monitor: ON","Monitor de segurança: ligado"):TR("Security monitor: OFF","Monitor de segurança: desligado"),COL_ELEVATED,COL_TEXT_BRIGHT);','vf_switch(SA_SECURITY_MONITOR,cx,426,cw,TR("Performance monitor","Monitor de desempenho"),g_settings.perf_overlay);'),
 ('setting_button(SA_DIAG_VERBOSE,cx,145,cw,48,console_verbose()?TR("Advanced diagnostics: ON","Diagnóstico avançado: ligado"):TR("Advanced diagnostics: OFF","Diagnóstico avançado: desligado"),COL_ELEVATED,COL_TEXT_BRIGHT);','vf_switch(SA_DIAG_VERBOSE,cx,145,cw,TR("Advanced diagnostics","Diagnóstico avançado"),console_verbose());'),
 ('setting_button(SA_DIAG_PERF,cx,204,cw,48,console_perf_logging()?TR("Performance logging: ON","Registro de desempenho: ligado"):TR("Performance logging: OFF","Registro de desempenho: desligado"),COL_ELEVATED,COL_TEXT_BRIGHT);','vf_switch(SA_DIAG_PERF,cx,204,cw,TR("Performance logging","Registro de desempenho"),console_perf_logging());')]:
    one(old,new)
one("else open_settings();", "else {open_settings();settings_select_page(11);s_settings_content_focus=true;}")
p.write_text(s)
print("Native settings workspace installed")

# Append local camera preferences and preserve every byte of existing settings.
p=Path("upstream/src/model/settings.h");s=p.read_text()
one('    int echo_cancel;', '    int echo_cancel;\n    int camera_mirror,camera_device;')
p.write_text(s)
p=Path("upstream/src/model/settings.c");s=p.read_text()
one('    g_settings.mic_sensitivity=50;', '    g_settings.mic_sensitivity=50;\n    g_settings.camera_mirror=1;g_settings.camera_device=0;')
one('r == (int)sizeof s ||', 'r == (int)sizeof s || r == (int)offsetof(app_settings,camera_mirror) ||')
one('    theme_apply_all();','    g_settings.camera_mirror=!!g_settings.camera_mirror;g_settings.camera_device=!!g_settings.camera_device;\n    theme_apply_all();')
p.write_text(s)
p=Path("upstream/src/ui/camera.c");s=p.read_text()
one('static void lab_convert(vita2d_texture *tex,const unsigned char *src){','static void lab_convert(vita2d_texture *tex,const unsigned char *src,int mirror){')
one('        int c=(int)src[y*LAB_W+x]-16;','        int sx=mirror?LAB_W-1-x:x;\n        int c=(int)src[y*LAB_W+sx]-16;')
one('src[LAB_Y+(y/2)*(LAB_W/2)+x/2]','src[LAB_Y+(y/2)*(LAB_W/2)+sx/2]')
one('src[LAB_Y+LAB_U+(y/2)*(LAB_W/2)+x/2]','src[LAB_Y+LAB_U+(y/2)*(LAB_W/2)+sx/2]')
one('int dev=SCE_CAMERA_DEVICE_FRONT,opened=0,started=0','int dev=g_settings.camera_device?SCE_CAMERA_DEVICE_BACK:SCE_CAMERA_DEVICE_FRONT,opened=0,started=0')
one('lab_convert(tex,raw);','lab_convert(tex,raw,g_settings.camera_mirror&&dev==SCE_CAMERA_DEVICE_FRONT);')
s=s.replace('TR("Circle: return to call","Círculo: voltar à chamada")','TR("Circle: return","Círculo: voltar")')
p.write_text(s)
