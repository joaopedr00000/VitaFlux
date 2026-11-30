from pathlib import Path
import re
root=Path('upstream/src')
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('ux0:data/discord','ux0:data/VitaFlux')
s=s.replace('https://discord.com/channels/','https://web.fluxer.app/channels/')
s=s.replace('https://cdn.discordapp.com','https://fluxerusercontent.com')
s=s.replace('Discord','Fluxer').replace('ThePurpleChat','VitaFlux')
s=re.sub(r'\btoken\[128\]', 'token[512]',s)
s=s.replace('s_token[128]','s_token[512]')
key='static void settings_action(int id,int x,int tap){'
assert key in s
s=s.replace(key,key+'''
    if(id==SA_LOCK_SET||id==SA_LOCK_REMOVE||id==SA_VAULT_TOGGLE||id==SA_VAULT_UNLOCK||id==SA_SWITCH||id==SA_CUSTOM||id==SA_DIAG_EXPORT||id==SA_DIAG_CLEAR||id==SA_SECURITY_MONITOR||id==SA_DIAG_PERF||(id>=SA_STATUS&&id<SA_STATUS+4)||id==SA_PREF+9){set_toast("Not yet available in VitaFlux");return;}
''')
s+='\nvoid vf_browser_refresh(void){if(s_have_open){channel c=s_open_ch;open_channel(&c);}else browser_notify("Select a channel to refresh");}\n'
p.write_text(s)
p=root/'ui/ui.c'
s=p.read_text().replace('https://cdn.discordapp.com','https://fluxerusercontent.com')
p.write_text(s)
p=root/'model/settings.c'
s=p.read_text().replace('ux0:data/discord','ux0:data/VitaFlux').replace('sceIoMkdir(DATA_DIR, 0777);','sceIoMkdir("ux0:data/VitaFlux", 0777);\n    sceIoMkdir(DATA_DIR, 0777);')
s=s.replace('return sceAudioInSelectInput(v==1?0:1);','return -1;')
p.write_text(s)
p=root/'ui/theme.c'
s=p.read_text().replace('0x59, 0x4b, 0xe5','0x43, 0x39, 0xd9').replace('0x58, 0x65, 0xf2','0x43, 0x39, 0xd9')
p.write_text(s)

# Use the official public Media Proxy; keep the GPU budget conservative.
p=root/'ui/imagecache.c'
s=p.read_text().replace('ux0:data/discord','ux0:data/VitaFlux')
s=s.replace('#include "ui/imagecache.h"','#include "ui/imagecache.h"\\n#include "media_policy.h"'.replace('\\n','\n'))
s=s.replace('#define GPU_BUDGET (24u * 1024u * 1024u)','#define GPU_BUDGET (12u * 1024u * 1024u)')
s=s.replace('#define MAX_FRAMES  16','#define MAX_FRAMES  12').replace('#define QUEUE_MAX 16','#define QUEUE_MAX 8')
s=s.replace('if (!url || !url[0] || strlen(url)>=IMG_URL_CAP || strncmp(url,"https://",8)) return NULL;','if (!vf_media_url(url)) return NULL;')
s=s.replace('(long long)w*h>4000000','(long long)w*h>1048576')
p.write_text(s)
p=root/'media/audio_player.c'
s=p.read_text().replace('#include "media/audio_player.h"','#include "media/audio_player.h"\\n#include "media_policy.h"'.replace('\\n','\n'))
s=s.replace('if(strncmp(url,"https://cdn.discordapp.com/",27)&&strncmp(url,"https://media.discordapp.net/",29))return 0;','if(!vf_media_url(url))return 0;')
p.write_text(s)
p=root/'media/video_player.c'
s=p.read_text().replace('#include "media/video_player.h"','#include "media/video_player.h"\\n#include "media_policy.h"'.replace('\\n','\n'))
s=s.replace('void video_play(const char *url, const char *cacert_path)\\n{'.replace('\\n','\n'),'void video_play(const char *url, const char *cacert_path) {\\n    if(!vf_media_url(url))return;\\n    vita2d_wait_rendering_done();'.replace('\\n','\n'))
# Fence decoder texture writes and avoid huge video files in this experimental port.
s=s.replace('#define VID_MAX_BYTES (32 * 1024 * 1024)','#define VID_MAX_BYTES (16 * 1024 * 1024)')
s=s.replace('unsigned char *dst = vita2d_texture_get_datap(t);','vita2d_wait_rendering_done();\\n    unsigned char *dst = vita2d_texture_get_datap(t);'.replace('\\n','\n'))
p.write_text(s)

# Image-specific transforms: keep animation and shrink large previews at the proxy.
p=root/'ui/imagecache.c'
s=p.read_text()
s=s.replace('int rc = https_get_mbedtls(url, s_cacert, out, outn, &code, IMG_MAX_BYTES);','''char preview[2304];const char *target=url;
    if(strstr(url,"/attachments/")||strstr(url,"/external/")){
        int n=snprintf(preview,sizeof preview,"%s%swidth=320&format=webp&animated=true",url,strchr(url,'?')?"&":"?");
        if(n>0&&n<(int)sizeof preview)target=preview;
    }
    int rc = https_get_mbedtls(target, s_cacert, out, outn, &code, IMG_MAX_BYTES);
    if(rc!=0&&target!=url){free(*out);*out=NULL;*outn=0;rc=https_get_mbedtls(url,s_cacert,out,outn,&code,IMG_MAX_BYTES);}''')
s=s.replace('if(s_run&&!imagecache_paused())made = decode_to_rgba(&s_cache[idx], bytes, n);','if(s_run&&!imagecache_paused())made = decode_to_rgba(&s_cache[idx], bytes, n);\n            console_dbgf("[img] decode result=%d bytes=%d",made,n);')
p.write_text(s)

# Give recording an explicit composer button and isolate modal hit testing.
p=root/'ui/browser.c'
s=p.read_text()
def change(old,new):
    global s
    assert s.count(old)==1, old
    s=s.replace(old,new)
change('if(x>=right-2*COMPOSE_SLOT){if(!__atomic_load_n(&s_uploading,__ATOMIC_ACQUIRE))attach_photo();return;}',
       'if(x>=right-2*COMPOSE_SLOT){attach_recording();return;}')
change('const phosphor_icon tools[]={PI_AT,PI_IMAGE,PI_SMILEY};',
       'const phosphor_icon tools[]={PI_AT,PI_MICROPHONE,PI_SMILEY};')
change('    if(!record_voice_attachment(&buf,&len))return;',
       '    console_logf("[record] requested");\n    vita2d_wait_rendering_done();\n    if(!record_voice_attachment(&buf,&len)){console_logf("[record] cancelled or capture failed");return;}\n    console_logf("[record] captured bytes=%d",len);')
# Resolve attachment selection before unrelated overlays; consume the entire tap.
start=s.index('    // Attachment sheet: tap Photo Library / Camera')
end=s.index('    if (s_search_open)',start)
block=s[start:end]
s=s[:start]+s[end:]
anchor='    // Modal while composing: the inline keyboard owns input; ignore app taps.'
assert s.count(anchor)==1
s=s.replace(anchor,block+anchor)
change('    if(s_attach_open){if(pressed&SCE_CTRL_CIRCLE)s_attach_open=0;else if(pressed&SCE_CTRL_UP)s_attach_sel=(s_attach_sel+ATTACH_COUNT-1)%ATTACH_COUNT;else if(pressed&SCE_CTRL_DOWN)s_attach_sel=(s_attach_sel+1)%ATTACH_COUNT;else if(pressed&SCE_CTRL_CROSS)attachment_pick(s_attach_sel);return;}',
       '    if(s_attach_open){if(pressed&SCE_CTRL_CIRCLE)s_attach_open=0;else if(pressed&SCE_CTRL_UP)s_attach_sel=(s_attach_sel+ATTACH_COUNT-1)%ATTACH_COUNT;else if(pressed&SCE_CTRL_DOWN)s_attach_sel=(s_attach_sel+1)%ATTACH_COUNT;else if(pressed&SCE_CTRL_CROSS)attachment_pick(s_attach_sel);return;}')
change('if(!s_menu&&!s_prof_open&&!s_settings_open&&!s_compose_active&&!s_discover_open&&!s_search_open&&!s_friends_open&&!s_lightbox_open&&!s_confirm_open&&!s_forward_open&&!s_mention_open){preview_pump();draw_preview();}',
       'if(!s_attach_open&&!s_menu&&!s_prof_open&&!s_settings_open&&!s_compose_active&&!s_discover_open&&!s_search_open&&!s_friends_open&&!s_lightbox_open&&!s_confirm_open&&!s_forward_open&&!s_mention_open){preview_pump();draw_preview();}')
# Upload status should be visible to the tester; no audio content in the log.
change('console_dbgf("[ui] upload -> %d", code);','console_logf("[record] attachment upload HTTP=%d",code);')
p.write_text(s)
p=root/'media/record.c'
s=p.read_text().replace('#include "media/record.h"','#include "media/record.h"\n#include "console.h"')
s=s.replace('int count=0;if(port<0)','console_logf("[record] mic port=%d",port);\n int count=0;if(port<0)')
s=s.replace('if(rc<0){r->error=rc;break;}','if(rc<0){console_logf("[record] input error=%d",rc);r->error=rc;break;}')
p.write_text(s)
