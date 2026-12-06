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
    if(id==SA_SWITCH&&!tokenstore_unlocked()){set_toast(TR("Unlock the personal vault first","Abra o cofre pessoal primeiro"));return;}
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
    if old!=new and s.count(old)==0 and s.count(new)==1:return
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

# Match the proven ThePurpleChat call PCM path: aligned alternating hardware
# buffers, actual port format verification, and absolute-phase resampling.
p=root/'media/audio_player.c'
s=p.read_text().replace('#include "media/audio_player.h"','#include "media/audio_player.h"\n#include "pcm_resample.h"\n#include <psp2/kernel/processmgr.h>')
a=s.index('static int output(int port,')
b=s.index('static int play_wav(',a)
s=s[:a]+'''static int16_t hw_pcm[2][GRAIN] __attribute__((aligned(64)));
static unsigned hw_index, hw_frames;
static uint64_t hw_started;
static int output(int port,int16_t *pcm,unsigned n){
    int vol=GET(p.volume);int16_t *dst=hw_pcm[hw_index++&1];
    for(unsigned i=0;i<n;i++)dst[i]=(int16_t)((int)pcm[i]*vol/100);
    for(unsigned i=n;i<GRAIN;i++)dst[i]=0;
    if(!hw_started)hw_started=sceKernelGetProcessTimeWide();
    int rc=sceAudioOutOutput(port,dst);
    if(rc<0){SET(p.port_rc,rc);console_logf("[audio-player] output failed 0x%08x",(unsigned)rc);return 0;}
    hw_frames+=GRAIN;
    uint64_t elapsed=sceKernelGetProcessTimeWide()-hw_started;
    if(elapsed>=2000000){console_logf("[audio-player] PCM frames=%u elapsed_ms=%u effective_hz=%u",hw_frames,(unsigned)(elapsed/1000),(unsigned)((uint64_t)hw_frames*1000000/elapsed));hw_frames=0;hw_started=sceKernelGetProcessTimeWide();}
    return 1;
}
''' +s[b:]
old='''            unsigned frame=(unsigned)(((uint64_t)(pos+i)*w->rate)/RATE);const unsigned char *b=w->data+frame*w->ch*2;
            int v=(int16_t)u16(b);if(w->ch==2)v=(v+(int16_t)u16(b+2))/2;buf[i]=(int16_t)v;'''
assert old in s
s=s.replace(old,'            buf[i]=vf_pcm_at(w->data,w->frames,w->rate,w->ch,pos+i,RATE);')
old='    SET(p.status,PLAYING);\n    result=iswav?play_wav(port,&wav):play_ogg(port,data,(unsigned)n);'
assert old in s
s=s.replace(old,'''    int actual_len=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_LEN),actual_rate=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_FREQ),actual_mode=sceAudioOutGetConfig(port,SCE_AUDIO_OUT_CONFIG_TYPE_MODE);
    console_logf("[audio-player] PCM config len=%d rate=%d mode=%d",actual_len,actual_rate,actual_mode);
    if(actual_len!=GRAIN||actual_rate!=RATE||actual_mode!=SCE_AUDIO_OUT_MODE_MONO){sceAudioOutReleasePort(port);result=PORT_ERROR;goto done;}
    if(iswav)console_logf("[audio-player] WAV rate=%u channels=%u frames=%u",wav.rate,wav.ch,wav.frames);
    hw_index=hw_frames=0;hw_started=0;memset(hw_pcm,0,sizeof hw_pcm);
    SET(p.status,PLAYING);
    result=iswav?play_wav(port,&wav):play_ogg(port,data,(unsigned)n);
    /* Wait for the final queued audio before releasing the port. */
    memset(hw_pcm[hw_index&1],0,sizeof hw_pcm[0]);sceAudioOutOutput(port,hw_pcm[hw_index&1]);''')
# Exclude time paused from the throughput measurement.
s=s.replace('while(!GET(p.stop)&&GET(p.paused)&&GET(p.seek)<0)sceKernelDelayThread(20000);','while(!GET(p.stop)&&GET(p.paused)&&GET(p.seek)<0){hw_frames=0;hw_started=0;sceKernelDelayThread(20000);}')
# Move buffer declarations before wait_ready (which now references counters).
a=s.index('static int16_t hw_pcm[2]')
b=s.index('static int output(',a)
decl=s[a:b];s=s[:a]+s[b:]
s=s.replace('static int wait_ready(void){',decl+'static int wait_ready(void){')
p.write_text(s)
p=root/'media/record.c'
s=p.read_text().replace('#include <psp2/kernel/threadmgr.h>','#include <psp2/kernel/threadmgr.h>\n#include <psp2/kernel/processmgr.h>')
s=s.replace('int count=0;if(port<0)','uint64_t started=sceKernelGetProcessTimeWide();unsigned blocks=0,peak=0,clipped=0;int count=0;if(port<0)')
s=s.replace('  int16_t samples[GRAIN];int rc=sceAudioInInput(port,samples);','  int16_t samples[GRAIN] __attribute__((aligned(64)));int rc=sceAudioInInput(port,samples);')
s=s.replace('  memcpy(r->wav+44+count*2,samples,sizeof samples);','  for(int i=0;i<GRAIN;i++){int v=samples[i];unsigned a=v<0?-v:v;if(a>peak)peak=a;if(a>=32760)clipped++;}blocks++;\n  memcpy(r->wav+44+count*2,samples,sizeof samples);')
s=s.replace(' sceAudioInReleasePort(port);',' uint64_t elapsed=sceKernelGetProcessTimeWide()-started;\n console_logf("[record] PCM samples=%d blocks=%u elapsed_ms=%u effective_hz=%u peak=%u clipped=%u",count,blocks,(unsigned)(elapsed/1000),elapsed?(unsigned)((uint64_t)count*1000000/elapsed):0,peak,clipped);\n sceAudioInReleasePort(port);')
p.write_text(s)

# Native pickers: wait until GPU is idle before handing ownership to dialogs.
for rel,signature in [('ui/photo.c','bool photo_pick(char *out, size_t out_cap)\n{'),('ui/camera.c','bool camera_capture(unsigned char **out, int *out_len)\n{')]:
    p=root/rel
    s=p.read_text()
    assert signature in s
    s=s.replace(signature,signature+'\n    vita2d_wait_rendering_done();')
    p.write_text(s)

# A dedicated file picker scans only the user-controlled media folder, never
# session/account storage. Reuse the video progress modal for all local files.
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('#include "ui/browser.h"','#include "ui/browser.h"\nextern void vf_upload_reset(void);\nextern void vf_upload_cancel(void);')
s=s.replace('#define ATTACH_COUNT 5','#define ATTACH_COUNT 6')
s=s.replace('static int s_video_mode,s_video_pct,s_video_http;', 'static int s_file_picker;\nstatic int s_video_mode,s_video_pct,s_video_http;')
s=s.replace('if(len<4||strcasecmp(ent.d_name+len-4,".mp4")||ent.d_stat.st_size<=0)continue;','if((!s_file_picker&&(len<4||strcasecmp(ent.d_name+len-4,".mp4")))||ent.d_stat.st_size<=0)continue;')
s=s.replace('    video_upload_progress(0,(int)v->size);','    vf_upload_reset();\n    video_upload_progress(0,(int)v->size);')
s=s.replace('static void attach_video(void){','static void attach_local_files(int files){')
s=s.replace('    audio_player_close();\n    s_video_n=s_video_sel=s_video_scroll=s_video_scanned=0;','    audio_player_close();s_file_picker=files;\n    s_video_n=s_video_sel=s_video_scroll=s_video_scanned=0;')
s=s.replace('    video_scan("ux0:video",0);video_scan("ux0:picture",0);video_scan("ux0:data/VitaFlux/media",0);','    sceIoMkdir("ux0:data/VitaFlux/media",0777);\n    if(!files){video_scan("ux0:video",0);video_scan("ux0:picture",0);}\n    video_scan("ux0:data/VitaFlux/media",0);')
s=s.replace('void browser_video_modal_input(unsigned pressed','static void attach_video(void){attach_local_files(0);}\nstatic void attach_files(void){attach_local_files(1);}\nvoid browser_video_modal_input(unsigned pressed')
s=s.replace('if(mode==2)return; /* No interaction, including cancel, until HTTP completes. */','if(mode==2){if((pressed&SCE_CTRL_CIRCLE)||(tap&&tap_y>=458))vf_upload_cancel();return;}')
s=s.replace('else if(i==4)attach_video();}','else if(i==4)attach_video();else if(i==5)attach_files();}')
s=s.replace('else if (IN_AR(s_attach_r[4])) { attachment_pick(4); }','else if (IN_AR(s_attach_r[4])) { attachment_pick(4); }\n            else if (IN_AR(s_attach_r[5])) { attachment_pick(5); }')
s=s.replace('int cw = 440, ch = 298,','int cw = 440, ch = 346,')
s=s.replace('TR("Video library","Galeria de vídeos")};','TR("Video library","Galeria de vídeos"),TR("Local files","Arquivos locais")};')
s=s.replace('ui_text_bold(40,25,FS_TITLE,COL_TEXT_BRIGHT,TR("Video library","Galeria de vídeos"));','ui_text_bold(40,25,FS_TITLE,COL_TEXT_BRIGHT,s_file_picker?TR("Local files","Arquivos locais"):TR("Video library","Galeria de vídeos"));')
s=s.replace('TR("MP4 only - up to 20 MB","Apenas MP4 - até 20 MB"),880','s_file_picker?"ux0:data/VitaFlux/media - 20 MB":TR("MP4 only - up to 20 MB","Apenas MP4 - até 20 MB"),880')
s=s.replace('TR("No MP4 videos found in the local gallery.","Nenhum vídeo MP4 encontrado na galeria local."),880','s_file_picker?TR("Copy files to ux0:data/VitaFlux/media","Copie arquivos para ux0:data/VitaFlux/media"):TR("No MP4 videos found in the local gallery.","Nenhum vídeo MP4 encontrado na galeria local."),880')
s=s.replace('TR("Send video (X)","Enviar vídeo (X)")','TR("Send file (X)","Enviar arquivo (X)")').replace('TR("Video upload","Envio de vídeo")','TR("File upload","Envio de arquivo")').replace('TR("Video sent successfully.","Vídeo enviado com sucesso.")','TR("File sent successfully.","Arquivo enviado com sucesso.")').replace('TR("Video exceeds the upload limit.","Vídeo excede o limite de envio.")','TR("File exceeds the upload limit.","Arquivo excede o limite de envio.")')
s=s.replace('TR("Uploading video. Navigation is paused.","Enviando vídeo. Navegação suspensa.")','TR("Uploading. O: cancel transfer.","Enviando. O: cancelar transferência.")')
s=s.replace('ui_text(120,310,FS_BODY,COL_TEXT_BRIGHT,progress);','ui_text(120,310,FS_BODY,COL_TEXT_BRIGHT,progress);\n        ui_text(120,475,FS_BODY,COL_TEXT_MUTED,TR("O: cancel","O: cancelar"));')
assert 'static void attach_files(void)' in s and 'attachment_pick(5)' in s
p.write_text(s)

# Expose the result of ordinary photo/camera uploads as well as file uploads.
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('static int s_uploading;  // an upload is in flight','static int s_uploading;  // an upload is in flight\nstatic int s_upload_result;')
s=s.replace('console_logf("[record] attachment upload HTTP=%d",code);','console_logf("[record] attachment upload HTTP=%d",code);\n    __atomic_store_n(&s_upload_result,code?code:-1,__ATOMIC_RELEASE);')
# Render-thread toast, rather than modifying UI state from upload worker.
needle='void browser_gpu_maintenance(void)'
assert needle in s
idx=s.index('{',s.index(needle))
s=s[:idx+1]+'''
    int upload_result=__atomic_exchange_n(&s_upload_result,0,__ATOMIC_ACQ_REL);
    if(upload_result){char msg[96];
        if(upload_result>=200&&upload_result<300)snprintf(msg,sizeof msg,"%s",TR("Attachment sent","Anexo enviado"));
        else if(upload_result==-2||upload_result==413)snprintf(msg,sizeof msg,"%s",TR("File exceeds upload limit","Arquivo excede o limite de envio"));
        else if(upload_result==-3)snprintf(msg,sizeof msg,"%s",TR("Upload cancelled","Envio cancelado"));
        else snprintf(msg,sizeof msg,TR("Upload failed (%d). See log.txt","Falha no envio (%d). Veja log.txt"),upload_result);
        set_toast(msg);
    }
'''+s[idx+1:]
s=s.replace('else if(rc==-2||rc==413)snprintf(detail','else if(rc==-3)snprintf(detail,sizeof detail,"%s",TR("Transfer cancelled.","Transferência cancelada."));\n        else if(rc==-2||rc==413)snprintf(detail')
s=s.replace('if (!photo_pick(path, sizeof(path))) return;  // cancelled / unavailable','if (!photo_pick(path, sizeof(path))) {console_logf("[photo] picker cancelled or failed");return;}')
p.write_text(s)

# Mount the documented photo library before native selection. Keep file names
# out of logs; record only numeric path classification at the upload boundary.
p=root/'ui/photo.c'
s=p.read_text().replace('#include "console.h"','#include "console.h"\nextern int vf_photo_mount(void);')
s=s.replace('    vita2d_wait_rendering_done();\n    ClPhotoParam p;', '    vita2d_wait_rendering_done();\n    vf_photo_mount();\n    ClPhotoParam p;')
s=s.replace('        snprintf(out, out_cap, "%s", (char *)s_item[0].fileData.fileName);\n        ok = out[0] != \'\0\';','        s_item[0].fileData.fileName[CL_PHOTO_MAX_FS_PATH-1]=0;\n        int n=snprintf(out,out_cap,"%s",(char *)s_item[0].fileData.fileName);\n        ok=n>0&&(size_t)n<out_cap;')
p.write_text(s)
p=root/'ui/browser.c'
s=p.read_text().replace('extern void vf_upload_cancel(void);','extern void vf_upload_cancel(void);\nextern int vf_photo_mount(void);')
# Scan public media mount for gallery files, and log empty or failed directories.
s=s.replace('SceUID fd=sceIoDopen(root);if(fd<0)return;','SceUID fd=sceIoDopen(root);if(fd<0){if(depth==0)console_logf("[picker] directory open rc=%d",fd);return;}')
s=s.replace('if(!files){video_scan("ux0:video",0);video_scan("ux0:picture",0);}','if(!files){vf_photo_mount();video_scan("ux0:video",0);video_scan("photo0:",0);if(!s_video_n)video_scan("ux0:picture",0);}')
s=s.replace('    video_mode_set(1);\n}', '    console_logf("[picker] mode=%d files=%d scanned=%d",files,s_video_n,s_video_scanned);\n    video_mode_set(1);\n}')
s=s.replace('static void video_upload_start(void){','static void video_upload_start(void){\n    console_logf("[picker] send selected=%d count=%d busy=%d",s_video_sel,s_video_n,__atomic_load_n(&s_uploading,__ATOMIC_ACQUIRE));')
s=s.replace('static void attachment_pick(int i){s_attach_open=0;','static void attachment_pick(int i){console_logf("[picker] action=%d",i);s_attach_open=0;')
s=s.replace('if (IN_AR(s_attach_r[0]))      { s_attach_open = 0; attach_photo();  }','if (IN_AR(s_attach_r[0]))      { attachment_pick(0); }')
s=s.replace('else if (IN_AR(s_attach_r[1])) { s_attach_open = 0; attach_camera(); }','else if (IN_AR(s_attach_r[1])) { attachment_pick(1); }')
# Meaningful error messages for rejected paths and inaccessible files.
s=s.replace('else if(upload_result==-3)snprintf','else if(upload_result==-4)snprintf(msg,sizeof msg,"%s",TR("Unsupported attachment path","Caminho de anexo não permitido"));\n        else if(upload_result==-5)snprintf(msg,sizeof msg,"%s",TR("Cannot read selected file","Não foi possível ler o arquivo"));\n        else if(upload_result==-3)snprintf')
s=s.replace('else if(rc==-3)snprintf(detail','else if(rc==-4)snprintf(detail,sizeof detail,"%s",TR("Unsupported attachment path.","Caminho de anexo não permitido."));\n        else if(rc==-5)snprintf(detail,sizeof detail,"%s",TR("Cannot read selected file.","Não foi possível ler o arquivo."));\n        else if(rc==-3)snprintf(detail')
p.write_text(s)

# LiveKit URLs include a short-lived grant JWT, never log the query.
p=root/'tls/ws_client.c'
s=p.read_text().replace('char host[128], port[8], path[512];','char host[128], port[8], path[4096];').replace('char req[1024];','char req[8192];')
p.write_text(s)
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('TR("Private call unavailable","Chamada privada indisponível")','TR("Voice lab unavailable - see log.txt","Laboratório de voz indisponível - veja log.txt")')
s=s.replace('else {s_call_panel=false;s_call_hang_armed=0;s_want_bottom=true;}','else {s_call_panel=true;s_call_hang_armed=0;s_want_bottom=true;}')
s=s.replace('set_toast(TR("Voice join failed. See log.txt.","Falha ao entrar na chamada. Veja log.txt."));','set_toast(TR("Voice join failed. See log.txt.","Falha ao entrar na chamada. Veja log.txt."));\n        else {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}')
s=s.replace('TR("Voice media keys not ready","Chaves de mídia de voz não prontas")','TR("Negotiating secure audio","Negociando áudio seguro")')
p.write_text(s)

# Distinguish the diagnostic call panel from an actual media connection.
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('voice_connected()?TR("Waiting for keys","Aguardando chaves"):TR("Call details >","Detalhes da call >")','voice_connected()?TR("Waiting for media","Aguardando mídia"):TR("Voice call >","Chamada de voz >")')
p.write_text(s)

# Local diagnostic controls and exact session path (no credentials in report).
p=root/'ui/browser.c'
s=p.read_text()
s='extern const char *vf_log_display(void);\nextern const char *vf_log_build(void);\nextern const char *vf_log_report(void);\nextern int vf_log_health(void);\n'+s
s=s.replace('TR("Clear local logs","Limpar registros locais")','TR("Start new log session","Iniciar nova sessão de log")')
s=s.replace('"ux0:data/VitaFlux/logs/diagnostics.txt"', 'vf_log_display()')
s=s.replace('ui_text_wrapped(cx,447,FS_SMALL,COL_TEXT_MUTED,TR("Review the report before sharing. Nothing is sent automatically.","Revise o relatório antes de compartilhar. Nada é enviado automaticamente."),cw,FS_SMALL+4);return;', 'ui_text_clip(cx,441,FS_TINY,COL_TEXT_MUTED,vf_log_build(),cw);ui_text_clip(cx,462,FS_TINY,COL_TEXT_MUTED,vf_log_report(),cw);ui_text_clip(cx,483,FS_TINY,vf_log_health()<0?COL_RED:COL_TEXT_MUTED,vf_log_health()<0?TR("Log write failed","Falha de escrita"):vf_log_health()==3?TR("Log full: start a new session","Log cheio: inicie nova sessão"):vf_log_health()==2?TR("Legacy log unavailable; use session file","Log antigo indisponível; use o arquivo da sessão"):TR("Local log active","Log local ativo"),cw);return;')
assert 'vf_log_display(),cw' in s and 'vf_log_report(),cw' in s
p.write_text(s)

# Account switching uses the full Fluxer token capacity throughout the reused UI.
p=root/'ui/browser.c'
s=p.read_text().replace('s_switch_tok[128]','s_switch_tok[512]')
# Upstream camera preview is a local lab, not a live-video call.
s=s.replace('else if(id==2){s_call_hang_armed=0;camera_preview_lab();}','else if(id==2){s_call_hang_armed=0;set_toast(TR("Local camera preview (no transmission)","Prévia local da câmera (sem transmissão)"));camera_preview_lab();}')
# Fluxer does not currently expose a verified poll API. Do not fake votes.
s=s.replace('static void attach_poll(void){','static void attach_poll(void){\n    set_toast(TR("Poll creation not supported by this Fluxer adapter","Criação de enquetes ainda não suportada pelo adaptador Fluxer"));return;')
# Keep the native app lock separate from encrypted vault protection.
s=s.replace('s_accounts_n = accounts_load(s_accounts, ACCOUNTS_MAX);','mbedtls_platform_zeroize(s_accounts,sizeof s_accounts);s_accounts_n = accounts_load(s_accounts, ACCOUNTS_MAX);')
s=s.replace(r"s_switch_tok[0] = '\0';","mbedtls_platform_zeroize(s_switch_tok,sizeof s_switch_tok);mbedtls_platform_zeroize(s_accounts,sizeof s_accounts);")
p.write_text(s)

# Real controller hints and immediate feedback on unavailable microphone.
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('if(voice_audio_mic_available()&&(!voice_audio_muted()||voice_media_ready()))\n            voice_set_muted(!voice_audio_muted());','if(voice_media_ready())voice_set_muted(!voice_audio_muted());\n        else set_toast(TR("Wait for secure audio before unmuting","Aguarde o áudio seguro para ativar o mic"));')
s=s.replace('TR("Unmute","Ativar mic"):TR("Mute","Silenciar")','TR("Unmute [□]","Ativar [□]"):TR("Mute [□]","Mudo [□]")')
s=s.replace('TR("D-pad: select | X: confirm | O: back | L/R: volume | START: controls","Direcional: selecionar | X: confirmar | O: voltar | L/R: volume | START: controles")','TR("Square: microphone | Triangle: headphones | L/R: volume | O: back","Quadrado: microfone | Triângulo: fones | L/R: volume | O: voltar")')
s=s.replace('"RTT %d ms"','"Signal RTT %d ms"').replace('"RTT --"','"Signal RTT --"')
p.write_text(s)
p=root/'media/sounds.c'
s=p.read_text().replace('ux0:data/discord','ux0:data/VitaFlux').replace('"discord_sounds"','"vf_sounds"')
# Prefer a separate port, leaving MAIN available for voice.
s=s.replace('port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,GRAIN,48000,SCE_AUDIO_OUT_MODE_MONO);','port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,GRAIN,48000,SCE_AUDIO_OUT_MODE_MONO);')
# Only load the verified official pack bundled in app0, never stale Discord/user PCM.
old='''            if(fd<0){
                snprintf(path,sizeof path,"ux0:data/VitaFlux/media/sounds/%s.pcm",names[event]);
                fd=sceIoOpen(path,SCE_O_RDONLY,0);
            }
'''
assert old in s
s=s.replace(old,'')
old='{"mute","unmute","message","join","leave","ring","ringback"}'
assert old in s
s=s.replace(old,'{"mute","unmute","message","join","leave","deaf","undeaf","disconnect","camera-on","camera-off","ring","ringback"}')
assert 'for(int i=SOUND_LEAVE;i>=0;i--)' in s
s=s.replace('for(int i=SOUND_LEAVE;i>=0;i--)','for(int i=SOUND_RING-1;i>=0;i--)')
p.write_text(s)
p=root/'media/sounds.h'
s=p.read_text()
old='SOUND_LEAVE, SOUND_RING'
assert old in s
s=s.replace(old,'SOUND_LEAVE, SOUND_DEAF, SOUND_UNDEAF, SOUND_DISCONNECT, SOUND_CAMERA_ON, SOUND_CAMERA_OFF, SOUND_RING')
p.write_text(s)

# Replace text/emoji approximations with the official Phosphor icon family.
p=root/'ui/browser.c'
s=p.read_text()
a=s.index('                const char *pfx = (ty == CH_FORUM)')
b=s.index('                // Experimental voice',a)
s=s[:a]+'''                phosphor_icon channel_icon=ty==CH_FORUM?PI_CHAT_TEARDROP_TEXT:ty==CH_VOICE?PI_SPEAKER_HIGH:ty==CH_ANNOUNCE?PI_MEGAPHONE:PI_HASH;
'''+s[b:]
s=s.replace('ui_text_bold(SIDE_X + 16, text_y, FS_CHANNEL, ccol, pfx);','pi_draw(channel_icon,SIDE_X+21,y+rowh/2,18,ccol);')
s=s.replace('ui_text(SIDE_X + 16, text_y, FS_CHANNEL, ccol, pfx);','pi_draw(channel_icon,SIDE_X+21,y+rowh/2,18,ccol);')
s=s.replace('else pi_draw(PI_HASH,lx+16,cy,21,COL_TEXT_MUTED);','else pi_draw(c->type==CH_FORUM?PI_CHAT_TEARDROP_TEXT:c->type==CH_VOICE?PI_SPEAKER_HIGH:c->type==CH_ANNOUNCE?PI_MEGAPHONE:PI_HASH,lx+16,cy,21,COL_TEXT_MUTED);')
s=s.replace('pi_draw(PI_AT,rx+slot/2,cy,22,COL_TEXT_BRIGHT);','pi_draw(PI_TRAY,rx+slot/2,cy,22,COL_TEXT_BRIGHT);')
s=s.replace('pi_draw(PI_LIST,rx+slot/2,cy,22,COL_TEXT_BRIGHT);','pi_draw(PI_CHAT_TEARDROP_TEXT,rx+slot/2,cy,22,COL_TEXT_BRIGHT);')
s=s.replace('if(open){ui_rounded_rect(13,cy-13,38,29,5,bg);ui_rounded_rect(13,cy-18,18,8,3,bg);}','if(open){pi_draw(PI_FOLDER_OPEN,RAIL_W/2,cy,34,bg);}')
s=s.replace('ui_text(bx + 14, by + 11, FS_BODY, COL_TEXT_BRIGHT, labels[i]);','const phosphor_icon icons[]={PI_IMAGE,PI_CAMERA,PI_MICROPHONE,PI_CHART_BAR,PI_VIDEO,PI_FILE};\n        pi_draw(icons[i],bx+22,by+bh/2,22,COL_TEXT_BRIGHT);\n        ui_text(bx + 44, by + 11, FS_BODY, COL_TEXT_BRIGHT, labels[i]);')
s=s.replace('const phosphor_icon ico[]={PI_USER,PI_SHIELD,PI_MICROPHONE,PI_PAINT_BRUSH,PI_TEXT_AA,PI_MONITOR,PI_TRANSLATE,PI_SIGN_OUT,PI_SHIELD,PI_CODE};','const phosphor_icon ico[]={PI_USER,PI_LOCK_KEY,PI_HEADPHONES,PI_PAINT_BRUSH,PI_TEXT_AA,PI_MONITOR,PI_GLOBE,PI_SIGN_OUT,PI_SHIELD,PI_WRENCH};')
s=s.replace('ui_text_bold_clip(x+12,y+(h-FS_SMALL)/2-1,FS_SMALL,col,label,w-24);','''int icon=-1;
    switch(id){case SA_NAME:case SA_BIO:case SA_CUSTOM:icon=PI_PENCIL_SIMPLE;break;case SA_AVATAR:icon=PI_IMAGE;break;case SA_SWITCH:icon=PI_USER_SWITCH;break;case SA_LOCK:case SA_LOCK_SET:case SA_LOCK_REMOVE:case SA_VAULT_UNLOCK:case SA_VAULT_TOGGLE:icon=PI_LOCK_KEY;break;case SA_LOGOUT:icon=PI_SIGN_OUT;break;case SA_MIC_TEST:case SA_MIC_SOURCE:icon=PI_MICROPHONE;break;case SA_AUDIO_TEST:icon=PI_SPEAKER_HIGH;break;case SA_DIAG_EXPORT:icon=PI_DOWNLOAD;break;case SA_DIAG_CLEAR:icon=PI_TRASH;break;default:break;}
    if(icon>=0&&w>=128){pi_draw((phosphor_icon)icon,x+20,y+h/2,18,col);ui_text_bold_clip(x+36,y+(h-FS_SMALL)/2-1,FS_SMALL,col,label,w-44);}
    else ui_text_bold_clip(x+12,y+(h-FS_SMALL)/2-1,FS_SMALL,col,label,w-24);''')
s=s.replace('ui_text_bold_clip(503,15,FS_SMALL,COL_WHITE,TR("New group","Novo grupo"),160);','pi_draw(PI_USERS,510,27,21,COL_WHITE);ui_text_bold_clip(530,15,FS_SMALL,COL_WHITE,TR("New group","Novo grupo"),138);')
s=s.replace('ui_text(36,72,FS_BODY,COL_WHITE,TR("Unread","Não lidas"));ui_text(508,72,FS_BODY,COL_WHITE,TR("Mentions","Menções"));','pi_draw(PI_TRAY,42,85,20,COL_WHITE);ui_text(63,72,FS_BODY,COL_WHITE,TR("Unread","Não lidas"));pi_draw(PI_AT,514,85,20,COL_WHITE);ui_text(535,72,FS_BODY,COL_WHITE,TR("Mentions","Menções"));')
s=s.replace('ui_text_bold_clip(412,SCREEN_H-46,FS_SMALL,COL_TEXT_BRIGHT,TR("Camera lab (local)","Câmera (teste local)"),206);','pi_draw(PI_CAMERA,424,SCREEN_H-36,24,COL_TEXT_BRIGHT);ui_text_bold_clip(446,SCREEN_H-46,FS_SMALL,COL_TEXT_BRIGHT,TR("Camera lab (local)","Câmera (teste local)"),174);')
p.write_text(s)

# Use one shared Fluxer texture for both home-rail drawing paths.
p=root/'ui/browser.c'
s=p.read_text()
definition='static void draw_rail(guild *gs, int gcount)\n{'
assert s.count(definition)==1, "Expected exactly one rail definition"
s=s.replace(definition,'''static vita2d_texture *vf_brand_home;
static int vf_brand_tried;
static void vf_draw_home_brand(int hy,unsigned bg){
    if(!vf_brand_tried){vf_brand_tried=1;vf_brand_home=vita2d_load_PNG_file("app0:data/brand/home.png");}
    if(vf_brand_home)vita2d_draw_texture_scale(vf_brand_home,RAIL_W/2-19,hy-19,38.f/128.f,38.f/128.f);
    else nav_symbol(RAIL_W/2,hy,0,COL_WHITE,bg);
}
'''+definition)
old='nav_symbol(RAIL_W/2,hy,0,COL_WHITE,home_sel?COL_BLURPLE:COL_ELEVATED);'
assert s.count(old)==2, "Expected two home-rail drawing paths"
s=s.replace(old,'vf_draw_home_brand(hy,home_sel?COL_BLURPLE:COL_ELEVATED);')
assert s.count('static vita2d_texture *vf_brand_home;')==1
assert s.count('static int vf_brand_tried;')==1
p.write_text(s)

# A call button in a different DM now requests a serialized call switch.
p=root/'ui/browser.c'
s=p.read_text()
old='if(voice_active()){s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}\n        else if(voice_join_private(s_open_ch.id,s_token,s_cacert)<0)'
new='if(voice_active()&&(!s_have_open||(s_open_ch.type!=CH_DM&&s_open_ch.type!=CH_GROUP_DM)||!strcmp(voice_channel_id(),s_open_ch.id))){s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}\n        else if(voice_join_private(s_open_ch.id,s_token,s_cacert)<0)'
assert s.count(old)==1,'Expected one controller call action'
s=s.replace(old,new)
old_label='voice_active()?TR("Voice chat card","Cartão da chamada"):TR("Start voice chat","Iniciar chamada de voz")'
new_label='voice_active()?(s_have_open&&(s_open_ch.type==CH_DM||s_open_ch.type==CH_GROUP_DM)&&strcmp(voice_channel_id(),s_open_ch.id)?TR("Switch to this call","Trocar para esta chamada"):TR("Voice chat card","Cartão da chamada")):TR("Start voice chat","Iniciar chamada de voz")'
assert s.count(old_label)==1,'Expected controller call label'
s=s.replace(old_label,new_label)
# Keep call switch accessible with touch and show the call controls immediately.
s=s.replace('else {s_call_panel=false;s_call_hang_armed=0;s_want_bottom=true;}','else {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}')
p.write_text(s)

# 01.31 video API still respects the Fluxer media allowlist and existing cap.
p=root/'media/video_player.c'
s=p.read_text()
s=s.replace('static int video_play_internal(const char *url,const char *cacert_path,int can_download)\n{','static int video_play_internal(const char *url,const char *cacert_path,int can_download)\n{\n    if(!vf_media_url(url))return -2;\n    vita2d_wait_rendering_done();')
p.write_text(s)
p=root/'ui/browser.c'
s=p.read_text().replace('"tpc_download"','"vf_download"')
# Preserve the user-facing hint for screen unlock.
s=s.replace('TR("Lock screen","Bloquear tela")','TR("Lock (hold START to unlock)","Bloquear (START desbloqueia)")')
p.write_text(s)

# CangaçoDev branding and diagnostics viewer.
p=root/'ui/browser.c'
s=p.read_text()
s='extern int vf_log_tail(char *,unsigned);\n'+s
s=s.replace('static const int s_settings_pages[]={0,2,3,4,5,6,8,9,7};','static const int s_settings_pages[]={0,2,3,4,5,6,8,9,10,7};')
s=s.replace('#define SETTINGS_NAV_STEP 48','#define SETTINGS_NAV_STEP 44')
s=s.replace('SA_DIAG_EXPORT,SA_DIAG_CLEAR };','SA_DIAG_EXPORT,SA_DIAG_CLEAR,SA_LOG_VIEW };')
s=s.replace('TR("Diagnostics","Diagnóstico")};','TR("Diagnostics","Diagnóstico"),TR("About","Sobre")};')
s=s.replace('PI_SHIELD,PI_WRENCH};','PI_SHIELD,PI_WRENCH,PI_USER};')
s=s.replace('static void settings_action(int id,int x,int tap){','static int vf_log_view;\nstatic void settings_action(int id,int x,int tap){\n    if(id==SA_LOG_VIEW){vf_log_view=!vf_log_view;return;}')
s=s.replace('if(s_settings_page==9){','''if(s_settings_page==10){
        ui_text_bold(cx,84,FS_HEADER,COL_TEXT_BRIGHT,"VitaFlux");
        ui_text_bold(cx,120,FS_BODY,COL_BLURPLE,"CangaçoDev BR");
        ui_text_wrapped(cx,155,FS_SMALL,COL_TEXT_MUTED,TR("Independent project for PS Vita. Not endorsed by Fluxer Platform AB.","Projeto independente para PS Vita. Sem endosso da Fluxer Platform AB."),cw,FS_SMALL+5);
        ui_text_clip(cx,216,FS_SMALL,COL_TEXT_BRIGHT,"Fluxer / logo: Fluxer Platform AB",cw);
        ui_text_clip(cx,244,FS_SMALL,COL_TEXT_MUTED,"Fluxer: AGPL-3.0 / artwork CC BY-SA 4.0",cw);
        ui_text_clip(cx,272,FS_SMALL,COL_TEXT_MUTED,"ThePurpleChat, Cordless, VitaSDK, libvita2d",cw);
        ui_text_clip(cx,300,FS_SMALL,COL_TEXT_MUTED,"Phosphor, NanoSVG, LiveKit, libdatachannel, Opus",cw);
        ui_text_clip(cx,345,FS_SMALL,COL_TEXT_MUTED,vf_log_build(),cw);
        return;
    }
    if(s_settings_page==9){''')
s=s.replace('setting_button(SA_DIAG_CLEAR,cx,322,cw,48,','setting_button(SA_LOG_VIEW,cx,322,(cw-10)/2,48,TR("View logs","Ver logs"),COL_ELEVATED,COL_TEXT_BRIGHT);\n        setting_button(SA_DIAG_CLEAR,cx+(cw+10)/2,322,(cw-10)/2,48,')
s=s.replace('if(s_settings_page==9){\n        ui_text_wrapped','''if(s_settings_page==9){
        if(vf_log_view){char tail[2048]={0};vf_log_tail(tail,sizeof tail);setting_button(SA_LOG_VIEW,cx,80,cw,38,TR("Close logs","Fechar logs"),COL_ELEVATED,COL_TEXT_BRIGHT);char *lines[16];int count=0;char *p=tail,*end;while((end=strchr(p,'\\n'))){*end=0;if(count==16){memmove(lines,lines+1,15*sizeof *lines);count--;}lines[count++]=p;p=end+1;}for(int i=0;i<count;i++)ui_text_clip(cx,128+i*23,FS_TINY,COL_TEXT_MUTED,lines[i],cw);return;}
        ui_text_wrapped''')
assert 'TR("About","Sobre")' in s and 's_settings_page==10' in s
p.write_text(s)

# VitaSDK exposes the real route selection API. Auto restores the route seen at startup.
p=root/'model/settings.c'
s=p.read_text()
a=s.index('int settings_apply_mic_source(void){')
b=s.index('\n}',a)+2
s=s[:a]+'''extern int sceAudioInGetInput(void);
int settings_apply_mic_source(void){
    static int initial=-2;
    if(initial==-2)initial=sceAudioInGetInput();
    int v=g_settings.mic_source;
    if(!v)return initial>=0?sceAudioInSelectInput(initial):0;
    return sceAudioInSelectInput(v==1?0:1);
}'''+s[b:]
p.write_text(s)
p=root/'ui/browser.c'
s=p.read_text().replace('g_settings.mic_source=old==1?2:1;','g_settings.mic_source=(old+1)%3;')
s=s.replace('TR("Echo cancel: on","Cancelar eco: ligado")','TR("Adaptive echo reduction: on","Redução adaptativa de eco: ligada")').replace('TR("Echo cancel: off","Cancelar eco: desligado")','TR("Adaptive echo reduction: off","Redução adaptativa de eco: desligada")')
# Align hit rectangles with the smaller navigation row height.
s=s.replace('SETTINGS_NAV_W-16,48,9,COL_SELECTED','SETTINGS_NAV_W-16,SETTINGS_NAV_STEP,9,COL_SELECTED')
p.write_text(s)

# Publisher-authenticated release checking, cancel and explicit restart action.
p=root/'ui/browser.c'
s=p.read_text()
s='#include "update/updater.h"\n'+s
s=s.replace('SA_DIAG_CLEAR,SA_LOG_VIEW };','SA_DIAG_CLEAR,SA_LOG_VIEW,SA_UPDATE_CHECK,SA_UPDATE_CANCEL,SA_UPDATE_APPLY };')
s=s.replace('static int vf_log_view;','static int vf_log_view,vf_update_restart;\nint vf_browser_update_relaunch(void){int r=vf_update_restart;vf_update_restart=0;return r;}')
s=s.replace('if(id==SA_LOG_VIEW){vf_log_view=!vf_log_view;return;}','''if(id==SA_LOG_VIEW){vf_log_view=!vf_log_view;return;}
    if(id==SA_UPDATE_CHECK){update_start(s_cacert);return;}
    if(id==SA_UPDATE_CANCEL){update_cancel();return;}
    if(id==SA_UPDATE_APPLY){if(voice_active()||browser_video_modal_active()){set_toast(TR("Finish the current call or transfer first","Encerre a chamada ou transferencia primeiro"));return;}if(vf_update_request_apply())vf_update_restart=1;else set_toast(TR("No verified update ready","Nenhuma atualizacao verificada pronta"));return;}''')
s=s.replace('ui_text_clip(cx,345,FS_SMALL,COL_TEXT_MUTED,vf_log_build(),cw);','''ui_text_clip(cx,329,FS_TINY,COL_TEXT_MUTED,vf_log_build(),cw);
        int pct=0;update_state us=update_poll(&pct);char info[128];snprintf(info,sizeof info,"%s | %d%%",vf_update_status(us),pct);
        ui_text_clip(cx,360,FS_SMALL,COL_TEXT_BRIGHT,info,cw);
        if(us==UP_DOWNLOADING){ui_rounded_rect(cx,392,cw,8,4,COL_ELEVATED);if(pct>0)ui_rounded_rect(cx,392,cw*pct/100,8,4,COL_BLURPLE);}
        int half=(cw-10)/2;
        setting_button(SA_UPDATE_CHECK,cx,414,half,42,TR("Check updates","Verificar atualizacoes"),COL_BLURPLE,COL_WHITE);
        setting_button(SA_UPDATE_CANCEL,cx+half+10,414,half,42,TR("Cancel","Cancelar"),COL_ELEVATED,COL_TEXT_BRIGHT);
        if(us==UP_READY)setting_button(SA_UPDATE_APPLY,cx,466,cw,42,TR("Apply verified update and restart","Aplicar atualizacao e reiniciar"),COL_BLURPLE,COL_WHITE);
        else if(us==UP_MANUAL)ui_text_clip(cx,470,FS_SMALL,COL_TEXT_MUTED,"ux0:data/VitaFlux/updates/",cw);''')
assert 'SA_UPDATE_APPLY' in s and 'vf_update_status(us)' in s
p.write_text(s)

# Reflect local capture activity on the self avatar and avoid disk reads at 60 FPS.
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('t->speaking=!t->muted&&!t->local_muted&&voice_peer_speaking(t->id);','t->speaking=!t->muted&&!t->local_muted&&(t->self?voice_audio_local_speaking():voice_peer_speaking(t->id));')
s=s.replace('char tail[2048]={0};vf_log_tail(tail,sizeof tail);','static char cached[2048];static unsigned long long refreshed;unsigned long long now=now_ms();if(!refreshed||now-refreshed>=500){vf_log_tail(cached,sizeof cached);refreshed=now;}char tail[2048];memcpy(tail,cached,sizeof tail);')
p.write_text(s)

# 01.29: show the cached voice membership of channels before joining, not only
# the active call. Bound refresh frequency and keep row identity with the cache.
p=root/'ui/browser.c'
s=p.read_text()
old='''static voice_peer sidebar_voice_peers[12];
static int sidebar_voice_n;
static char sidebar_voice_id[24];
static void sidebar_voice_snapshot(void){
    sidebar_voice_n=0;sidebar_voice_id[0]=0;
    if(!voice_active())return;
    snprintf(sidebar_voice_id,sizeof sidebar_voice_id,"%s",voice_channel_id());
    if(!sidebar_voice_id[0])return;
    sidebar_voice_n=voice_peers(sidebar_voice_id,sidebar_voice_peers,12);
}
static int sidebar_voice_row(int r,bool home){return !home&&!s_rows[r].is_cat&&s_rows[r].ch->type==CH_VOICE&&sidebar_voice_id[0]&&!strcmp(s_rows[r].ch->id,sidebar_voice_id);}'''
new='''static struct {char id[24];int n;voice_peer peers[12];} sidebar_voice[MAX_CHANNELS+64];
static unsigned long long sidebar_voice_at;
static int sidebar_voice_rows;
static void sidebar_voice_snapshot(void){
    unsigned long long t=now_ms();int refresh=!sidebar_voice_at||t-sidebar_voice_at>=250||sidebar_voice_rows!=s_row_count;
    for(int r=0;r<s_row_count;r++){
        const char *id=(!s_rows[r].is_cat&&s_rows[r].ch&&s_rows[r].ch->type==CH_VOICE)?s_rows[r].ch->id:"";
        if(strcmp(sidebar_voice[r].id,id))refresh=1;
    }
    if(!refresh)return;
    sidebar_voice_at=t;sidebar_voice_rows=s_row_count;
    for(int r=0;r<s_row_count;r++){
        const char *id=(!s_rows[r].is_cat&&s_rows[r].ch&&s_rows[r].ch->type==CH_VOICE)?s_rows[r].ch->id:"";
        snprintf(sidebar_voice[r].id,sizeof sidebar_voice[r].id,"%s",id);
        sidebar_voice[r].n=*id?voice_peers(id,sidebar_voice[r].peers,12):0;
    }
}
static int sidebar_voice_row(int r,bool home){return !home&&r>=0&&r<sidebar_voice_rows&&!s_rows[r].is_cat&&s_rows[r].ch&&s_rows[r].ch->type==CH_VOICE&&sidebar_voice[r].id[0]&&!strcmp(s_rows[r].ch->id,sidebar_voice[r].id)&&(sidebar_voice[r].n>0||!strcmp(voice_channel_id(),sidebar_voice[r].id));}'''
# now_ms is defined elsewhere in the inherited file; forward declare only if needed.
assert old in s
s=s.replace(old,new,1)
s=s.replace('sidebar_voice_n*32','sidebar_voice[r].n*32')
s=s.replace('for(int i=0;i<sidebar_voice_n;i++)','for(int i=0;i<sidebar_voice[r].n;i++)')
s=s.replace('voice_peer *p=&sidebar_voice_peers[i]','voice_peer *p=&sidebar_voice[r].peers[i]')
old='''                unsigned c=voice_media_ready()?COL_GREEN:COL_TEXT_MUTED;
                pi_draw(PI_SPEAKER_HIGH,SIDE_X+24,y+24,23,c);
                unsigned sec=voice_elapsed_seconds();char dur[20];
                if(!voice_clock_started())snprintf(dur,sizeof dur,"--:--");else if(sec>=3600)snprintf(dur,sizeof dur,"%u:%02u:%02u",sec/3600,(sec/60)%60,sec%60);else snprintf(dur,sizeof dur,"%02u:%02u",sec/60,sec%60);'''
new='''                int joined=!strcmp(voice_channel_id(),row->ch->id);
                unsigned c=joined&&voice_media_ready()?COL_GREEN:COL_TEXT_MUTED;
                pi_draw(PI_SPEAKER_HIGH,SIDE_X+24,y+24,23,c);
                unsigned sec=voice_elapsed_seconds();char dur[20];
                if(!joined)snprintf(dur,sizeof dur,"%d",sidebar_voice[r].n);
                else if(!voice_clock_started())snprintf(dur,sizeof dur,"--:--");else if(sec>=3600)snprintf(dur,sizeof dur,"%u:%02u:%02u",sec/3600,(sec/60)%60,sec%60);else snprintf(dur,sizeof dur,"%02u:%02u",sec/60,sec%60);'''
assert old in s
s=s.replace(old,new,1)
s=s.replace('int speaking=!p->muted&&!local_muted&&voice_peer_speaking(p->id);','int speaking=joined&&!p->muted&&!local_muted&&voice_peer_speaking(p->id);',1)
assert 'sidebar_voice_n' not in s and 'sidebar_voice_peers' not in s
p.write_text(s)

# 01.30: call camera control opens the actual experimental video viewer.
p=root/'ui/browser.c'
s='#include "native_video.h"\n'+p.read_text()
old='else if(id==2){s_call_hang_armed=0;set_toast(TR("Local camera preview (no transmission)","Prévia local da câmera (sem transmissão)"));camera_preview_lab();}'
assert old in s
s=s.replace(old,'else if(id==2){s_call_hang_armed=0;if(voice_media_ready())vf_video_modal();else set_toast(TR("Connect to a call first","Conecte-se a uma chamada primeiro"));}')
s=s.replace('TR("Camera lab (local)","Câmera (teste local)")','TR("Live video / camera","Vídeo ao vivo / câmera")')
p.write_text(s)

# 01.32: static camera badges and direct participant selection in expanded call.
p=root/'ui/browser.c'
s=p.read_text()
old='''        call_avatar_tile(&tiles[i],left+w/2,top+(large?94:32),rr,w-8,1);
        if(s_call_hit[i][0]){'''
new='''        call_avatar_tile(&tiles[i],left+w/2,top+(large?94:32),rr,w-8,1);
        if(vf_video_user_on(tiles[i].id)||(tiles[i].self&&vf_video_camera_active())){
            ui_rounded_rect(left+6,top+5,36,26,6,COL_GREEN);
            ui_text_bold_clip(left+10,top+10,FS_TINY,COL_WHITE,"CAM",30);
        }
        if(s_call_hit[i][0]){'''
assert old in s
s=s.replace(old,new,1)
old='''                    if(s_call_hit[i][0]&&g[2]>0&&y>=g[1]-8&&y<g[1]+g[3]+8){
                        int gain=(x-g[0])*200/g[2];voice_peer_set_volume(s_call_hit[i],gain);
                    }'''
new='''                    if(s_call_hit[i][0]&&g[2]>0&&y>=g[1]-8&&y<g[1]+g[3]+8){
                        int gain=(x-g[0])*200/g[2];voice_peer_set_volume(s_call_hit[i],gain);
                    }else if(s_call_hit[i][0]&&vf_video_user_on(s_call_hit[i])&&voice_media_ready()){
                        vf_video_modal_user(s_call_hit[i]);
                    }'''
assert old in s
s=s.replace(old,new,1)
old='''                call_toggle_peer_mute(s_call_sel);
            }
        }
        return;'''
new='''                if(vf_video_user_on(s_call_hit[s_call_sel])&&voice_media_ready())vf_video_modal_user(s_call_hit[s_call_sel]);
                else call_toggle_peer_mute(s_call_sel);
            }
        }
        return;'''
assert old in s
s=s.replace(old,new,1)
s=s.replace('D-pad: select | X: mute user | L/R: volume | START: controls','D-pad: select | X: watch/mute | L/R: volume | START: controls').replace('Direcional: selecionar | X: silenciar usuário | L/R: volume | START: controles','Direcional: selecionar | X: assistir/silenciar | L/R: volume | START: controles')
p.write_text(s)

# 01.33: use the existing attachment-menu slot for real Fluxer expression APIs, not unsupported polls.
p=root/'ui/browser.c'
s='#include "flux_expressions.h"\n'+p.read_text()
old='else if(i==3)attach_poll();'
assert old in s
s=s.replace(old,'else if(i==3)vf_expression_modal(s_open_ch.id,s_open_gid);',1)
s=s.replace('TR("Create poll","Criar enquete")','TR("GIFs / stickers","GIFs / stickers")')
p.write_text(s)

# 01.34 — Fluxer visual parity. Only two community actions.
p=root/'ui/browser.c'
s='#include "visual_meta.h"\n'+p.read_text()
s=s.replace('https://fluxerusercontent.com/channel-icons/','https://fluxerusercontent.com/icons/').replace('?size=64','?size=128')
# Official avatar hashes use static hash (strip a_ for static PNG).
# Use bounded official default textures, shared by all users.
old='static void draw_avatar(int cx, int cy, int r, const char *url,\n                        const char *fallback_name, unsigned bg)\n{'
assert old in s
s=s.replace(old,'''static vita2d_texture *vf_default_avatars[6];
static int vf_avatar_tried[6];
static unsigned vf_avatar_index(const char *key){
    if(key&&*key){const char *p=strstr(key,"/avatars/");if(p){p+=9;if(*p>='0'&&*p<='9')return (unsigned)(strtoull(p,NULL,10)%6);}
    p=strstr(key,"/icons/");if(p){p+=7;if(*p>='0'&&*p<='9')return (unsigned)(strtoull(p,NULL,10)%6);}}
    unsigned h=2166136261u;for(const unsigned char *p=(const unsigned char*)(key?key:"");*p;p++)h=(h^*p)*16777619u;return h%6;
}
static void vf_draw_default_avatar(int cx,int cy,int r,const char *key,unsigned bg){
    unsigned k=vf_avatar_index(key);
    if(!vf_avatar_tried[k]){char path[64];vf_avatar_tried[k]=1;snprintf(path,sizeof path,"app0:data/avatars/%u.png",k);vf_default_avatars[k]=vita2d_load_PNG_file(path);}
    vita2d_texture *t=vf_default_avatars[k];
    if(t){float w=vita2d_texture_get_width(t),h=vita2d_texture_get_height(t);if(w>0&&h>0){vita2d_draw_texture_scale(t,cx-r,cy-r,2.f*r/w,2.f*r/h);return;}}
    ui_avatar_placeholder(cx,cy,r,key,bg);
}
static void draw_avatar(int cx, int cy, int r, const char *url,
                        const char *fallback_name, unsigned bg)
{''',1)
s=s.replace('if (!t) { ui_avatar_placeholder(cx, cy, r, fallback_name, bg); return; }','if (!t) { vf_draw_default_avatar(cx,cy,r,(url&&url[0])?url:fallback_name,bg); return; }',1)
s=s.replace('else snprintf(url,256,"https://fluxerusercontent.com/embed/avatars/%u.png",(unsigned)((strtoull(id,NULL,10)>>22)%6));','else snprintf(url,256,"vf-default:%s",id);')
s=s.replace('vita2d_texture *t = (url && url[0]) ? icon_shaped(url, 0) : NULL;','vita2d_texture *t = (url && url[0] && strncmp(url,"vf-default:",11)) ? icon_shaped(url, 0) : NULL;')
s=s.replace('if(key&&*key){const char *p=strstr(key,"/avatars/");','if(key&&*key){if(!strncmp(key,"vf-default:",11))return (unsigned)(strtoull(key+11,NULL,10)%6);const char *p=strstr(key,"/avatars/");')
# Default avatar for direct and group conversation, plus presence badge.
old='draw_avatar(SIDE_X + 30, y + rowh / 2, 20, durl, row->ch->name, COL_BLURPLE);'
assert old in s
s=s.replace(old,'''if(!durl[0])snprintf(durl,sizeof durl,"vf-default:%s",row->ch->recipient_id[0]?row->ch->recipient_id:row->ch->id);
                draw_avatar(SIDE_X + 30, y + rowh / 2, 20, durl, row->ch->name, COL_BLURPLE);
                if(row->ch->type==CH_DM&&row->ch->recipient_id[0]){store_lock();int st=store_member_status(row->ch->recipient_id);store_unlock();draw_status_dot(SIDE_X+44,y+rowh/2+14,st,sel?COL_SELECTED:COL_SIDEBAR);}''',1)
s=s.replace('vita2d_draw_fill_circle(cx, cy, 5, ring);\n    vita2d_draw_fill_circle(cx, cy, 3, dot);','''vita2d_draw_fill_circle(cx,cy,8,ring);
    vita2d_draw_fill_circle(cx,cy,6,dot);
    if(status==0)vita2d_draw_fill_circle(cx,cy,3,ring);
    else if(status==2)vita2d_draw_fill_circle(cx+3,cy-3,4,ring);
    else if(status==3)ui_rounded_rect(cx-4,cy-1,8,2,1,ring);''',1)
s=s.replace('ui_text_bold_clip(cx+146,cy+120,FS_TITLE,COL_TEXT_BRIGHT,s_prof_name,cw-180);','''int bot=vf_visual_bot(s_prof_id);
    ui_text_bold_clip(cx+146,cy+120,FS_TITLE,COL_TEXT_BRIGHT,s_prof_name,cw-180-(bot?60:0));
    if(bot){int bx=cx+146+ui_text_bold_w(FS_TITLE,s_prof_name)+10;if(bx>cx+cw-76)bx=cx+cw-76;ui_rounded_rect(bx,cy+120,50,26,6,COL_BLURPLE);ui_text_bold(bx+7,cy+124,FS_SMALL,COL_WHITE,"BOT");}''',1)
s=s.replace('if(s_prof_avatar[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",s_prof_id,s_prof_avatar);','if(s_prof_avatar[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",s_prof_id,s_prof_avatar);else snprintf(url,sizeof url,"vf-default:%s",s_prof_id);')
# Locks for permission-restricted channels; occupancy from actual cached roster.
s=s.replace('pi_draw(PI_SPEAKER_HIGH,SIDE_X+24,y+24,23,c);','pi_draw(vf_visual_locked(row->ch->id)?PI_LOCK_KEY:PI_SPEAKER_HIGH,SIDE_X+24,y+24,23,c);')
s=s.replace('if(!joined)snprintf(dur,sizeof dur,"%d",sidebar_voice[r].n);','if(!joined){int lim=vf_visual_limit(row->ch->id);if(lim)snprintf(dur,sizeof dur,"%02d/%02d",sidebar_voice[r].n,lim);else snprintf(dur,sizeof dur,"%02d",sidebar_voice[r].n);}')
s=s.replace('ty==CH_VOICE?PI_SPEAKER_HIGH:','ty==CH_VOICE?(vf_visual_locked(row->ch->id)?PI_LOCK_KEY:PI_SPEAKER_HIGH):',1)
old='pi_draw(channel_icon,SIDE_X+21,y+rowh/2,18,ccol);'
s=s.replace(old,old+'''if(ty==CH_VOICE){char count[16];int lim=vf_visual_limit(row->ch->id);if(lim){snprintf(count,sizeof count,"00/%02d",lim);ui_text_clip(SIDE_X+SIDE_W-60,y+14,FS_TINY,COL_TEXT_MUTED,count,56);}}''')
s=s.replace('row->ch->name, SIDE_W - 66);','row->ch->name, SIDE_W - (ty==CH_VOICE&&vf_visual_limit(row->ch->id)?120:66));')
old='ui_text_clip(SIDE_X+79,py+6,FS_SMALL,speaking?COL_GREEN:COL_TEXT_MUTED,name,SIDE_W-108);'
assert old in s
s=s.replace(old,'''ui_text_clip(SIDE_X+79,py+6,FS_SMALL,speaking?COL_GREEN:COL_TEXT_MUTED,name,SIDE_W-(p->streaming?154:108));
                    if(p->streaming){ui_rounded_rect(SIDE_X+SIDE_W-65,py+6,60,20,10,COL_RED);ui_text_bold_clip(SIDE_X+SIDE_W-60,py+8,FS_TINY,COL_WHITE,TR("LIVE","AO VIVO"),54);}''',1)
s=s.replace('if(local_muted)pi_draw(PI_SPEAKER_SLASH,SIDE_X+SIDE_W-17,py+16,17,COL_RED);','if(!p->streaming&&local_muted)pi_draw(PI_SPEAKER_SLASH,SIDE_X+SIDE_W-17,py+16,17,COL_RED);')
s=s.replace('else if(p->muted)pi_draw(p->deafened?PI_HEADPHONES_SLASH:PI_MICROPHONE_SLASH,SIDE_X+SIDE_W-17,py+16,17,COL_TEXT_MUTED);','else if(!p->streaming&&p->muted)pi_draw(p->deafened?PI_HEADPHONES_SLASH:PI_MICROPHONE_SLASH,SIDE_X+SIDE_W-17,py+16,17,COL_TEXT_MUTED);')
s=s.replace('if(vf_video_user_on(tiles[i].id)||(tiles[i].self&&vf_video_camera_active())){','if(tiles[i].streaming){ui_rounded_rect(left+6,top+5,70,26,10,COL_RED);ui_text_bold_clip(left+12,top+10,FS_TINY,COL_WHITE,TR("LIVE","AO VIVO"),62);}\n        else if(vf_video_user_on(tiles[i].id)||(tiles[i].self&&vf_video_camera_active())){')
# Community modal touch/controller: no Discord template import; no folder actions in this modal.
s=s.replace('s_as_folder_r[3][4];  // modal button hit rects','s_as_folder_r[3][4],s_as_close_r[4];  // modal button hit rects')
s=s.replace('int *r[]={s_as_create_r,s_as_join_r,s_as_folder_r[0],s_as_folder_r[1],s_as_folder_r[2]};if(modal_rects(1,r,5,pressed))','int *r[]={s_as_create_r,s_as_join_r,s_as_close_r};if(modal_rects(1,r,3,pressed))')
s=s.replace('else if(IN_R4(s_as_folder_r[0])){s_addserver_open=0;folder_edit_local(0);}\n            else if(IN_R4(s_as_folder_r[1])){s_addserver_open=0;folder_edit_local(1);}\n            else if(IN_R4(s_as_folder_r[2])){s_addserver_open=0;folder_edit_local(2);}','else if(IN_R4(s_as_close_r)){s_addserver_open=0;}')
a=s.index('static void draw_addserver(void)\n{');b=s.index('// Mention picker:',a)
s=s[:a]+'''static void draw_addserver(void)
{
    if(!s_addserver_open)return;
    ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,0xB0));
    int cw=760,ch=310,cx=(SCREEN_W-cw)/2,cy=(SCREEN_H-ch)/2;
    ui_rounded_rect(cx,cy,cw,ch,14,COL_ELEVATED);
    ui_rounded_rect(cx+1,cy+1,cw-2,ch-2,13,COL_CHAT);
    ui_text_bold_clip(cx+24,cy+20,FS_TITLE,COL_TEXT_BRIGHT,TR("Add a community","Adicionar uma comunidade"),cw-90);
    ui_text_clip(cx+24,cy+66,FS_BODY,COL_TEXT_MUTED,TR("Create a community or join an existing one.","Crie uma nova comunidade ou entre em uma existente."),cw-48);
    s_as_close_r[0]=cx+cw-56;s_as_close_r[1]=cy+12;s_as_close_r[2]=44;s_as_close_r[3]=44;
    pi_draw(PI_X,cx+cw-34,cy+34,27,COL_TEXT_MUTED);
    int *rects[]={s_as_create_r,s_as_join_r};const char *labels[]={TR("Create community","Criar comunidade"),TR("Join community","Entrar na comunidade")};
    for(int i=0;i<2;i++){int w=(cw-66)/2,x=cx+24+i*(w+18),y=cy+112;ui_rounded_rect(x,y,w,168,12,COL_ELEVATED);ui_rounded_rect(x+1,y+1,w-2,166,11,COL_CHAT);
      vita2d_draw_fill_circle(x+w/2,y+57,34,COL_BLURPLE);pi_draw(i?PI_LINK:PI_HOUSE,x+w/2,y+57,30,COL_WHITE);
      int tw=ui_text_bold_w(FS_BODY,labels[i]);ui_text_bold_clip(x+(w-tw)/2,y+109,FS_BODY,COL_TEXT_BRIGHT,labels[i],w-16);
      rects[i][0]=x;rects[i][1]=y;rects[i][2]=w;rects[i][3]=168;}
    int *focus[]={s_as_create_r,s_as_join_r,s_as_close_r};modal_outline(1,focus,3);
}

'''+s[b:]
# Keep the existing conversation history mechanics; type 3 is drawn as a system row.
old='if (msgs[i].type == 7)\n                    snprintf(line, sizeof(line), "%s joined the server", msgs[i].author);'
assert old in s
s=s.replace(old,'''if(msgs[i].type==3){char date[40]="";SceDateTime dt;if(settings_local_iso(msgs[i].timestamp,&dt))snprintf(date,sizeof date,"%02d/%02d/%04d %02d:%02d",dt.day,dt.month,dt.year,dt.hour,dt.minute);
                    pi_draw(PI_PHONE,txt_x-20,y+12,18,COL_GREEN);snprintf(line,sizeof line,"%s %s",msgs[i].author,msgs[i].content);
                    int dw=ui_text_w(FS_TINY,date);ui_text_clip(txt_x,y+2,FS_SMALL,COL_TEXT_MUTED,line,tw-dw-12);ui_text_clip(txt_x+tw-dw,y+5,FS_TINY,COL_TEXT_MUTED,date,dw);line[0]=0;
                }else if (msgs[i].type == 7)
                    snprintf(line, sizeof(line), "%s joined the server", msgs[i].author);''')
# Preserve existing emoji-aware mixed-font drawing and avoid 64px CDN paths.
p.write_text(s)

# Fix mixed glyph measurement and UTF-8/emoji truncation for all clipped labels.
p=root/'ui/ui.c'
s=p.read_text()
a=s.index('static void clip_to_width(');b=s.index('static unsigned ui_strhash',a)
s=s[:a]+'''static void clip_to_width(vita2d_font *f,int size,const char *s,int max_w,char *out,size_t cap)
{
    if(!cap)return;out[0]=0;if(!f||!s||max_w<=0)return;
    if(strlen(s)<cap&&draw_mixed(f,0,0,size,0,s,0)<=max_w){snprintf(out,cap,"%s",s);return;}
    if(cap<4||draw_mixed(f,0,0,size,0,"...",0)>max_w)return;
    const char *p=s;size_t best=0;
    while(*p){
        const char *next=p;unsigned cp=utf8_next(&next);
        if(is_emoji_start(cp,utf8_peek(next))){unsigned cps[16];int n;bool zwj;emoji_cluster(&next,cp,cps,16,&n,&zwj);}
        size_t len=next-s;if(len+4>cap||len+4>256)break;
        char tmp[256];memcpy(tmp,s,len);memcpy(tmp+len,"...",4);
        if(draw_mixed(f,0,0,size,0,tmp,0)>max_w)break;
        best=len;p=next;
    }
    memcpy(out,s,best);memcpy(out+best,"...",4);
}

'''+s[b:]
p.write_text(s)
p=root/'ui/browser.c'
s=p.read_text()
old='#define MSG_IS_SYSTEM(m) ((m).type == 7 ||'
assert old in s
s=s.replace(old,'#define MSG_IS_SYSTEM(m) ((m).type == 3 || (m).type == 7 ||',1)
# Give DM/group call panel an explicit privacy lock; no implied end-to-end encryption.
old='ui_text_bold_clip(24,18,FS_TITLE,COL_TEXT_BRIGHT,name,660);'
assert old in s
s=s.replace(old,'''store_lock();channel *callch=store_find_channel(voice_channel_id());int private_call=callch&&(callch->type==CH_DM||callch->type==CH_GROUP_DM);store_unlock();
    if(private_call)pi_draw(PI_LOCK_KEY,34,32,22,COL_TEXT_BRIGHT);
    ui_text_bold_clip(private_call?52:24,18,FS_TITLE,COL_TEXT_BRIGHT,name,private_call?632:660);''',1)
# The drawer includes server folders as before, but no extra options in the add-community dialog.
s=s.replace('vf_draw_home_brand(hy,home_sel?COL_BLURPLE:COL_ELEVATED);','pi_draw(PI_CHAT_TEARDROP_TEXT,RAIL_W/2,hy,30,COL_WHITE);')
# Correct animated avatar hashes when drawing a still preview. Only mutate local URL buffer.
old='vita2d_texture *t = (url && url[0] && strncmp(url,"vf-default:",11)) ? icon_shaped(url, 0) : NULL;'
assert old in s
s=s.replace(old,'''char static_url[768];if(url&&strlen(url)<sizeof static_url&&strstr(url,"/a_")&&strstr(url,".png")){snprintf(static_url,sizeof static_url,"%s",url);char *anim=strstr(static_url,"/a_");memmove(anim+1,anim+3,strlen(anim+3)+1);url=static_url;}
    vita2d_texture *t = (url && url[0] && strncmp(url,"vf-default:",11)) ? icon_shaped(url, 0) : NULL;''',1)
p.write_text(s)

# 01.35: use one icon URL builder for DM/group/channel cards.
p=root/'ui/browser.c'
s=p.read_text()
a=s.index('static void draw_avatar(int cx, int cy, int r, const char *url,')
s=s[:a]+'''static void vf_channel_avatar_url(const channel *c,char url[256]){
    url[0]=0;if(!c)return;
    const char *id=c->type==CH_DM?c->recipient_id:c->id;
    if(c->avatar[0]&&id[0]){
        const char *hash=c->avatar;if(hash[0]=='a'&&hash[1]=='_')hash+=2;
        snprintf(url,256,"https://fluxerusercontent.com/%s/%s/%s.webp?size=128",c->type==CH_DM?"avatars":"icons",id,hash);
    }else if(id[0])snprintf(url,256,"vf-default:%s",id);
}
'''+s[a:]
a=s.index('                char durl[256] = "";');b=s.index('                draw_avatar(SIDE_X + 30',a)
s=s[:a]+'                char durl[256];vf_channel_avatar_url(row->ch,durl);\n'+s[b:]
s=s.replace('char u[256]="";if(c->recipient_id[0]&&c->avatar[0])snprintf(u,sizeof u,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",c->recipient_id,c->avatar);','char u[256];vf_channel_avatar_url(c,u);')
s=s.replace('if(c->recipient_id[0]&&c->avatar[0])snprintf(u,sizeof u,"https://fluxerusercontent.com/avatars/%s/%s.png?size=128",c->recipient_id,c->avatar);','vf_channel_avatar_url(c,u);')
import re
s=re.sub(r'(https://fluxerusercontent\.com/(?:avatars|icons)/%s/%s)\.png',r'\1.webp',s)
s=s.replace('strstr(url,".png")','(strstr(url,".png")||strstr(url,".webp"))')
old='vita2d_texture *t = (url && url[0]) ? icon_shaped(url, 1) : NULL;'
assert old in s
s=s.replace(old,'''char still[768];if(url&&strlen(url)<sizeof still&&strstr(url,"/a_")){snprintf(still,sizeof still,"%s",url);char *a=strstr(still,"/a_");memmove(a+1,a+3,strlen(a+3)+1);url=still;}
    vita2d_texture *t = (url && url[0]) ? icon_shaped(url, 1) : NULL;''',1)
s=s.replace('pi_draw(channel_icon,SIDE_X+21,y+rowh/2,18,ccol);','if(row->ch->avatar[0]&&ty!=CH_VOICE){char u[256];vf_channel_avatar_url(row->ch,u);draw_avatar(SIDE_X+21,y+rowh/2,12,u,row->ch->name,COL_BLURPLE);}else pi_draw(channel_icon,SIDE_X+21,y+rowh/2,18,ccol);')
# Mark-read icon must fit within its hitbox.
s=s.replace('int bw = 84, bx = SIDE_X + SIDE_W - bw - 8, by = 11, bh = 22;','int bw = 30, bx = SIDE_X + SIDE_W - bw - 8, by = 10, bh = 28;')
s=s.replace('ui_text(bx + 8, by + 4, FS_TINY, COL_TEXT_BRIGHT, TR("\\xE2\\x9C\\x93 Mark Read","Marcar lido"));','ui_text_bold(bx+8,by+5,FS_SMALL,COL_TEXT_BRIGHT,"\\xE2\\x9C\\x93");')
# Display only: preserve raw mention markup for sending/editing.
a=s.index('static void draw_messages(void)\n{')
s=s[:a]+'''static void vf_display_mentions(const char *raw,char *out,size_t cap){
    size_t n=0;if(!cap)return;out[0]=0;
    for(const char *p=raw;*p&&n+1<cap;){
        if(p[0]=='<'&&(p[1]=='@'||p[1]=='#')){
            const char *q=p+2;int role=p[1]=='@'&&*q=='&';
            if(role||*q=='!')q++;
            const char *e=q;while(*e>='0'&&*e<='9'&&e-q<23)e++;
            if(e>q&&*e=='>'){
                char id[24],label[96]="",nick[80]="",av[40]="";
                memcpy(id,q,e-q);id[e-q]=0;
                if(p[1]=='#'){channel *c=store_find_channel(id);snprintf(label,sizeof label,"#%s",c?c->name:TR("channel","canal"));}
                else if(role){const char *r=store_role_name(id);snprintf(label,sizeof label,"@%s",r&&*r?r:TR("role","cargo"));}
                else{if(!vf_visual_name(id,nick))store_user_identity(id,nick,av);snprintf(label,sizeof label,"@%s",nick[0]?nick:TR("user","usuário"));}
                size_t len=strlen(label);if(n+len+2>=cap)break;
                out[n++]=1;memcpy(out+n,label,len);n+=len;out[n++]=2;p=e+1;continue;
            }
        }
        unsigned char ch=(unsigned char)*p;size_t len=ch<128?1:(ch&224)==192?2:(ch&240)==224?3:(ch&248)==240?4:1;
        if(n+len>=cap||strlen(p)<len)break;
        memcpy(out+n,p,len);n+=len;p+=len;
    }out[n]=0;
}
'''+s[a:]
s=s.replace('static unsigned s_bh_rev = 0xFFFFFFFFu;','static unsigned s_bh_rev = 0xFFFFFFFFu,s_bh_names;')
s=s.replace('bool changed = (rev != s_bh_rev) ||','unsigned names_rev=vf_visual_name_revision();\n    bool changed = (names_rev!=s_bh_names) || (rev != s_bh_rev) ||')
s=s.replace('int wrap = msgs[i].content[0]\n                       ? ui_richtext_height(FS_BODY, msgs[i].content, tw, line_h) : 0;','char display[3072];vf_display_mentions(msgs[i].content,display,sizeof display);\n            int wrap = display[0] ? ui_richtext_height(FS_BODY,display,tw,line_h) : 0;')
s=s.replace('s_bh_rev = rev;','s_bh_rev = rev;s_bh_names=names_rev;')
s=s.replace('ui_richtext_draw(txt_x, cy, FS_BODY, COL_TEXT, msgs[i].content, tw, line_h);','char display[3072];vf_display_mentions(msgs[i].content,display,sizeof display);\n                    ui_richtext_draw(txt_x, cy, FS_BODY, COL_TEXT,display,tw,line_h);')
# Call history: distinguish missed calls from connected/ongoing, make author bold.
s=s.replace('pi_draw(PI_PHONE,txt_x-20,y+12,18,COL_GREEN);snprintf(line,sizeof line,"%s %s",msgs[i].author,msgs[i].content);','int missed=msgs[i].call_ended&&msgs[i].call_participants_known&&!msgs[i].call_me_participated&&strcmp(msgs[i].author_id,store_me_id());pi_draw(PI_PHONE,txt_x-20,y+12,18,missed?COL_RED:COL_GREEN);snprintf(line,sizeof line,"%s %s",msgs[i].author,msgs[i].content);')
s=s.replace('ui_text_clip(txt_x,y+2,FS_SMALL,COL_TEXT_MUTED,line,tw-dw-12);','int aw=ui_text_bold_w(FS_SMALL,msgs[i].author);if(aw>tw/3)aw=tw/3;ui_text_bold_clip(txt_x,y+2,FS_SMALL,COL_TEXT_BRIGHT,msgs[i].author,aw);ui_text_clip(txt_x+aw+6,y+2,FS_SMALL,COL_TEXT_MUTED,msgs[i].content,tw-dw-aw-18);')
p.write_text(s)


# Profile editing: real Fluxer REST endpoints, not local-only cosmetics.
p=root/'ui/browser.c'
s=p.read_text()
def profile_replace(old,new):
    global s
    if s.count(old)!=1: raise SystemExit('profile UI anchor mismatch: '+old[:90])
    s=s.replace(old,new,1)
profile_replace('static char     s_me_bio[256];','static char     s_me_bio[256];\nstatic int vf_accent_preview=-1;')
profile_replace('static void settings_action(int id,int x,int tap){',r'''extern int vf_profile_accent(int color);
extern int vf_profile_banner(const char *path);
enum { VF_SA_ACCENT_HEX=1001,VF_SA_ACCENT_PALETTE,VF_SA_ACCENT_SAVE,VF_SA_BANNER };
static int vf_hex_color(const char *p){
    if(*p=='#')p++;
    if(strlen(p)!=6)return -1;
    int n=0;
    for(int i=0;i<6;i++){int c=(unsigned char)p[i],v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(v<0)return -1;n=n*16+v;}
    return n;
}
static void vf_profile_action(int id){
    if(s_me_loading){set_toast(TR("Profile loading","Carregando perfil"));return;}
    if(id==VF_SA_ACCENT_HEX){
        char in[16],out[16];snprintf(in,sizeof in,"#%06X",(unsigned)(vf_accent_preview<0?s_me_accent:(unsigned)vf_accent_preview)&0xffffffu);
        if(ime_get_text(TR("Accent colour (HEX)","Cor de destaque (HEX)"),in,out,sizeof out)){
            int v=vf_hex_color(out);if(v<0){set_toast(TR("Use six HEX digits","Use seis dígitos HEX"));return;}vf_accent_preview=v;
        }
    }else if(id==VF_SA_ACCENT_PALETTE){
        static const int colors[]={0x4339d9,0x5865f2,0x3498db,0x2ecc71,0xf1c40f,0xe67e22,0xe74c3c,0xe84393,0x9b59b6,0x202225,0xffffff,0x000000};
        int current=vf_accent_preview<0?(int)s_me_accent:vf_accent_preview,idx=-1;
        for(unsigned i=0;i<sizeof colors/sizeof colors[0];i++)if(colors[i]==current)idx=(int)i;
        vf_accent_preview=colors[(idx+1)%(sizeof colors/sizeof colors[0])];
    }else if(id==VF_SA_ACCENT_SAVE){
        if(vf_accent_preview<0){set_toast(TR("Choose a colour first","Escolha uma cor primeiro"));return;}
        int rc=vf_profile_accent(vf_accent_preview);
        if(rc>=200&&rc<300){s_me_accent=(unsigned)vf_accent_preview;vf_accent_preview=-1;set_toast(TR("Colour saved","Cor salva"));}
        else set_toast(TR("Could not save colour","Não foi possível salvar a cor"));
    }else if(id==VF_SA_BANNER){
        char path[1024];if(!photo_pick(path,sizeof path))return;
        int rc=vf_profile_banner(path);
        if(rc>=200&&rc<300){set_toast(TR("Banner saved; reopen settings","Banner salvo; reabra as configurações"));}
        else set_toast(TR("Banner rejected: premium or image limit","Banner recusado: assinatura ou limite da imagem"));
    }
}
static void settings_action(int id,int x,int tap){
    if(id>=VF_SA_ACCENT_HEX&&id<=VF_SA_BANNER){vf_profile_action(id);return;}''')
profile_replace('draw_avatar(cx+56,132,42,u,name,COL_BLURPLE);',r'''unsigned rgb=(unsigned)(vf_accent_preview<0?s_me_accent:(unsigned)vf_accent_preview)&0xffffffu;
        unsigned swatch=0xff000000u|((rgb&0xffu)<<16)|(rgb&0xff00u)|((rgb>>16)&0xffu);
        if(vf_accent_preview>=0||s_me_accent)ui_rounded_rect(cx+8,80,8,100,4,swatch);
        draw_avatar(cx+56,132,42,u,name,COL_BLURPLE);''')
profile_replace('setting_button(SA_LOGOUT,cx+2*(bw+8),432,cw-2*(bw+8),52,TR("Log out","Sair da conta"),COL_RED,COL_WHITE);',r'''setting_button(SA_LOGOUT,cx+2*(bw+8),432,cw-2*(bw+8),52,TR("Log out","Sair da conta"),COL_RED,COL_WHITE);
        int pw=(cw-24)/4;
        char hexlabel[24];snprintf(hexlabel,sizeof hexlabel,"#%06X",rgb);
        setting_button(VF_SA_ACCENT_HEX,cx,492,pw,40,hexlabel,COL_ELEVATED,COL_TEXT_BRIGHT);
        setting_button(VF_SA_ACCENT_PALETTE,cx+pw+8,492,pw,40,TR("Palette","Paleta"),COL_ELEVATED,COL_TEXT_BRIGHT);
        setting_button(VF_SA_ACCENT_SAVE,cx+2*(pw+8),492,pw,40,TR("Save colour","Salvar cor"),vf_accent_preview>=0?COL_BLURPLE:COL_ELEVATED,COL_TEXT_BRIGHT);
        setting_button(VF_SA_BANNER,cx+3*(pw+8),492,cw-3*(pw+8),40,TR("Banner","Banner"),COL_ELEVATED,COL_TEXT_BRIGHT);''')
# Count UTF-8 code points in the saved bio; the provider enforces the actual instance limit.
profile_replace('setting_button(SA_BIO,cx+12,300,half-24,40,TR("Edit bio","Editar biografia"),COL_SIDEBAR,COL_TEXT_BRIGHT);',r'''unsigned bio_count=0;for(const unsigned char *bp=(const unsigned char *)s_me_bio;*bp;bp++)if((*bp&0xc0)!=0x80)bio_count++;
        char bio_count_text[24];snprintf(bio_count_text,sizeof bio_count_text,"%u",bio_count);
        ui_text_clip(cx+12,270,FS_TINY,COL_TEXT_MUTED,bio_count_text,half-24);
        setting_button(SA_BIO,cx+12,300,half-24,40,TR("Edit bio","Editar biografia"),COL_SIDEBAR,COL_TEXT_BRIGHT);''')
p.write_text(s)

# Public loading avatar wrapper; reuse the circular icon cache and safe fallback.
p=root/'ui/browser.c'
s=p.read_text()
s+='\nvoid vf_loading_avatar(int cx,int cy,int r,const char *url,const char *name){draw_avatar(cx,cy,r,url,name,COL_BLURPLE);}\n'
p.write_text(s)

# Build the native settings workspace last, against the final port.
exec(compile(Path('scripts/settings-layout.py').read_text(),'scripts/settings-layout.py','exec'))


# Contextual right shoulder panel. Apply after all legacy UI transformations.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
def gp_replace(old,new):
    global s
    if s.count(old)!=1: raise SystemExit("guild panel anchor mismatch: "+old[:120])
    s=s.replace(old,new,1)
a=s.index('static void nd_scan(void){')
s=s[:a]+Path('src/guild_panel.inc').read_text()+"\n"+s[a:]
# Personal notifications are DM-only; server mentions use the dedicated endpoint.
gp_replace('for(int i=0;i<n&&inbox_n<512;i++)for(int j=0;j<gs[i].channel_count&&inbox_n<512;j++)inbox_add(&gs[i].channels[j],gs[i].name);','if(s_inbox_mode==2)for(int i=0;i<n&&inbox_n<512;i++)for(int j=0;j<gs[i].channel_count&&inbox_n<512;j++)inbox_add(&gs[i].channels[j],gs[i].name);')
gp_replace('if (pressed & SCE_CTRL_RTRIGGER) {inbox_open(1);return;}','if (pressed & SCE_CTRL_RTRIGGER) {vgp_context_open();return;}')
gp_replace('if(s_inbox_mode==1){notification_input(pressed);return;}','if(s_inbox_mode==3){vgp_input(pressed,ly);return;}\n    if(s_inbox_mode==1){notification_input(pressed);return;}')
gp_replace('if(s_inbox_mode==1){notification_touch(x,y,dy,tap);return;}','if(s_inbox_mode==3){vgp_touch(x,y,dy,tap);return;}\n    if(s_inbox_mode==1){notification_touch(x,y,dy,tap);return;}')
# Draw the server drawer over the normal chat, at the same stage as the DM drawer.
gp_replace('if(s_inbox_mode==1){draw_notification_panel();draw_toast();return;}','if(s_inbox_mode==3){vgp_draw();draw_toast();return;}\n    if(s_inbox_mode==1){draw_notification_panel();draw_toast();return;}')
gp_replace('else if(action==3)inbox_open(1);','else if(action==3)vgp_context_open();')
gp_replace('if(y<TOPBAR_H&&s_notify_r[2]&&x>=s_notify_r[0]&&x<s_notify_r[0]+s_notify_r[2]){inbox_open(1);return;}','if(y<TOPBAR_H&&s_notify_r[2]&&x>=s_notify_r[0]&&x<s_notify_r[0]+s_notify_r[2]){vgp_context_open();return;}')
gp_replace('s_members_collapsed = !s_members_collapsed; return;','vgp_context_open(); return;')
p.write_text(s)
print("Contextual guild panel installed")

# A visible lock is not an invitation to connect. Guard the shared channel
# entry point for both physical controls and touch; active call card stays accessible.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
# Permission admission is installed after the compact-call transforms; the lock is visual only.
p.write_text(s)

# Discovery joins are not invitation joins. Keep a confirmation and one in-flight request.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static void discover_touch(int x,int y,int dy,bool tap){',r'''extern int vf_discovery_join(const char *gid);
static char vf_discover_join_id[24];
static volatile int vf_discover_join_busy;
static int vf_discover_join_worker(SceSize sz,void *arg){
    (void)sz;(void)arg;
    int rc=vf_discovery_join(vf_discover_join_id);
    if(rc>=200&&rc<300)set_toast(TR("Joined!","Entrou no servidor!"));
    else if(rc==403)set_toast(TR("Joining denied by server","Entrada não autorizada pelo servidor"));
    else if(rc==429)set_toast(TR("Too many requests. Try again later.","Muitas solicitações. Tente mais tarde."));
    else if(rc==400||rc==404)set_toast(TR("Community unavailable or limit reached","Comunidade indisponível ou limite atingido"));
    else set_toast(TR("Couldn't join this server.","Não foi possível entrar no servidor."));
    __atomic_store_n(&vf_discover_join_busy,0,__ATOMIC_RELEASE);
    return sceKernelExitDeleteThread(0);
}
static void discover_touch(int x,int y,int dy,bool tap){''')
a=s.index('            if(s_discover[i].invite[0]){',s.index('static void discover_touch(int x,int y,int dy,bool tap){'))
b=s.index('}else set_toast(TR("No public invite available","Sem convite público disponível"));',a)+len('}else set_toast(TR("No public invite available","Sem convite público disponível"));')
s=s[:a]+r'''            if(__atomic_load_n(&vf_discover_join_busy,__ATOMIC_ACQUIRE))return;
            if(s_discover_sel!=i){s_discover_sel=i;set_toast(TR("Tap again to join","Toque novamente para entrar"));return;}
            snprintf(vf_discover_join_id,sizeof vf_discover_join_id,"%s",s_discover[i].id);
            __atomic_store_n(&vf_discover_join_busy,1,__ATOMIC_RELEASE);
            SceUID th=sceKernelCreateThread("vf_discover_join",vf_discover_join_worker,0x60,0x80000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
            if(th<0||sceKernelStartThread(th,0,NULL)<0){if(th>=0)sceKernelDeleteThread(th);__atomic_store_n(&vf_discover_join_busy,0,__ATOMIC_RELEASE);set_toast(TR("Couldn't start request","Não foi possível iniciar a solicitação"));}
            else {s_discover_sel=-1;set_toast(TR("Joining...","Entrando..."));}'''+s[b:]
# Calls open compact; explicit clicks on the bottom-left voice bar still expand.
gp_replace('else {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}','else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;}')
old='if(voice_accept(incoming,s_token,s_cacert)==0){s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_pad_options=false;}'
assert s.count(old)==2
s=s.replace(old,old.replace('s_call_panel=true','s_call_panel=false'))
s=s.replace('else{s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}','else{s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}')
s=s.replace('else {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}','else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}')
# A repeated click on the active channel is not an expand action.
gp_replace('if (voice_active() && strcmp(voice_channel_id(), c->id) == 0) {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}','if (voice_active() && strcmp(voice_channel_id(), c->id) == 0) {return;}')
gp_replace('if(voice_active()&&!strcmp(voice_channel_id(),s_open_ch.id)){s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}','if(voice_active()&&!strcmp(voice_channel_id(),s_open_ch.id)){return;}')
# Server calls use the global voice bar; private/group DMs retain the original
# ThePurpleChat embedded desktop-style call card above the conversation.
a=s.index('static bool call_compact_visible(void){')
b=s.index('\n}',a)+2
s=s[:a]+'''static bool call_compact_visible(void){
    return voice_active()&&s_have_open&&!s_forum_view&&
           (s_open_ch.type==CH_DM||s_open_ch.type==CH_GROUP_DM)&&
           !strcmp(s_open_ch.id,voice_channel_id())&&
           !s_call_panel&&!s_settings_open&&!s_friends_open&&!s_discover_open&&!s_inbox_mode;
}'''+s[b:]
p.write_text(s)

# Run real permission preflight outside render/input thread. All guild channel
# selections use open_channel; the original DM call card remains untouched.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static void open_channel(const channel *c)\n{',r'''#include "voice_permissions.h"
static volatile int vf_join_busy;
static char vf_join_gid[24],vf_join_cid[24];
static int vf_join_worker(SceSize n,void *arg){
    (void)n;(void)arg;
    int rc=voice_join(vf_join_gid,vf_join_cid,s_token,s_cacert);
    if(rc==VF_JOIN_DENIED)set_toast(TR("Voice channel is locked","Canal de voz bloqueado"));
    else if(rc==VF_JOIN_UNVERIFIED)set_toast(TR("Could not verify permissions. Try again.","Não foi possível verificar permissões. Tente novamente."));
    else if(rc<0&&rc!=VF_JOIN_CANCELLED)set_toast(TR("Voice join failed","Falha ao entrar na chamada"));
    __atomic_store_n(&vf_join_busy,0,__ATOMIC_RELEASE);
    return sceKernelExitDeleteThread(0);
}
static void vf_join_channel(const char *gid,const char *cid){
    if(__atomic_exchange_n(&vf_join_busy,1,__ATOMIC_ACQ_REL))return;
    snprintf(vf_join_gid,sizeof vf_join_gid,"%s",gid);snprintf(vf_join_cid,sizeof vf_join_cid,"%s",cid);
    SceUID th=sceKernelCreateThread("vf_join_check",vf_join_worker,0x60,0x80000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(th<0||sceKernelStartThread(th,0,NULL)<0){
        if(th>=0)sceKernelDeleteThread(th);__atomic_store_n(&vf_join_busy,0,__ATOMIC_RELEASE);
        set_toast(TR("Could not start permission check","Não foi possível verificar permissões"));
    }
}
static void open_channel(const channel *c)
{''')
gp_replace('else if (voice_join(s_cur_guild_id, c->id, s_token, s_cacert) < 0)\n            set_toast(TR("Voice join failed. See log.txt.","Falha ao entrar na chamada. Veja log.txt."));\n        else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;}',
           'else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;vf_join_channel(s_cur_guild_id,c->id);}')
p.write_text(s)

# Contextual server menu and multiselect folder creation (local account preferences).
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
a=s.index('void browser_input(unsigned pressed, unsigned held, int ly)')
s=s[:a]+Path('src/server_menu.inc').read_text()+"\n"+s[a:]
gp_replace('void browser_input(unsigned pressed, unsigned held, int ly)\n{','void browser_input(unsigned pressed, unsigned held, int ly)\n{\n    if(vf_server_menu){vf_server_input(pressed);return;}')
gp_replace('void browser_touch(int x, int y, int dy, bool tap)\n{','void browser_touch(int x, int y, int dy, bool tap)\n{\n    if(vf_server_menu){vf_server_touch(x,y,dy,tap);return;}\n    if(!tap||x>=RAIL_W||y<74||y>=SCREEN_H-112)vf_last_server_tap[0]=0;')
gp_replace('if (s_guild != gi) { s_guild = gi; s_chan_sel = 0;','if(vf_server_double(gi))return;\n                        if (s_guild != gi) { s_guild = gi; s_chan_sel = 0;')
gp_replace('if(s_settings_open){\n        draw_settings();draw_accounts();draw_confirm();draw_toast();return;','if(s_settings_open){\n        draw_settings();draw_accounts();draw_confirm();vf_tz_draw();draw_toast();return;')
gp_replace('    draw_serverinfo();\n    draw_rolepick();','    draw_serverinfo();\n    vf_server_draw();\n    draw_rolepick();')
# Private quick-navigation start must not expand; only explicit active call controls do.
a=s.index('static void pad_options_activate(int row){')
b=s.index('static void call_control_activate',a)
part=s[a:b]
part=part.replace('else{s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}','else{s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}')
part=part.replace('else {s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}','else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}')
s=s[:a]+part+s[b:]
# Reset transient context on account initialization.
gp_replace('void browser_init(const char *token, const char *cacert_path)\n{','void browser_init(const char *token, const char *cacert_path)\n{\n    clipboard_clear_local();')
p.write_text(s)
# Paste the app's own clipboard without relying on an undocumented Vita getter ABI.
p=Path("upstream/src/util/clipboard.h")
s=p.read_text()
gp_replace('int clipboard_set_utf8(const char *utf8);','int clipboard_set_utf8(const char *utf8);\nconst char *clipboard_local_utf8(void);\nvoid clipboard_clear_local(void);')
p.write_text(s)
p=Path("upstream/src/util/clipboard.c")
s=p.read_text()
gp_replace('#include "util/clipboard.h"','#include "util/clipboard.h"\n#include <string.h>\nstatic char vf_clip[8001];\nconst char *clipboard_local_utf8(void){return vf_clip;}\nvoid clipboard_clear_local(void){volatile char *p=vf_clip;for(unsigned i=0;i<sizeof vf_clip;i++)p[i]=0;}')
gp_replace('    if (!utf8) return -1;','    if (!utf8) return -1;\n    size_t n=strlen(utf8);if(n>=sizeof vf_clip){n=sizeof vf_clip-1;while(n&&((unsigned char)utf8[n]&0xc0)==0x80)n--;}\n    memmove(vf_clip,utf8,n);vf_clip[n]=0;')
p.write_text(s)
p=Path("upstream/src/ui/inlinekbd.c")
s=p.read_text()
gp_replace('#include "ui/inlinekbd.h"','#include "ui/inlinekbd.h"\n#include "util/clipboard.h"\n#include "paste_units.h"')
gp_replace('static void apply_format(int fmt){',r'''static void apply_paste(void){
    if(!s_format||s_secret||!s_inline_live||s_dialog||s_close_result)return;
    const char *clip=clipboard_local_utf8();if(!clip||!*clip)return;
    SceWChar16 pasted[IME_MAXLEN+1],merged[IME_MAXLEN+1];
    utf8_to_utf16((const uint8_t *)clip,pasted);
    int n=0,at=0;while(n<s_limit&&s_text16[n])n++;
    while(at<n&&u16_prefix_bytes(s_text16,at)<s_caret_byte)at++;
    int pos=0,newn=vf_paste_units(merged,s_limit,s_text16,n,at,pasted,&pos);
    if(newn<=n)return;
    if(sceImeSetText(merged,newn)<0)return;
    memcpy(s_text16,merged,(newn+1)*sizeof *merged);utf16_to_utf8(s_text16,(uint8_t *)s_text8);
    SceImeCaret caret={0};caret.index=pos;sceImeSetCaret(&caret);s_caret_byte=u16_prefix_bytes(s_text16,pos);
}
static void apply_format(int fmt){
    if(fmt==6){apply_paste();return;}''')
gp_replace('(s_format_sel+1)%6','(s_format_sel+1)%7')
gp_replace('x>=40+6*92','x>=40+7*92')
gp_replace('for(int i=0;i<6;i++){int x=40+i*92;ui_rounded_rect(x,s_format_y,86,25,5,i==s_format_sel?COL_BLURPLE:COL_ELEVATED);ui_text_clip(x+9,s_format_y+4,FS_SMALL,COL_TEXT_BRIGHT,format_label[i],68);}','for(int i=0;i<7;i++){int x=40+i*92;ui_rounded_rect(x,s_format_y,86,25,5,i==s_format_sel?COL_BLURPLE:COL_ELEVATED);ui_text_clip(x+9,s_format_y+4,FS_SMALL,COL_TEXT_BRIGHT,i==6?TR("Paste","Colar"):format_label[i],68);}')
gp_replace('ui_text_clip(600,s_format_y+5,FS_TINY,COL_TEXT_MUTED,TR("L+START: select | R+START: apply","L+START: escolher | R+START: aplicar"),290);','ui_text_clip(690,s_format_y+5,FS_TINY,COL_TEXT_MUTED,TR("L+START / R+START","L+START / R+START"),218);')
p.write_text(s)

# Server-authoritative folder layout; do not let legacy local overrides shadow it.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static const guild_folder_entry *effective_folder(const char *gid){',
           'extern int vf_folders_synced(void);\nstatic const guild_folder_entry *effective_folder(const char *gid){\n    if(vf_folders_synced())return store_guild_folder(gid);')
p.write_text(s)
p=Path("upstream/src/model/store.c")
s=p.read_text()
s+='\n/* Called with store_lock held; publish both order and membership together. */\nvoid vf_store_folder_layout(const guild_folder_entry *rows,int n,const char (*ids)[24],int count){\n    if(n<0||n>MAX_GUILDS||count<0||count>MAX_GUILDS)return;\n    memcpy(S->guild_folders,rows,(size_t)n*sizeof *rows);S->guild_folders_n=n;\n    memcpy(S->guild_order,ids,(size_t)count*24);S->guild_order_n=count;\n}\n'
p.write_text(s)

# Explicit single-call P2P consent; standard calling remains unchanged.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static bool pad_has_call_option(void){',r'''extern int vf_voice_private_p2p(const char *cid,int outgoing);
extern int vf_incoming_p2p(const char *cid);
static int vf_p2p_prompt;
static char vf_p2p_cid[24];
static int vf_p2p_outgoing,vf_p2p_choice;
static void vf_p2p_ask(const char *cid,int outgoing){
    channel *ch;store_lock();ch=store_find_channel(cid);int ok=ch&&ch->type==CH_DM;store_unlock();
    if(!ok||voice_active()){set_toast(TR("P2P is only for one friend with no active call","P2P apenas com um amigo, sem chamada ativa"));return;}
    snprintf(vf_p2p_cid,24,"%s",cid);vf_p2p_outgoing=outgoing;vf_p2p_prompt=1;vf_p2p_choice=outgoing?1:2;s_pad_options=false;
}
static void vf_p2p_choose(int choice){
    vf_p2p_prompt=0;if(choice==0)return;
    if(!vf_p2p_outgoing){int state=vf_dm_call_state(vf_p2p_cid);if((state!=1&&state!=2)||!vf_incoming_p2p(vf_p2p_cid)){set_toast(TR("Call no longer available","A chamada não está mais disponível"));return;}}
    if(choice==1&&!vf_p2p_outgoing)return;
    int rc=choice==2?vf_voice_private_p2p(vf_p2p_cid,vf_p2p_outgoing):voice_join_private(vf_p2p_cid,s_token,s_cacert);
    if(rc<0)set_toast(TR("Could not queue call. Try again.","Não foi possível solicitar a chamada. Tente novamente."));
    else{s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}
}
static void vf_p2p_draw(void){
    ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(12,12,15,255));
    ui_text_bold_clip(32,28,FS_TITLE,COL_TEXT_BRIGHT,vf_p2p_outgoing?TR("Start in P2P mode?","Iniciar no modo P2P?"):(vf_dm_call_state(vf_p2p_cid)==2?TR("Join P2P call?","Entrar na chamada P2P?"):TR("Accept P2P call?","Atender chamada P2P?")),860);
    ui_text_clip(902,28,FS_TITLE,COL_TEXT_MUTED,"X",40);
    ui_text_wrapped(32,88,FS_BODY,COL_TEXT_BRIGHT,TR("Audio and video travel directly between participants.","O áudio e o vídeo trafegam diretamente entre os participantes."),896,26);
    const char *rows[]={
      TR("Lower latency.","Latência menor."),
      TR("Vita: experimental viewing up to 540p at 24 FPS.","Vita: visualização experimental de até 540p a 24 FPS."),
      TR("Other participants may see your IP address.","Outros participantes podem ver seu endereço IP."),
      TR("Vita currently supports calls with one friend.","No Vita, chamadas com um amigo por enquanto."),
      TR("If a direct connection fails, start a standard call instead.","Se a conexão direta falhar, inicie uma chamada padrão."),
      TR("The microphone starts muted.","O microfone inicia silenciado.")};
    for(int i=0;i<6;i++){int y=151+i*47;ui_text_clip(36,y,FS_BODY,COL_TEXT_BRIGHT,"•",22);ui_text_wrapped(62,y,FS_BODY,COL_TEXT_BRIGHT,rows[i],865,24);}
    ui_rect(0,449,SCREEN_W,1,RGBA8(55,55,64,255));
    int xs[]={24,236,584},ws[]={196,332,352};
    const char *labels[]={TR("Cancel","Cancelar"),TR("Start standard call","Iniciar chamada padrão"),vf_p2p_outgoing?TR("Start in P2P mode","Iniciar em modo P2P"):TR("Accept P2P","Atender P2P")};
    for(int i=0;i<3;i++){if(i==1&&!vf_p2p_outgoing)continue;
      ui_rounded_rect(xs[i],466,ws[i],56,9,i==2?COL_BLURPLE:COL_ELEVATED);
      ui_text_clip(xs[i]+14,483,FS_BODY,COL_TEXT_BRIGHT,labels[i],ws[i]-28);
      if(vf_p2p_choice==i){int r[4]={xs[i],466,ws[i],56};focus_outline(r);}
    }
}
static bool pad_has_call_option(void){''')
gp_replace('static int pad_options_count(void){return (pad_has_call_option()?5:4)+(s_have_open?1:0);}','static int vf_p2p_option(void){return !voice_active()&&s_have_open&&s_open_ch.type==CH_DM;}\nstatic int pad_options_count(void){return (pad_has_call_option()?5:4)+(s_have_open?1:0)+vf_p2p_option();}')
gp_replace('static int pad_option_action(int row){return row+(pad_has_call_option()?0:1);}','static int pad_option_action(int row){if(vf_p2p_option()&&row==pad_options_count()-1)return 6;return row+(pad_has_call_option()?0:1);}')
gp_replace('int action=pad_option_action(row);s_pad_options=false;','int action=pad_option_action(row);s_pad_options=false;\n    if(action==6){vf_p2p_ask(s_open_ch.id,1);return;}')
gp_replace('s_pad_option_rect[6][4]','s_pad_option_rect[7][4]')
# Add a seventh quick menu row; compress spacing without changing the order.
gp_replace('TR("Attach file","Anexar arquivo")};','TR("Attach file","Anexar arquivo"),TR("P2P call","Chamada P2P")};')
gp_replace('PI_CHAT_CIRCLE,PI_LIST,PI_IMAGE};','PI_CHAT_CIRCLE,PI_LIST,PI_IMAGE,PI_PHONE};')
gp_replace('int action=pad_option_action(i),y=110+i*56;','int action=pad_option_action(i),y=105+i*49;')
gp_replace('r[2]=492;r[3]=48;','r[2]=492;r[3]=44;')
gp_replace('void browser_input(unsigned pressed, unsigned held, int ly)\n{','void browser_input(unsigned pressed, unsigned held, int ly)\n{\n    if(vf_p2p_prompt){if(pressed&SCE_CTRL_CIRCLE)vf_p2p_choose(0);else if(pressed&SCE_CTRL_LEFT)vf_p2p_choice=vf_p2p_choice==2?(vf_p2p_outgoing?1:0):0;else if(pressed&SCE_CTRL_RIGHT)vf_p2p_choice=vf_p2p_choice==0?(vf_p2p_outgoing?1:2):2;else if(pressed&SCE_CTRL_CROSS)vf_p2p_choose(vf_p2p_choice);return;}')
gp_replace('void browser_touch(int x, int y, int dy, bool tap)\n{','void browser_touch(int x, int y, int dy, bool tap)\n{\n    if(vf_p2p_prompt){if(tap){if(x>=890&&y<80)vf_p2p_choose(0);else if(y>=466&&y<522){if(x>=24&&x<220)vf_p2p_choose(0);else if(x>=236&&x<568&&vf_p2p_outgoing)vf_p2p_choose(1);else if(x>=584&&x<936)vf_p2p_choose(2);}}return;}')
gp_replace('void browser_draw(void)\n{','void browser_draw(void)\n{\n    if(vf_p2p_prompt){vf_p2p_draw();return;}')
p.write_text(s)


# Desktop-like private-call card: incoming, ongoing elsewhere, active locally.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
s='extern int vf_dm_call_state(const char *cid);\nextern void vf_voice_ignore(const char *cid);\nstatic int vf_dm_panel_state(void);\n'+s
a=s.index('static bool call_compact_visible(void){')
b=s.index('\n}',a)+2
s=s[:a]+r'''static int vf_dm_panel_state(void){
    if(!s_have_open||s_forum_view||(s_open_ch.type!=CH_DM&&s_open_ch.type!=CH_GROUP_DM)||
       s_call_panel||s_settings_open||s_friends_open||s_discover_open||s_inbox_mode)return 0;
    return vf_dm_call_state(s_open_ch.id);
}
static bool call_compact_visible(void){return vf_dm_panel_state()!=0;}'''+s[b:]
# In a passive call, render only actual participants; for an incoming invite
# keep the local avatar and caller even before the gateway roster arrives.
gp_replace('if(!have_self&&me[0]&&count<max){','if(!have_self&&me[0]&&count<max&&vf_dm_call_state(cid)!=2){')
gp_replace('if(!remote&&voice_outgoing_waiting()&&count<max){','if(!remote&&count<max&&((vf_dm_call_state(cid)==3&&voice_outgoing_waiting())||vf_dm_call_state(cid)==1)){')
# Fullscreen layout uses wider paired participant tiles, and persistent dark cards.
gp_replace('if(large&&step>260)step=260;','if(large&&step>460)step=460;')
gp_replace('if(i==s_call_sel&&!s_call_controls){ui_rounded_rect(left,top,w,h,12,RGBA8(30,30,36,255));focus_outline(r);}',
           'ui_rounded_rect(left,top,w,h,12,tiles[i].self?RGBA8(39,39,42,255):RGBA8(27,56,97,255));if(i==s_call_sel&&!s_call_controls)focus_outline(r);')
# Reuse the existing inline height and message layout. Touch controls and
# avatars are routed only for the currently displayed card.
a=s.index('static bool call_compact_touch(int x,int y,bool tap){')
b=s.index('\n}',a)+2
s=s[:a]+r'''static int vf_compact_hit[4][4],vf_compact_draw_state;
static char vf_compact_user[4][24];
static bool call_compact_touch(int x,int y,bool tap){
    int *p=s_call_compact_rect,state=vf_dm_panel_state();
    if(!state||p[2]<=0||x<p[0]||x>=p[0]+p[2]||y<p[1]||y>=p[1]+p[3])return false;
    if(!tap||state!=vf_compact_draw_state)return true;
    for(int i=0;i<4;i++){
        int *r=s_call_compact_buttons[i];
        if(r[2]<=0||x<r[0]||x>=r[0]+r[2]||y<r[1]||y>=r[1]+r[3])continue;
        if(state==1||state==2){
            if(i==0){if(vf_incoming_p2p(s_open_ch.id)){vf_p2p_ask(s_open_ch.id,0);}else if(voice_accept(s_open_ch.id,s_token,s_cacert)<0)set_toast(TR("Could not join call","Não foi possível entrar na chamada"));}
            else if(state==1&&i==1)voice_incoming_update(s_open_ch.id,0);
            else if(state==1&&i==2)vf_voice_ignore(s_open_ch.id);
        }else if(i==0){if(voice_media_ready())voice_set_muted(!voice_audio_muted());}
        else if(i==1)voice_set_deafened(!voice_deafened());
        else if(i==2){s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}
        else if(i==3){voice_leave();s_call_hang_armed=0;}
        return true;
    }
    if(state==3)for(int i=0;i<4;i++){
        int *r=vf_compact_hit[i];
        if(r[2]&&x>=r[0]&&x<r[0]+r[2]&&y>=r[1]&&y<r[1]+r[3]){
            if(vf_compact_user[i][0]&&vf_video_user_on(vf_compact_user[i])&&voice_media_ready())vf_video_modal_user(vf_compact_user[i]);
            else{s_call_panel=true;s_call_controls=false;s_call_hang_armed=0;}
            return true;
        }
    }
    return true;
}'''+s[b:]
a=s.index('static void draw_call_compact(int x,int w){')
b=s.index('\n}',a)+2
s=s[:a]+r'''static void vf_call_label_button(int *r,int x,int y,int w,const char *label,unsigned color){
    r[0]=x;r[1]=y;r[2]=w;r[3]=36;
    ui_rounded_rect(x,y,w,36,8,color);call_center_text(x+w/2,y+8,FS_SMALL,COL_WHITE,label,w-8);
}
static void draw_call_compact(int x,int w){
    if(w<160)return;
    int state=vf_dm_panel_state(),y=TOPBAR_H+1,cx=x+w/2;
    if(!state)return;
    vf_compact_draw_state=state;
    s_call_compact_rect[0]=x;s_call_compact_rect[1]=y;s_call_compact_rect[2]=w;s_call_compact_rect[3]=CALL_COMPACT_H;
    memset(s_call_compact_buttons,0,sizeof s_call_compact_buttons);
    memset(vf_compact_hit,0,sizeof vf_compact_hit);memset(vf_compact_user,0,sizeof vf_compact_user);
    ui_rect(x,y,w,CALL_COMPACT_H,RGBA8(15,15,18,255));
    const char *status=state==1?(vf_incoming_p2p(s_open_ch.id)?TR("Incoming P2P call","Chamada P2P recebida"):TR("Incoming call","Chamada recebida")):state==2?(vf_incoming_p2p(s_open_ch.id)?TR("P2P call in progress","Chamada P2P em andamento"):TR("Call in progress","Chamada em andamento")):voice_outgoing_waiting()?TR("Calling...","Chamando..."):voice_media_ready()?TR("Voice connected","Chamada conectada"):voice_status();
    char clock[160];if(state==3&&voice_clock_started()&&!voice_outgoing_waiting()){unsigned sec=voice_elapsed_seconds();snprintf(clock,sizeof clock,"%s | %02u:%02u",status,sec/60,sec%60);status=clock;}
    call_center_text(cx,y+4,FS_TINY,COL_TEXT_MUTED,status,w-12);
    call_tile tiles[12];int n=call_tiles(s_open_ch.id,tiles,12),shown=n>4?4:n,step=w/(shown?shown:1);
    if(step>112)step=112;
    for(int i=0;i<shown;i++){
        int px=cx+(2*i-shown+1)*step/2,rr=step<68?20:31;
        call_avatar_tile(&tiles[i],px,y+65,rr,step-4,0);
        call_center_text(px,y+101,FS_TINY,COL_TEXT_BRIGHT,tiles[i].name,step-4);
        vf_compact_hit[i][0]=px-step/2;vf_compact_hit[i][1]=y+22;vf_compact_hit[i][2]=step;vf_compact_hit[i][3]=94;
        if(!tiles[i].self&&tiles[i].joined)snprintf(vf_compact_user[i],24,"%s",tiles[i].id);
    }
    if(n>shown){char extra[24];snprintf(extra,sizeof extra,"+%d",n-shown);ui_text_clip(x+w-35,y+27,FS_TINY,COL_TEXT_MUTED,extra,30);}
    if(state==1){
        int bw=(w-24)/3;if(bw>122)bw=122;int start=cx-(3*bw+12)/2;
        vf_call_label_button(s_call_compact_buttons[0],start,y+125,bw,TR("Accept","Atender"),COL_BLURPLE);
        vf_call_label_button(s_call_compact_buttons[1],start+bw+6,y+125,bw,TR("Reject","Rejeitar"),COL_RED);
        vf_call_label_button(s_call_compact_buttons[2],start+2*(bw+6),y+125,bw,TR("Ignore","Ignorar"),COL_ELEVATED);
    }else if(state==2){
        int bw=w-20;if(bw>218)bw=218;
        vf_call_label_button(s_call_compact_buttons[0],cx-bw/2,y+125,bw,TR("Join call","Entrar na chamada"),COL_BLURPLE);
    }else{
        int bw=w<230?34:42,gap=6,start=cx-(4*bw+3*gap)/2;
        call_small_button(s_call_compact_buttons[0],start,y+120,bw,40,voice_audio_muted()?PI_MICROPHONE_SLASH:PI_MICROPHONE,vf_call_button_bg(0,voice_audio_muted()));
        call_small_button(s_call_compact_buttons[1],start+bw+gap,y+120,bw,40,voice_deafened()?PI_HEADPHONES_SLASH:PI_HEADPHONES,vf_call_button_bg(0,voice_deafened()));
        call_small_button(s_call_compact_buttons[2],start+2*(bw+gap),y+120,bw,40,PI_MONITOR,VF_CALL_NORMAL_BG);
        call_small_button(s_call_compact_buttons[3],start+3*(bw+gap),y+120,bw,40,PI_PHONE_DISCONNECT,VF_CALL_HANG_BG);
    }
    ui_rounded_rect(cx-16,y+169,32,3,1,RGBA8(68,68,72,255));
}'''+s[b:]
# When the conversation is visible, keep chat/history on screen instead of
# replacing the entire UI. Outside that DM, retain the global incoming overlay.
gp_replace('char incoming[24];if(voice_incoming(incoming)){audio_player_close();if(voice_mic_test_active())voice_mic_test_stop();draw_incoming_call(incoming);return;}',
           'char incoming[24];if(voice_incoming(incoming)){audio_player_close();if(voice_mic_test_active())voice_mic_test_stop();if(vf_incoming_p2p(incoming)||!(vf_dm_panel_state()==1&&!strcmp(incoming,s_open_ch.id))){draw_incoming_call(incoming);return;}}')
gp_replace('if(voice_incoming(incoming)){if(tap&&y>=290&&y<350)',
           'if(voice_incoming(incoming)&&(vf_incoming_p2p(incoming)||!(vf_dm_panel_state()==1&&!strcmp(incoming,s_open_ch.id)))){if(tap&&y>=290&&y<350&&x>=710&&x<890){vf_voice_ignore(incoming);return;}if(tap&&y>=290&&y<350&&x>=270&&x<470&&vf_incoming_p2p(incoming)){vf_p2p_ask(incoming,0);return;}if(tap&&y>=290&&y<350)')
gp_replace('if(voice_incoming(incoming)){if(pressed&SCE_CTRL_CROSS)',
           'if(voice_incoming(incoming)){if(pressed&SCE_CTRL_SQUARE){vf_voice_ignore(incoming);return;}if((pressed&SCE_CTRL_CROSS)&&vf_incoming_p2p(incoming)){vf_p2p_ask(incoming,0);return;}if(pressed&SCE_CTRL_CROSS)')
gp_replace('call_center_text(480,378,FS_SMALL,COL_TEXT_MUTED,TR("Microphone starts muted","Microfone inicia silenciado"),860);',
           'ui_rounded_rect(710,290,180,60,12,COL_ELEVATED);call_center_text(800,308,FS_SMALL,COL_WHITE,TR("Ignore (Square)","Ignorar (Quadrado)"),168);\n    call_center_text(480,378,FS_SMALL,COL_TEXT_MUTED,TR("Microphone starts muted","Microfone inicia silenciado"),860);')
p.write_text(s)


# Shared paginated participant/stream grid and bounded official thumbnails.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
s='#include <stdbool.h>\nstatic void vf_grid_input(unsigned pressed);\nstatic void vf_grid_touch(int x,int y,bool tap);\n'+s
gp_replace('voice_peer peers[12];int n=voice_peers(cid,peers,12),count=0,remote=0,have_self=0;','voice_peer peers[32];int n=voice_peers(cid,peers,32),count=0,remote=0,have_self=0;')
a=s.index('static void draw_call_panel(void){')
b=s.index('\n}',a)+2
s=s[:a]+Path('src/call_grid.inc').read_text()+s[b:]
a=s.index('    if(s_call_panel){',s.index('void browser_input(unsigned pressed, unsigned held, int ly)'))
b=s.index('    if(s_pad_options){',a)
s=s[:a]+'    if(s_call_panel){vf_grid_input(pressed);return;}\n'+s[b:]
a=s.index('    if(s_call_panel){',s.index('void browser_touch(int x, int y, int dy, bool tap)'))
b=s.index('    if(s_pad_options){',a)
s=s[:a]+'    if(s_call_panel){vf_grid_touch(x,y,tap);return;}\n'+s[b:]
# Reset control timer on every new expand, even if same channel.
s=s.replace('s_call_panel=true;', 's_call_panel=true;vf_grid_wake();')
s='static void vf_grid_wake(void);\n'+s
p.write_text(s)
p=Path("upstream/src/ui/imagecache.c")
s=p.read_text()
s='extern int vf_stream_preview_fetch(const char *,unsigned char **,int *);\n'+s
gp_replace('if (!vf_media_url(url)) return NULL;', 'if (!url||strlen(url)>=IMG_URL_CAP||(strncmp(url,"vf-stream:",10)&&!vf_media_url(url))) return NULL;')
gp_replace('static int fetch(const char *url, unsigned char **out, int *outn)\n{','static int fetch(const char *url, unsigned char **out, int *outn)\n{\n    if(!strncmp(url,"vf-stream:",10))return vf_stream_preview_fetch(url,out,outn);')
# Limit thumbnail decode to the official 640px dimensions, and downsample RAM.
gp_replace('    unsigned char *px = stbi_load_from_memory(bytes, nb, &w, &h, &comp, 4);','    int stream=!strncmp(e->url,"vf-stream:",10);if(stream&&(w>640||h>640))return 0;\n    unsigned char *px = stbi_load_from_memory(bytes, nb, &w, &h, &comp, 4);')
gp_replace('    const int MAXD = 960;','    const int MAXD = stream?320:960;')
p.write_text(s)


# All call surfaces keep the local participant first, even if the gateway
# roster arrives in a different order after reconnect.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
a=s.index('static int call_tiles(const char *cid,call_tile *out,int max){')
b=s.index('\n}',a)
part=s[a:b]
old='    return count;'
assert old in part
part=part.replace(old,'    for(int i=1;i<count;i++)if(out[i].self){call_tile own=out[i];memmove(out+1,out,i*sizeof *out);out[0]=own;break;}\n    return count;')
s=s[:a]+part+s[b:]
p.write_text(s)

# Match the official compact call control palette as well.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
s='#include "call_control_style.h"\n'+s
gp_replace('ui_rounded_rect(x,y,w,h,9,bg);pi_draw(icon,x+w/2,y+h/2,22,COL_WHITE);','ui_rounded_rect(x,y,w,h,9,bg);pi_draw(icon,x+w/2,y+h/2,22,bg==VF_CALL_MUTED_BG?VF_CALL_MUTED_FG:bg==VF_CALL_HANG_BG?COL_WHITE:VF_CALL_NORMAL_FG);')
p.write_text(s)

# Open fullscreen mode choice for new private calls from both call entry points.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
old='else if(voice_join_private(s_open_ch.id,s_token,s_cacert)<0)'
assert s.count(old)==2, "private call entry points changed"
s=s.replace(old,'else if(!voice_active()&&s_open_ch.type==CH_DM&&vf_dm_call_state(s_open_ch.id)==0){vf_p2p_ask(s_open_ch.id,1);return;}\n        else if(!voice_active()&&s_open_ch.type==CH_DM&&vf_incoming_p2p(s_open_ch.id)){vf_p2p_ask(s_open_ch.id,0);return;}\n        '+old)
p.write_text(s)

# Single native incoming answer control; retain explicit P2P consent.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('call_center_text(480,48,FS_TITLE,COL_TEXT_BRIGHT,TR("Incoming call","Chamada recebida"),880);','call_center_text(480,48,FS_TITLE,COL_TEXT_BRIGHT,vf_incoming_p2p(cid)?TR("Incoming P2P call","Chamada P2P recebida"):TR("Incoming call","Chamada recebida"),880);')
s=s.replace('TR("Use voice experimental build","Use a versão experimental de voz")','TR("Could not queue call. Try again.","Não foi possível solicitar a chamada. Tente novamente.")')
s=s.replace('if (rc == 200 && code[0])','if (rc >= 200 && rc < 300 && code[0])')
assert 'Accept P2P (Triangle)' not in s
p.write_text(s)

# Social tools: integrate into the already patched browser, preserving upstream controls.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
s='#include "social_features.h"\nstatic void vf_social_poll(void);\nstatic void vf_social_typing_pump(void);\nstatic void vf_social_open(void);\nstatic void vf_favorite_open(void);\nstatic int vf_prof_report_r[4];\nstatic void vf_social_bookmark(const char *,const char *,int);\nstatic void vf_social_report(const char *,const char *,const char *);\nstatic void vf_p2p_ask(const char *,int);\nextern int vf_dm_call_state(const char *);\nextern int vf_incoming_p2p(const char *);\n'+s
a=s.index('static void menu_do(int sel)')
s=s[:a]+Path('src/social_ui.inc').read_text()+'\n'+s[a:]
gp_replace('ACT_PUBLISH, ACT_EDIT, ACT_DELETE, ACT_AUDIO, ACT_DOWNLOAD };','ACT_PUBLISH, ACT_EDIT, ACT_DELETE, ACT_AUDIO, ACT_DOWNLOAD, ACT_SAVE, ACT_UNSAVE, ACT_REPORT, ACT_JOIN_HISTORY, ACT_BOOKMARK_CHECK };')
gp_replace('static int s_menu_acts[12];','static int s_menu_acts[16];')
gp_replace('const char *items[12]; int n = 0;','const char *items[16]; int n = 0;')
gp_replace('switch (s_menu_acts[sel]) {','''switch (s_menu_acts[sel]) {
    case ACT_BOOKMARK_CHECK:if(!vf_social_busy)vf_bookmark_seen=0;return;
    case ACT_SAVE:s_menu=0;vf_social_bookmark(cid,s_act_msg,1);return;
    case ACT_UNSAVE:s_menu=0;vf_social_bookmark(cid,s_act_msg,0);return;
    case ACT_REPORT:s_menu=0;vf_social_report("message",cid,s_act_msg);return;
    case ACT_JOIN_HISTORY:s_menu=0;if(!vf_history_joinable(cid,s_act_msg)){set_toast(TR("Call ended","Chamada encerrada"));return;}if(voice_active()&&!strcmp(voice_channel_id(),cid)){s_call_panel=true;vf_grid_wake();return;}if(vf_incoming_p2p(cid)){vf_p2p_ask(cid,0);return;}if(voice_accept(cid,s_token,s_cacert)<0)set_toast(TR("Could not join call","Não foi possível entrar na chamada"));return;''')
gp_replace('#undef ADD_ACT','''int saved=s_have_open?vf_bookmark_menu(s_open_ch.id,s_act_msg):-1;
        if(saved==0)ADD_ACT(TR("Add to favorites","Adicionar aos favoritos"),ACT_SAVE);
        else if(saved==1)ADD_ACT(TR("Remove from favorites","Remover dos favoritos"),ACT_UNSAVE);
        else ADD_ACT(saved==-2?TR("Checking bookmark...","Verificando favorito..."):TR("Retry bookmark check","Verificar favorito novamente"),ACT_BOOKMARK_CHECK);
        if(!s_act_own)ADD_ACT(TR("Report message","Denunciar mensagem"),ACT_REPORT);
        if(s_have_open&&(s_open_ch.type==CH_DM||s_open_ch.type==CH_GROUP_DM)&&vf_history_joinable(s_open_ch.id,s_act_msg))ADD_ACT(TR("Join this call","Entrar nesta chamada"),ACT_JOIN_HISTORY);
        #undef ADD_ACT''')
gp_replace('int w = 250, rowh = 36, h = n * rowh + 12;','int w = 340, rowh = 30, h = n * rowh + 12;')
gp_replace('static int pad_options_count(void){return (pad_has_call_option()?5:4)+(s_have_open?1:0)+vf_p2p_option();}','static int pad_options_count(void){return (pad_has_call_option()?5:4)+(s_have_open?1:0)+vf_p2p_option()+3;}')
gp_replace('static int pad_option_action(int row){if(vf_p2p_option()&&row==pad_options_count()-1)return 6;return row+(pad_has_call_option()?0:1);}','static int pad_option_action(int row){if(row==pad_options_count()-1)return 9;if(row==pad_options_count()-2)return 8;if(row==pad_options_count()-3)return 7;if(vf_p2p_option()&&row==pad_options_count()-4)return 6;return row+(pad_has_call_option()?0:1);}')
gp_replace('s_pad_option_rect[7][4]','s_pad_option_rect[10][4]')
gp_replace('if(action==6){vf_p2p_ask(s_open_ch.id,1);return;}','if(action==9){vf_favorite_open();return;}if(action==7){vf_social_open();return;}if(action==8){int ok=vf_p2p_warning_set(0);set_toast(ok?TR("P2P warning restored","Aviso P2P restaurado"):TR("Could not save preference","Não foi possível salvar preferência"));return;}if(action==6){vf_p2p_ask(s_open_ch.id,1);return;}')
gp_replace('TR("P2P call","Chamada P2P")};','TR("P2P call","Chamada P2P"),TR("Saved messages","Mensagens salvas"),TR("Reset P2P warning","Restaurar aviso P2P"),TR("Favorite channels","Canais favoritos")};')
gp_replace('PI_CHAT_CIRCLE,PI_LIST,PI_IMAGE,PI_PHONE};','PI_CHAT_CIRCLE,PI_LIST,PI_IMAGE,PI_PHONE,PI_LIST,PI_PHONE,PI_LIST};')
gp_replace('int action=pad_option_action(i),y=105+i*49;','int action=pad_option_action(i),y=75+i*42;')
gp_replace('if(vf_p2p_prompt){vf_p2p_draw();return;}','if(vf_social_mode){vf_social_draw();return;}if(vf_p2p_prompt){vf_p2p_draw();return;}')
gp_replace('if(vf_p2p_prompt){if(pressed&SCE_CTRL_CIRCLE)','if(vf_social_mode){vf_social_input(pressed);return;}if(vf_p2p_prompt){if(pressed&SCE_CTRL_SQUARE)vf_p2p_skip=!vf_p2p_skip;else if(pressed&SCE_CTRL_CIRCLE)')
gp_replace('if(vf_p2p_prompt){if(tap){if(x>=890&&y<80)','if(vf_social_mode){vf_social_touch(x,y,dy,tap);return;}if(vf_p2p_prompt){if(tap){if(y>=420&&y<465){vf_p2p_skip=!vf_p2p_skip;return;}if(x>=890&&y<80)')
gp_replace('void browser_ime_pump(void)\n{','void browser_ime_pump(void)\n{\n    vf_social_poll();vf_social_typing_pump();')
gp_replace('static int vf_p2p_outgoing,vf_p2p_choice;','static int vf_p2p_outgoing,vf_p2p_choice,vf_p2p_skip,vf_p2p_hidden;')
gp_replace('vf_p2p_prompt=1;vf_p2p_choice=outgoing?1:2;','vf_p2p_prompt=1;vf_p2p_hidden=vf_p2p_warning_hidden();vf_p2p_skip=vf_p2p_hidden;vf_p2p_choice=outgoing?1:2;')
gp_replace('else{s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}\n}\nstatic void vf_p2p_draw','else{if(choice==2&&vf_p2p_skip&&!vf_p2p_warning_set(1))set_toast(TR("Preference not saved: unlock vault","Preferência não salva: desbloqueie o cofre"));s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;s_want_bottom=true;}\n}\nstatic void vf_p2p_draw')
gp_replace('for(int i=0;i<6;i++){int y=151+i*47;','for(int i=0;i<6&&!vf_p2p_hidden;i++){int y=145+i*43;')
gp_replace('ui_rect(0,449,SCREEN_W,1,RGBA8(55,55,64,255));','''if(vf_p2p_hidden)ui_text_wrapped(32,155,FS_BODY,COL_TEXT_BRIGHT,TR("Direct connection: other participants may see your IP. Confirm to proceed.","Conexão direta: outros participantes podem ver seu IP. Confirme para prosseguir."),896,26);
    char check[160];snprintf(check,sizeof check,"[%c] %s",vf_p2p_skip?'x':' ',TR("Don't show this warning again (Square)","Não exibir mais este aviso (Quadrado)"));ui_text_clip(32,427,FS_SMALL,COL_TEXT_BRIGHT,check,896);
    ui_rect(0,449,SCREEN_W,1,RGBA8(55,55,64,255));''')
a=s.index('    // capture typing state while locked')
b=s.index('    // Scrollbar',a)
s=s[:a]+'''    char typ_name[170]="";int typ_count=vf_typing_names_locked(store_open_channel(),typ_name,sizeof typ_name);
    store_unlock();
    if(typ_count){char t[220];if(typ_count>2)snprintf(t,sizeof t,TR("Several people are typing...","Várias pessoas estão digitando..."));else snprintf(t,sizeof t,typ_count==1?TR("%s is typing...","%s está digitando..."):TR("%s are typing...","%s estão digitando..."),typ_name);ui_text_clip(g_msg_x+12,CHAT_BOTTOM+3,FS_TINY,COL_TEXT_MUTED,t,msg_w-24);}
    
'''+s[b:]
p.write_text(s)

# Report account profiles, and keep the existing moderation buttons.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('s_prof_timeout_btn};if(modal_rects(5,r,7,pressed))','s_prof_timeout_btn,vf_prof_report_r};if(modal_rects(5,r,8,pressed))')
gp_replace('s_prof_timeout_btn};modal_outline(5,focus,7);','s_prof_timeout_btn,vf_prof_report_r};modal_outline(5,focus,8);')
gp_replace('int *r = s_prof_block_btn;','if(vf_prof_report_r[2]&&x>=vf_prof_report_r[0]&&x<vf_prof_report_r[0]+vf_prof_report_r[2]&&y>=vf_prof_report_r[1]&&y<vf_prof_report_r[1]+vf_prof_report_r[3]){s_prof_open=false;vf_social_report("user",s_prof_guild,s_prof_id);return;}\n            int *r = s_prof_block_btn;')
gp_replace('    // Block / Unblock button (bottom-left), unless this is us.','''    vf_prof_report_r[2]=0;
    if(!is_self){int x=cx+540,y=cy+ch-38;ui_rounded_rect(x,y,160,30,6,COL_ELEVATED);ui_text_clip(x+10,y+5,FS_TINY,COL_TEXT_BRIGHT,TR("Report user","Denunciar usuário"),140);vf_prof_report_r[0]=x;vf_prof_report_r[1]=y;vf_prof_report_r[2]=160;vf_prof_report_r[3]=30;}
    // Block / Unblock button (bottom-left), unless this is us.''')
# Nine/ten options fit in the 544-pixel screen.
gp_replace('r[2]=492;r[3]=44;','r[2]=492;r[3]=39;')
p.write_text(s)


# The VitaFlux entry point is src/main.c (see CMakeLists.txt); never patch the unused upstream main.
p=Path("upstream/src/ui/browser.h")
p.write_text(p.read_text()+'\nint browser_long_press(int x,int y);\n')
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
# Preserve all modal-specific controls. Scope phase 1 gestures to message pane and server rail.
gp_replace('void browser_touch(int x, int y, int dy, bool tap)\n{',r'''static char vf_like_cid[24],vf_like_mid[24];
static long long vf_like_at;
static void vf_message_tap(const char *mid){
    long long t=now_ms();const char *cid=s_have_open?s_open_ch.id:"";
    int dbl=!strcmp(vf_like_cid,cid)&&!strcmp(vf_like_mid,mid)&&t>=vf_like_at&&t-vf_like_at<=350;
    snprintf(vf_like_cid,24,"%s",cid);snprintf(vf_like_mid,24,"%s",mid);vf_like_at=t;
    if(!dbl)return;vf_like_mid[0]=0;
    const char *heart="\xe2\x9d\xa4\xef\xb8\x8f";int had=0,found=0,n=0;
    store_lock();message *ms=store_messages(&n);
    for(int i=0;i<n;i++)if(!strcmp(ms[i].id,mid)){found=1;for(int j=0;j<ms[i].reaction_count;j++){reaction *r=&ms[i].reactions[j];if(!r->emoji_id[0]&&(!strcmp(r->name,heart)||!strcmp(r->name,"\xe2\x9d\xa4"))&&r->me)had=1;}break;}
    store_unlock();if(found&&!had)toggle_reaction(mid,heart,false);
}
/* Context target snapshots are independent of the selected chat. */
static int vf_side_sel,vf_side_is_friend;
static channel vf_side_ch;
static char vf_side_gid[24],vf_side_uid[24];
static void vf_side_close(void){vf_side_context=0;}
static int vf_side_count(void){return vf_side_is_friend?2:(vf_side_ch.type==CH_DM?4:3);}
static const char *vf_side_label(int i){
 if(vf_side_is_friend)return i==0?TR("View profile","Ver perfil"):TR("Copy user ID","Copiar ID do usuário");
 if(i==0)return TR("Open chat","Abrir conversa");
 if(i==1)return TR("Copy link","Copiar link");
 if(i==2)return vf_side_ch.type==CH_DM?TR("Copy user ID","Copiar ID do usuário"):TR("Copy channel ID","Copiar ID do canal");
 return TR("View profile","Ver perfil");
}
static void vf_side_action(int i){
 if(strcmp(vf_side_uid,store_me_id())){vf_side_close();return;}
 channel ch=vf_side_ch;char gid[24];snprintf(gid,24,"%s",vf_side_gid);vf_side_close();
 if(vf_side_is_friend){if(i==0){s_friends_open=false;open_profile(ch.recipient_id,ch.name,ch.avatar);return;}set_toast(clipboard_set_utf8(ch.recipient_id)==0?TR("Copied to clipboard.","Copiado."):TR("Nothing to copy.","Nada para copiar."));return;}
 if(i==0){open_channel(&ch);return;}
 if(i==3&&ch.type==CH_DM){open_profile(ch.recipient_id,ch.name,ch.avatar);return;}
 char url[160];if(i==1)snprintf(url,sizeof url,"https://fluxer.com/channels/%s/%s",gid[0]?gid:"@me",ch.id);
 const char *value=i==1?url:ch.type==CH_DM?ch.recipient_id:ch.id;
 set_toast(value&&*value&&clipboard_set_utf8(value)==0?TR("Copied to clipboard.","Copiado."):TR("Nothing to copy.","Nada para copiar."));
}
static void vf_side_input(unsigned p){
 int n=vf_side_count();if(p&SCE_CTRL_CIRCLE){vf_side_close();return;}
 if(p&SCE_CTRL_UP)vf_side_sel=(vf_side_sel+n-1)%n;
 if(p&SCE_CTRL_DOWN)vf_side_sel=(vf_side_sel+1)%n;
 if(p&SCE_CTRL_CROSS)vf_side_action(vf_side_sel);
}
static void vf_side_touch(int x,int y,bool tap){
 if(!tap)return;int n=vf_side_count();if(x<230||x>=730||y<126||y>=190+n*54){vf_side_close();return;}
 if(y>=190)vf_side_action((y-190)/54);
}
static void vf_side_draw(void){
 int n=vf_side_count();ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,160));ui_rounded_rect(230,126,500,64+n*54,12,COL_SIDEBAR);
 ui_text_bold_clip(250,146,FS_HEADER,COL_TEXT_BRIGHT,vf_side_ch.name,460);
 for(int i=0;i<n;i++){int y=190+i*54;ui_rounded_rect(242,y,476,48,8,i==vf_side_sel?COL_SELECTED:COL_ELEVATED);ui_text_clip(258,y+12,FS_BODY,COL_TEXT_BRIGHT,vf_side_label(i),438);}
}
static int vf_side_open(const channel *ch,int is_friend){
 if(!ch||ch->hidden||(!is_friend&&ch->type==CH_CATEGORY))return 0;
 if((is_friend||ch->type==CH_DM)&&!ch->recipient_id[0])return 0;
 vf_side_ch=*ch;vf_side_is_friend=is_friend;vf_side_sel=0;vf_side_context=1;
 snprintf(vf_side_uid,24,"%s",store_me_id());snprintf(vf_side_gid,24,"%s",s_cur_guild_id);return 1;
}
int browser_long_press(int x,int y){
    char incoming[24];if(voice_incoming(incoming)||browser_video_modal_active()||audio_player_visible()||s_menu||vf_server_menu||vf_social_mode||vf_p2p_prompt||s_call_panel||s_pad_options||s_prof_open||s_lightbox_open||s_compose_active||s_attach_open||s_settings_open||s_discover_open||s_search_open||s_confirm_open||s_forward_open||s_mention_open||s_pins_open||s_inbox_mode||s_addserver_open||s_srvinfo_open||s_thr_open||s_rolepick_open||s_np_open)return -1;
    if(s_friends_open){if(s_friend_tab||s_group_mode||s_friend_edit)return -1;for(int i=0;i<s_friends_n;i++)if(x>=s_friend_hit_x0[i]&&x<s_friend_hit_x1[i]&&y>=s_friends_hit_y0[i]&&y<s_friends_hit_y1[i]){channel ch={0};snprintf(ch.recipient_id,24,"%s",s_friends[i].id);snprintf(ch.name,sizeof ch.name,"%s",s_friends[i].name);snprintf(ch.avatar,sizeof ch.avatar,"%s",s_friends[i].avatar);return vf_side_open(&ch,1)?4:-2;}return -2;}
    vf_like_mid[0]=0;
    if(x<RAIL_W&&y>=74&&y<SCREEN_H-112){for(int slot=0;slot<rail_n;slot++){int cy=RAIL_G0+slot*RAIL_PITCH-s_rail_scroll;if(cy>=76&&cy<=SCREEN_H-112&&y>cy-28&&y<cy+28&&rail_items[slot].gi>=0){return vf_server_open_context(rail_items[slot].gi)?2:-2;}}return false;}
    if(x>=RAIL_W&&x<g_msg_x&&!s_channels_collapsed){
        bool home=s_guild<0;int ry=LIST_TOP(home)-s_side_scroll;
        if(y<LIST_TOP(home)||y>=sidebar_bottom())return -2;
        for(int r=0;r<s_row_count;r++){int rh=sidebar_rowh(r,home);if(y>=ry&&y<ry+rh&&!s_rows[r].is_cat)return vf_side_open(s_rows[r].ch,0)?3:-2;ry+=rh;}
        return -2;
    }
    if(s_guild<0&&s_member_w&&x>=SCREEN_W-s_member_w&&y>=TOPBAR_H+8&&y<SCREEN_H-4){
        channel ch={0};int found=0,fc=0,ry=TOPBAR_H+8-s_member_scroll;
        store_lock();member_row *fr=store_friends(&fc);
        for(int pass=0;pass<2&&!found;pass++)for(int i=0;i<fc;i++){
            int offline=store_member_status(fr[i].id)<=0;if((pass==0)==offline)continue;
            if(y>=ry&&y<ry+28&&fr[i].id[0]){
                snprintf(ch.recipient_id,24,"%s",fr[i].id);snprintf(ch.name,sizeof ch.name,"%s",fr[i].text);snprintf(ch.avatar,sizeof ch.avatar,"%s",fr[i].avatar);found=1;break;
            }ry+=28;
        }store_unlock();return found&&vf_side_open(&ch,1)?4:-2;
    }
    if(!s_have_open||x<g_msg_x||x>=SCREEN_W-s_member_w||y<TOPBAR_H||y>=CHAT_BOTTOM)return -2;
    for(int i=0;i<s_nmhit;i++){msg_hit *hb=&s_mhit[i];if(y<hb->y0||y>=hb->y1)continue;
        snprintf(s_act_msg,sizeof s_act_msg,"%s",hb->id);s_act_own=hb->own;s_menu=1;s_menu_sel=0;s_menu_x=x;s_menu_y=y;console_logf("[touch] message context opened");return 1;}
    return -3;
}
void browser_touch(int x, int y, int dy, bool tap)
{''')
gp_replace('if(vf_server_double(gi))return;\n                        if (s_guild != gi)', 'if (s_guild != gi)')
gp_replace('                    snprintf(s_act_msg, sizeof(s_act_msg), "%s", hb->id);\n                    s_act_own = hb->own;\n                    s_menu = 1; s_menu_sel = 0; s_menu_x = x; s_menu_y = y;', '                    vf_message_tap(hb->id);')
gp_replace('    // Modal while composing: the inline keyboard owns input;', '    if(!tap)vf_like_mid[0]=0;\n    // Modal while composing: the inline keyboard owns input;')
# Fix menu clipping and add a simple dim/focus overlay, no extra framebuffer.
gp_replace('int w = 340, rowh = 30, h = n * rowh + 12;', 'int w = 340, rowh = 30; if(n>0&&n*rowh+12>SCREEN_H-TOPBAR_H-12)rowh=(SCREEN_H-TOPBAR_H-24)/n;int h=n*rowh+12;')
gp_replace('        ui_rect(x + 3, yy + 4, w, h, RGBA8(0,0,0,0x60));  // shadow','        ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,120));\n        for(int k=0;k<s_nmhit;k++)if(!strcmp(s_mhit[k].id,s_act_msg)){int y0=s_mhit[k].y0>TOPBAR_H?s_mhit[k].y0:TOPBAR_H,y1=s_mhit[k].y1<CHAT_BOTTOM?s_mhit[k].y1:CHAT_BOTTOM;if(y1>y0){ui_rect(g_msg_x,y0,3,y1-y0,COL_BLURPLE);ui_rect(g_msg_x,y0,SCREEN_W-g_msg_x,1,COL_BLURPLE);ui_rect(g_msg_x,y1-1,SCREEN_W-g_msg_x,1,COL_BLURPLE);}break;}\n        ui_rect(x + 3, yy + 4, w, h, RGBA8(0,0,0,0x60));  // shadow')
# Existing jump already loads around the original message. Add a one-shot highlight
# when it is found, and explicit failure if the completed history lacks it.
gp_replace('static char     s_pin_anchor[24];', 'static long long vf_jump_highlight_until;\nstatic char vf_jump_highlight[24];\nstatic char     s_pin_anchor[24];')
gp_replace('if (!found) return;\n    snprintf(s_jump_to, sizeof(s_jump_to), "%s", mid);','if (!found){set_toast(TR("Message unavailable","Mensagem indisponível"));return;}\n    vf_jump_highlight[0]=0;vf_jump_highlight_until=0;\n    snprintf(s_jump_to, sizeof(s_jump_to), "%s", mid);')
gp_replace('s_msg_scroll = above - 40; found = 1; break;\n            }\n            above += s_bh[i];\n        }\n        if (found)', 's_msg_scroll = above - 40; found = 1;if(strcmp(vf_jump_highlight,s_pin_anchor)){snprintf(vf_jump_highlight,24,"%s",s_pin_anchor);vf_jump_highlight_until=now_ms()+2200;}break;\n            }\n            above += s_bh[i];\n        }\n        if (found)')
gp_replace('            // Gold tint + left border when the message @-mentions you.', '            if(vf_jump_highlight_until>now_ms()&&!strcmp(vf_jump_highlight,msgs[i].id)){ui_rect(g_msg_x,y-2,msg_w,block_h,RGBA8(57,48,103,255));ui_rect(g_msg_x,y-2,3,block_h,COL_BLURPLE);}\n            // Gold tint + left border when the message @-mentions you.')
p.write_text(s)


# Voice channel confirmation; the Chat action loads the same real channel ID.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static void open_channel(const channel *c)\n{',r'''static int vf_voice_preview,vf_voice_chat_open,vf_voice_preview_sel,vf_voice_preview_mute=1,vf_voice_preview_deaf;
static char vf_voice_preview_gid[24],vf_voice_apply_cid[24];
static channel vf_voice_preview_ch;
static long long vf_voice_apply_until;
static int vf_voice_apply_mute,vf_voice_apply_deaf;
static void vf_voice_preview_open(const channel *c){
    vf_voice_preview_ch=*c;snprintf(vf_voice_preview_gid,24,"%s",s_cur_guild_id);vf_voice_preview=1;vf_voice_preview_sel=0;vf_voice_preview_mute=1;vf_voice_preview_deaf=0;
}
static void open_channel(const channel *c)
{''')
gp_replace('if (c->type == CH_VOICE) {','if (c->type == CH_VOICE && !vf_voice_chat_open) {')
gp_replace('if (voice_active() && strcmp(voice_channel_id(), c->id) == 0) {return;}\n        else {s_call_panel=false;s_call_controls=false;s_call_hang_armed=0;vf_join_channel(s_cur_guild_id,c->id);}', 'if (voice_active() && strcmp(voice_channel_id(), c->id) == 0) {s_call_panel=true;return;}\n        vf_voice_preview_open(c);')
gp_replace('static const channel *selected_channel(void)',r'''static void vf_voice_preview_action(int i){
    if(i==1){vf_voice_preview_mute=!vf_voice_preview_mute;return;}
    if(i==2){vf_voice_preview_deaf=!vf_voice_preview_deaf;return;}
    channel copy=vf_voice_preview_ch;vf_voice_preview=0;
    if(i==3){vf_voice_chat_open=1;open_channel(&copy);vf_voice_chat_open=0;return;}
    if(i==0&&!__atomic_load_n(&vf_join_busy,__ATOMIC_ACQUIRE)){
        snprintf(vf_voice_apply_cid,24,"%s",copy.id);vf_voice_apply_until=now_ms()+45000;vf_voice_apply_mute=vf_voice_preview_mute;vf_voice_apply_deaf=vf_voice_preview_deaf;
        vf_join_channel(vf_voice_preview_gid,copy.id);
    }
}
static void vf_voice_preview_pump(void){
    if(!vf_voice_apply_cid[0])return;
    if(now_ms()>=vf_voice_apply_until){vf_voice_apply_cid[0]=0;return;}
    if(voice_active()&&voice_media_ready()&&!strcmp(voice_channel_id(),vf_voice_apply_cid)){
        vf_voice_apply_cid[0]=0;voice_set_deafened(vf_voice_apply_deaf);
        voice_set_muted(vf_voice_apply_mute||vf_voice_apply_deaf);
    }
}
static void vf_voice_preview_input(unsigned p){
    if(p&SCE_CTRL_CIRCLE){vf_voice_preview=0;return;}
    if(p&(SCE_CTRL_UP|SCE_CTRL_LEFT))vf_voice_preview_sel=(vf_voice_preview_sel+3)%4;
    if(p&(SCE_CTRL_DOWN|SCE_CTRL_RIGHT))vf_voice_preview_sel=(vf_voice_preview_sel+1)%4;
    if(p&SCE_CTRL_CROSS)vf_voice_preview_action(vf_voice_preview_sel);
}
static void vf_voice_preview_touch(int x,int y,bool tap){
    if(!tap)return;if(x<160||x>=800||y<144||y>=428){vf_voice_preview=0;return;}
    if(y>=205&&y<269){vf_voice_preview_action(0);return;}
    if(y>=289&&y<412){int i=(x-180)/200;if(x>=180&&i<3)vf_voice_preview_action(i+1);}
}
static void vf_voice_preview_draw(void){
    ui_rect(0,0,SCREEN_W,SCREEN_H,RGBA8(0,0,0,160));ui_rounded_rect(160,144,640,284,14,COL_SIDEBAR);
    ui_rounded_rect(458,153,44,4,2,COL_DIVIDER);ui_text_bold_clip(182,171,FS_HEADER,COL_TEXT_BRIGHT,vf_voice_preview_ch.name,600);
    ui_rounded_rect(180,205,600,64,10,vf_voice_preview_sel==0?COL_SELECTED:COL_BLURPLE);
    ui_text_clip(202,227,FS_BODY,COL_WHITE,TR("Connect to voice chat","Conectar ao chat de voz"),554);
    const char *label[]={vf_voice_preview_mute?TR("Unmute microphone","Ativar microfone"):TR("Mute","Silenciar"),vf_voice_preview_deaf?TR("Enable audio","Ativar áudio"):TR("Disable audio","Desativar áudio"),TR("Chat","Chat")};
    phosphor_icon ico[]={vf_voice_preview_mute?PI_MICROPHONE_SLASH:PI_MICROPHONE,vf_voice_preview_deaf?PI_HEADPHONES_SLASH:PI_HEADPHONES,PI_CHAT_CIRCLE};
    for(int i=0;i<3;i++){int x=180+i*200;ui_rounded_rect(x,289,192,123,10,vf_voice_preview_sel==i+1?COL_SELECTED:COL_ELEVATED);pi_draw(ico[i],x+96,326,34,COL_TEXT_BRIGHT);ui_text_clip(x+10,374,FS_SMALL,COL_TEXT_BRIGHT,label[i],172);}
}
static const channel *selected_channel(void)''')
gp_replace('void browser_input(unsigned pressed, unsigned held, int ly)\n{','void browser_input(unsigned pressed, unsigned held, int ly)\n{\n    if(vf_voice_preview){vf_voice_preview_input(pressed);return;}')
gp_replace('void browser_touch(int x, int y, int dy, bool tap)\n{','void browser_touch(int x, int y, int dy, bool tap)\n{\n    if(vf_voice_preview){vf_voice_preview_touch(x,y,tap);return;}')
gp_replace('void browser_draw(void)\n{','void browser_draw(void)\n{')
# Draw over existing chat rather than blanking it. Put this above the existing action menu.
gp_replace('    draw_action_menu();','    draw_action_menu();if(vf_voice_preview)vf_voice_preview_draw();')
gp_replace('    vf_social_poll();vf_social_typing_pump();','    vf_social_poll();vf_social_typing_pump();vf_voice_preview_pump();')
gp_replace('||s_menu||vf_server_menu||vf_social_mode','||s_menu||vf_voice_preview||vf_side_context||vf_server_menu||vf_social_mode')
# Refresh and reply navigation in voice text chat must not reopen voice confirmation.
gp_replace('void vf_browser_refresh(void){if(s_have_open){channel c=s_open_ch;open_channel(&c);}','void vf_browser_refresh(void){if(s_have_open){channel c=s_open_ch;vf_voice_chat_open=c.type==CH_VOICE;open_channel(&c);vf_voice_chat_open=0;}')
gp_replace('    open_channel(&pc);\n}', '    vf_voice_chat_open=pc.type==CH_VOICE;open_channel(&pc);vf_voice_chat_open=0;\n}')
p.write_text(s)


# Official slowmode: query on channel switch and periodically, never on draw.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static int submit_message(const char *text)\n{',r'''static int vf_slow_busy,vf_slow_done,vf_slow_rc,vf_slow_sec,vf_slow_retry,vf_slow_bypass,vf_slow_active,vf_slow_known;
static char vf_slow_cid[24],vf_slow_uid[24],vf_slow_job_cid[24],vf_slow_job_uid[24];
static long long vf_slow_until,vf_slow_poll_at;
static int vf_slow_worker(SceSize n,void *arg){
    (void)n;(void)arg;
    vf_slow_rc=vf_slowmode_state(vf_slow_job_cid,&vf_slow_sec,&vf_slow_retry,&vf_slow_bypass);
    __atomic_store_n(&vf_slow_done,1,__ATOMIC_RELEASE);return sceKernelExitDeleteThread(0);
}
static void vf_slow_pump(void){
    const char *cid=s_have_open&&s_open_gid[0]?s_open_ch.id:"";const char *uid=store_me_id();if(!uid)uid="";
    long long t=now_ms();
    if(strcmp(cid,vf_slow_cid)||strcmp(uid,vf_slow_uid)){snprintf(vf_slow_cid,24,"%s",cid);snprintf(vf_slow_uid,24,"%s",uid);vf_slow_active=vf_slow_known=0;vf_slow_until=vf_slow_poll_at=0;}
    if(vf_slow_busy&&__atomic_load_n(&vf_slow_done,__ATOMIC_ACQUIRE)){
        vf_slow_busy=0;
        if(!strcmp(vf_slow_cid,vf_slow_job_cid)&&!strcmp(vf_slow_uid,vf_slow_job_uid)){
            if(vf_slow_rc==0){vf_slow_known=1;vf_slow_active=vf_slow_sec;vf_slow_until=t+vf_slow_retry;}
            else{vf_slow_known=0;vf_slow_active=0;vf_slow_until=0;}
        }
    }
    if(!*cid||!*uid||vf_slow_busy||t<vf_slow_poll_at)return;
    vf_slow_poll_at=t+15000;snprintf(vf_slow_job_cid,24,"%s",cid);snprintf(vf_slow_job_uid,24,"%s",uid);
    SceUID th=sceKernelCreateThread("vf_slowmode",vf_slow_worker,0x65,0x40000,0,SCE_KERNEL_CPU_MASK_USER_1,NULL);
    if(th<0)return;vf_slow_busy=1;__atomic_store_n(&vf_slow_done,0,__ATOMIC_RELEASE);
    if(sceKernelStartThread(th,0,NULL)<0){sceKernelDeleteThread(th);vf_slow_busy=0;}
}
static int vf_slow_remaining(void){
    long long t=now_ms();return vf_slow_known&&vf_slow_until>t?(int)((vf_slow_until-t+999)/1000):0;
}
static int submit_message(const char *text)
{
    if(!strcmp(s_compose_cid,vf_slow_cid)&&!strcmp(vf_slow_uid,store_me_id())&&vf_slow_remaining()){set_toast(TR("Slow mode: wait before sending","Modo lento: aguarde para enviar"));return 0;}''')
gp_replace('    vf_social_poll();vf_social_typing_pump();vf_voice_preview_pump();','    vf_social_poll();vf_social_typing_pump();vf_voice_preview_pump();vf_slow_pump();')
gp_replace('        int rc=__atomic_load_n(&s_send_result,__ATOMIC_RELAXED);','        int rc=__atomic_load_n(&s_send_result,__ATOMIC_RELAXED);vf_slow_poll_at=0;')
gp_replace('    ui_rect(g_msg_x,COMPOSE_TOP,msg_w,COMPOSE_H,COL_CHAT);',r'''    if(vf_slow_known&&vf_slow_active&&s_have_open&&!strcmp(vf_slow_cid,s_open_ch.id)){
        char slow[96];int remain=vf_slow_remaining();if(remain)snprintf(slow,sizeof slow,TR("Slow mode enabled · %ds","Modo lento ativado · %ds"),remain);
        else snprintf(slow,sizeof slow,"%s",TR("Slow mode enabled","Modo lento ativado"));
        int width=ui_text_w(FS_TINY,slow);int x=g_msg_x+msg_w-width-28;if(x<g_msg_x+20)x=g_msg_x+20;
        ui_rect(x-20,CHAT_BOTTOM,msg_w-(x-g_msg_x)+20,28,COL_CHAT);ui_text_clip(x,CHAT_BOTTOM+3,FS_TINY,COL_TEXT_MUTED,slow,g_msg_x+msg_w-x-6);
    }
    ui_rect(g_msg_x,COMPOSE_TOP,msg_w,COMPOSE_H,COL_CHAT);''')
p.write_text(s)


# Context overlay supports sidebar channels, DMs and the full friend list.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static int  s_menu = 0;', 'static int vf_side_context;\nstatic void vf_side_input(unsigned p);\nstatic void vf_side_touch(int x,int y,bool tap);\nstatic void vf_side_draw(void);\nstatic int  s_menu = 0;')
gp_replace('void browser_input(unsigned pressed, unsigned held, int ly)\n{','void browser_input(unsigned pressed, unsigned held, int ly)\n{\n    if(vf_side_context){vf_side_input(pressed);return;}')
gp_replace('void browser_touch(int x, int y, int dy, bool tap)\n{','void browser_touch(int x, int y, int dy, bool tap)\n{\n    if(vf_side_context){vf_side_touch(x,y,tap);return;}')
gp_replace('    if (s_menu)           return true;','    if (s_menu||vf_side_context) return true;')
gp_replace('        draw_friends();draw_confirm();draw_toast();','        draw_friends();draw_confirm();if(vf_side_context)vf_side_draw();draw_toast();')
gp_replace('    draw_action_menu();if(vf_voice_preview)vf_voice_preview_draw();','    draw_action_menu();if(vf_voice_preview)vf_voice_preview_draw();')
gp_replace('    draw_inline_composer();  // on top: the live message box under the keyboard','    if(vf_side_context)vf_side_draw();\n    draw_inline_composer();  // on top: the live message box under the keyboard')
p.write_text(s)


# Reply layout and return navigation; reserve separate font-aware preview line.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('typedef struct { int y0, y1; char cid[24], mid[24]; } reply_hit;', 'typedef struct { int y0, y1; char cid[24], mid[24], source[24]; } reply_hit;')
gp_replace('static char     s_pin_anchor[24];', 'static char vf_reply_return_cid[24],vf_reply_return_mid[24];\nstatic char     s_pin_anchor[24];')
gp_replace('    int line_h  = FS_BODY+(compact?3:6);', '    int reply_h=FS_SMALL+12;\n    int line_h  = FS_BODY+(compact?5:8);')
gp_replace('(msgs[i].is_reply ? 26 : 0)', '(msgs[i].is_reply ? reply_h : 0)') if s.count('(msgs[i].is_reply ? 26 : 0)')==1 else None
s=s.replace('(msgs[i].is_reply ? 26 : 0)','(msgs[i].is_reply ? reply_h : 0)')
gp_replace('                    ui_text_bold(rx, y, FS_SMALL, COL_TEXT, msgs[i].reply_author);\n                    int raw = ui_text_bold_w(FS_SMALL, msgs[i].reply_author);', '                    int room=(txt_x+tw-rx)/2;if(room<20)room=20;\n                    ui_text_bold_clip(rx,y,FS_SMALL,COL_TEXT,msgs[i].reply_author,room);\n                    int raw=ui_text_bold_w(FS_SMALL,msgs[i].reply_author);if(raw>room)raw=room;')
gp_replace('rh->y0 = y - 2; rh->y1 = y + 26;', 'rh->y0 = y; rh->y1 = y + reply_h;\n                        snprintf(rh->source,24,"%s",msgs[i].id);')
gp_replace('my = y + 26;', 'my = y + reply_h;')
gp_replace('                    jump_to_message(s_rephit[i].cid, s_rephit[i].mid); return;', '                    snprintf(vf_reply_return_cid,24,"%s",s_rephit[i].cid);snprintf(vf_reply_return_mid,24,"%s",s_rephit[i].source);\n                    jump_to_message(s_rephit[i].cid, s_rephit[i].mid); return;')
gp_replace('                s_want_bottom = true; s_want_unread = false; return;', '                if(vf_reply_return_mid[0]&&s_have_open&&!strcmp(vf_reply_return_cid,s_open_ch.id)){char cid[24],mid[24];snprintf(cid,24,"%s",vf_reply_return_cid);snprintf(mid,24,"%s",vf_reply_return_mid);vf_reply_return_mid[0]=0;jump_to_message(cid,mid);return;}\n                vf_reply_return_mid[0]=0;s_pin_anchor[0]=0;s_want_bottom = true; s_want_unread = false; return;')
gp_replace('s_jump_show = (max_scroll > 0 && s_msg_scroll < max_scroll - 60);','s_jump_show = (max_scroll > 0 && s_msg_scroll < max_scroll - 60)||(vf_reply_return_mid[0]&&s_have_open&&!strcmp(vf_reply_return_cid,s_open_ch.id));')
gp_replace('s_msg_scroll -= dy;  // content follows the finger','s_msg_scroll -= (dy*3)/2;  // faster direct scrolling, no artificial frame delay')
p.write_text(s)


p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('                    ui_text_clip(rx + raw + 8, y, FS_SMALL, COL_TEXT_MUTED,\n                                 msgs[i].reply_content,',r'''                    char preview[256];snprintf(preview,sizeof preview,"%s",msgs[i].reply_content);
                    for(char *q=preview;*q;q++)if(*q=='\n'||*q=='\r'||*q=='\t')*q=' ';
                    ui_text_clip(rx + raw + 8, y, FS_SMALL, COL_TEXT_MUTED,
                                 preview,''')
p.write_text(s)


# Large touch-first contextual message menu; fixed 54px hitboxes, scroll instead of compress.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static int  s_menu = 0;', 'static int vf_menu_scroll;\nstatic int  s_menu = 0;')
gp_replace('s_menu=1;s_menu_sel=0;s_menu_x=x;s_menu_y=y;', 's_menu=1;s_menu_sel=0;vf_menu_scroll=0;s_menu_x=x;s_menu_y=y;')
gp_replace('int w = 340, rowh = 30; if(n>0&&n*rowh+12>SCREEN_H-TOPBAR_H-12)rowh=(SCREEN_H-TOPBAR_H-24)/n;int h=n*rowh+12;', 'int w=620,rowh=54,visible=n<7?n:7,h=visible*rowh+68;')
gp_replace('        int x = s_menu_x, yy = s_menu_y;\n        if (x + w > SCREEN_W - 8) x = SCREEN_W - 8 - w;\n        if (yy + h > SCREEN_H - 8) yy = SCREEN_H - 8 - h;\n        if (yy < TOPBAR_H + 4) yy = TOPBAR_H + 4;\n        s_menu_rx = x;', '        int x=(SCREEN_W-w)/2,yy=(SCREEN_H-h)/2;\n        s_menu_rx = x;') if s.count('        int x = s_menu_x, yy = s_menu_y;\n        if (x + w > SCREEN_W - 8) x = SCREEN_W - 8 - w;\n        if (yy + h > SCREEN_H - 8) yy = SCREEN_H - 8 - h;\n        if (yy < TOPBAR_H + 4) yy = TOPBAR_H + 4;\n        s_menu_rx = x;')==1 else None
a=s.index('int w=620,rowh=54')
b=s.index('s_menu_rx = x;',a)
if 'int x = s_menu_x' in s[a:b]:
    z=s.index('int x = s_menu_x',a)
    s=s[:z]+'int x=(SCREEN_W-w)/2,yy=(SCREEN_H-h)/2;\n        '+s[b:]
gp_replace('        if (s_menu_sel >= n) s_menu_sel = n - 1;\n        for (int i = 0; i < n; i++) {\n            int ry = yy + 6 + i * rowh;\n            if (i == s_menu_sel) ui_rounded_rect(x + 4, ry, w - 8, rowh - 2, 6, COL_SELECTED);\n            unsigned col = (s_menu_acts[i]==ACT_DELETE) ? COL_RED : COL_TEXT;\n            ui_text_clip(x+14,ry+7,FS_CHANNEL,col,items[i],w-28);\n        }',r'''        if(s_menu_sel>=n)s_menu_sel=n-1;
        int max=(n-visible)*rowh;if(vf_menu_scroll<0)vf_menu_scroll=0;if(vf_menu_scroll>max)vf_menu_scroll=max;
        int first=vf_menu_scroll/rowh;
        ui_text_bold_clip(x+20,yy+14,FS_HEADER,COL_TEXT_BRIGHT,TR("Message actions","Ações da mensagem"),w-80);
        for(int k=0;k<visible&&first+k<n;k++){
            int i=first+k,ry=yy+58+k*rowh;
            unsigned col=s_menu_acts[i]==ACT_DELETE||s_menu_acts[i]==ACT_REPORT?COL_RED:COL_TEXT_BRIGHT;
            ui_rounded_rect(x+12,ry,w-24,49,9,i==s_menu_sel?COL_SELECTED:COL_SIDEBAR);
            pi_draw(s_menu_acts[i]==ACT_REACT?PI_SMILEY:s_menu_acts[i]==ACT_REPLY?PI_CHAT_CIRCLE:s_menu_acts[i]==ACT_PIN?PI_PUSH_PIN:PI_LIST,x+38,ry+25,24,col);
            ui_text_clip(x+62,ry+12,FS_BODY,col,items[i],w-88);
        }
        if(n>visible){int bh=visible*rowh,th=bh*visible/n;ui_rect(x+w-7,yy+58+(bh-th)*first/(n-visible),3,th,COL_TEXT_MUTED);}''')
gp_replace('            int row = (y - (s_menu_ry + 6)) / s_menu_rowh;\n            if (row >= 0 && row < s_menu_rows) menu_do(row);','            if(y>=s_menu_ry+58&&y<s_menu_ry+58+7*s_menu_rowh){int row=vf_menu_scroll/s_menu_rowh+(y-s_menu_ry-58)/s_menu_rowh;if(row>=0&&row<s_menu_rows)menu_do(row);}')
gp_replace('    if (!tap && s_menu == 3)', '    if(!tap&&s_menu==1){vf_menu_scroll-=dy;int max=(s_menu_rows>7?s_menu_rows-7:0)*54;if(vf_menu_scroll<0)vf_menu_scroll=0;if(vf_menu_scroll>max)vf_menu_scroll=max;return;}\n    if (!tap && s_menu == 3)')
gp_replace('        if (pressed & SCE_CTRL_CROSS) {\n            if (s_menu == 1) menu_do(s_menu_sel);','        if(s_menu==1&&(pressed&(SCE_CTRL_UP|SCE_CTRL_DOWN|SCE_CTRL_LEFT|SCE_CTRL_RIGHT))){int first=vf_menu_scroll/54;if(s_menu_sel<first)vf_menu_scroll=s_menu_sel*54;else if(s_menu_sel>=first+7)vf_menu_scroll=(s_menu_sel-6)*54;}\n        if (pressed & SCE_CTRL_CROSS) {\n            if (s_menu == 1) menu_do(s_menu_sel);')
# Widen side context menus and use large icons.
gp_replace('if(x<230||x>=730||y<126||y>=190+n*54)', 'if(x<170||x>=790||y<96||y>=164+n*64)')
gp_replace('if(y>=190)vf_side_action((y-190)/54);','if(y>=164)vf_side_action((y-164)/64);')
gp_replace('ui_rounded_rect(230,126,500,64+n*54,12,COL_SIDEBAR);','ui_rounded_rect(170,96,620,68+n*64,14,COL_SIDEBAR);')
gp_replace('ui_text_bold_clip(250,146,FS_HEADER,COL_TEXT_BRIGHT,vf_side_ch.name,460);','ui_text_bold_clip(192,116,FS_HEADER,COL_TEXT_BRIGHT,vf_side_ch.name,576);')
gp_replace('for(int i=0;i<n;i++){int y=190+i*54;ui_rounded_rect(242,y,476,48,8,i==vf_side_sel?COL_SELECTED:COL_ELEVATED);ui_text_clip(258,y+12,FS_BODY,COL_TEXT_BRIGHT,vf_side_label(i),438);}', 'for(int i=0;i<n;i++){int y=164+i*64;ui_rounded_rect(182,y,596,58,9,i==vf_side_sel?COL_SELECTED:COL_ELEVATED);pi_draw(i==0?PI_CHAT_CIRCLE:PI_LIST,210,y+29,26,COL_TEXT_BRIGHT);ui_text_clip(238,y+17,FS_BODY,COL_TEXT_BRIGHT,vf_side_label(i),520);}')
p.write_text(s)


# Keep the full animation timeline under the existing texture budget: sample
# throughout the animation, not just its first MAX_FRAMES frames.
p=Path("upstream/src/ui/imagecache.c")
s=p.read_text()
gp_replace('if(++frames>MAX_FRAMES||(long long)w*h*frames*4>4*1024*1024)return 0;', 'if(++frames>96||(long long)w*h*frames*4>12*1024*1024)return 0;')
a=s.index('    int nf = frames;',s.index('static int gif_to_rgba'))
b=s.index('\n    return nf;',a)
s=s[:a]+r'''    int nf=frames<MAX_FRAMES?frames:MAX_FRAMES;
    long long budget=1024*1024;int by=(int)(budget/((long long)w*h));if(nf>by)nf=by;if(nf<1)nf=1;
    size_t stride=(size_t)w*h*4;
    /* Compact the selected frames in place; aggregate intervening delays. */
    for(int k=0;k<nf;k++){
        int first=k*frames/nf,last=(k+1)*frames/nf,ms=0;
        for(int f=first;f<last;f++){int dt=delays?delays[f]:100;ms+=dt<20?100:dt>10000?10000:dt;}
        if(first!=k)memmove(data+(size_t)k*stride,data+(size_t)first*stride,stride);
        e->rgba_delay[k]=ms;
    }
    free(delays);unsigned char *small=realloc(data,(size_t)nf*stride);
    e->rgba=small?small:data;e->rgba_w=w;e->rgba_h=h;e->rgba_n=nf;'''+s[b:]
a=s.index('    int nf = (int)info.frame_count;',s.index('static int webp_to_rgba'))
b=s.index('\n    WebPAnimDecoderDelete(dec);',a)
s=s[:a]+r'''    int total=(int)info.frame_count;
    if(total<1||total>240||(long long)w*h*total>32000000){WebPAnimDecoderDelete(dec);return static_to_rgba(e,bytes,nb);}
    int nf=total<MAX_FRAMES?total:MAX_FRAMES;
    long long budget=1024*1024;int by=(int)(budget/((long long)w*h));if(nf>by)nf=by;if(nf<1)nf=1;
    size_t stride=(size_t)w*h*4;
    unsigned char *out=malloc((size_t)nf*stride);if(!out){WebPAnimDecoderDelete(dec);return 0;}
    int made=0,prev=0,slot=0;
    memset(e->rgba_delay,0,sizeof e->rgba_delay);
    for(int f=0;f<total;f++){
        uint8_t *buf=NULL;int ts=0;if(!WebPAnimDecoderGetNext(dec,&buf,&ts))break;
        if(slot+1<nf&&f>=(slot+1)*total/nf)slot++;
        if(f==slot*total/nf){memcpy(out+(size_t)slot*stride,buf,stride);made=slot+1;}
        int dt=ts-prev;prev=ts;e->rgba_delay[slot]+=dt<20?100:dt>10000?10000:dt;
    }'''+s[b:]
# If the source exceeded the safety budget, retain its first image rather than
# claim a truncated sequence is the whole animation.
p.write_text(s)


# Video-reference visual parity (native Vita, 960x544).
# Preserve the light theme, font profiles, existing actions and touch ownership.
p=Path("upstream/src/ui/theme.c")
s=p.read_text()
a=s.index('static const cl_palette PAL_DARK = {')
b=s.index('\n};',a)
part=s[a:b]
import re
# Flat neutral charcoal matching the reference desktop theme; no expensive gradients.
vf_palette={'guildbar':(16,17,20),'sidebar':(23,24,28),'chat':(27,30,35),'topbar':(27,30,35),'elevated':(35,37,43),'hover':(39,42,48),'selected':(47,50,57),'divider':(43,46,52),'text':(220,222,227),'text_bright':(242,243,245),'text_muted':(155,163,175)}
for key,(r,g,bv) in vf_palette.items():
    pattern=r'(\.'+key+r'\s*=\s*)RGBA8\([^\n]+\)'
    part,n=re.subn(pattern,lambda m:m.group(1)+f'RGBA8(0x{r:02x}, 0x{g:02x}, 0x{bv:02x}, 0xFF)',part)
    if n!=1:raise SystemExit('visual palette missing '+key)
s=s[:a]+part+s[b:]
p.write_text(s)

p=Path("upstream/src/ui/browser.c")
s=p.read_text()
# Keep existing measured hit regions, but give the message column more width.
gp_replace('#define SIDE_W_LARGE 266','#define SIDE_W_LARGE 246')
gp_replace('#define SIDE_W_NORMAL 230','#define SIDE_W_NORMAL 214')
gp_replace('#define MEMBER_W   192','#define MEMBER_W   184')
gp_replace('#define TOPBAR_SLOT 44','#define TOPBAR_SLOT 36')
gp_replace('#define LIST_TOP(home) (TOPBAR_H+8+((home)?HOME_QUICK_H:0))','static int vf_banner_h;\n#define LIST_TOP(home) (TOPBAR_H+8+((home)?HOME_QUICK_H:vf_banner_h))')
# Reserve banner geometry before building rows and use the same LIST_TOP for tap/hold/scroll.
# Both input and drawing build sidebar rows; keep geometry identical in both.
old='    build_rows(g, home);'
if s.count(old)!=2:raise SystemExit('expected input and draw sidebar row builders')
s=s.replace(old,'    vf_banner_h=(!home&&g&&g->banner[0])?96:0;\n    build_rows(g, home);')
gp_replace('float srch = TOPBAR_H / s; if (srch > th) srch = th;  // crop to header','float srch = (TOPBAR_H+vf_banner_h) / s; if (srch > th) srch = th;')
gp_replace('ui_rect(SIDE_X, TOPBAR_H - 22, SIDE_W, 22, 0x99000000u);  // scrim','ui_rect(SIDE_X, 0, SIDE_W, TOPBAR_H, 0x99000000u);  // legible server name')
gp_replace('ui_rect(SIDE_X, TOPBAR_H, SIDE_W, 1, COL_GUILDBAR);','ui_rect(SIDE_X,TOPBAR_H+vf_banner_h,SIDE_W,1,COL_DIVIDER);')
# Match the reference's continuous composer while preserving existing touch slots.
gp_replace('    ui_rounded_rect(left,compose_y,slot-4,h,9,COL_ELEVATED);','    ui_rounded_rect(left,compose_y,right-left,h,12,COL_ELEVATED);')
gp_replace('        ui_rounded_rect(inputx,compose_y,inputw,h,9,COL_ELEVATED);','        /* shared composer surface, same input hit rectangle */')
gp_replace('        ui_rounded_rect(x,compose_y,slot-4,h,9,i==1?COL_BLURPLE:COL_ELEVATED);','        if(i==1)ui_rounded_rect(x+2,compose_y+3,slot-8,h-6,9,COL_BLURPLE);')
# Use a full-height role-grouped sidebar, sourced from the existing Gateway snapshot.
# No synthetic role names, counts, presence or colors.
a=s.index('static void draw_members(void)\n{')
s=s[:a]+r'''static vf_guild_row vf_inline_members[VF_GUILD_ROWS];
static char vf_inline_gid[24],vf_inline_cid[24],vf_inline_uid[24];
static int vf_inline_n=-1,vf_inline_total,vf_inline_online;
static unsigned long long vf_inline_refresh;
static void vf_inline_members_sync(void){
    if(!s_have_open||!s_open_gid[0]||s_guild<0)return;
    char uid[24];snprintf(uid,24,"%s",store_me_id());
    int change=strcmp(vf_inline_gid,s_open_gid)||strcmp(vf_inline_cid,s_open_ch.id)||strcmp(vf_inline_uid,uid);
    if(change){snprintf(vf_inline_gid,24,"%s",s_open_gid);snprintf(vf_inline_cid,24,"%s",s_open_ch.id);snprintf(vf_inline_uid,24,"%s",uid);s_member_scroll=0;vf_inline_n=-1;vf_inline_refresh=0;}
    unsigned long long now=now_ms();
    if(!vf_inline_refresh||now-vf_inline_refresh>=1000){
        vf_inline_n=vf_guild_panel_snapshot(uid,vf_inline_gid,vf_inline_cid,vf_inline_members,&vf_inline_total,&vf_inline_online);
        if(vf_inline_n<0&&(change||!vf_inline_refresh))vf_guild_panel_request(vf_inline_gid,vf_inline_cid);
        vf_inline_refresh=now;
    }
}
static unsigned vf_inline_color(const char *id){
    if(vf_inline_n<=0||strcmp(vf_inline_gid,s_open_gid)||strcmp(vf_inline_cid,s_open_ch.id)||strcmp(vf_inline_uid,store_me_id()))return COL_TEXT_BRIGHT;
    for(int i=0;i<vf_inline_n;i++)if(vf_inline_members[i].kind==2&&!strcmp(vf_inline_members[i].id,id))return vf_inline_members[i].rgb?vf_role_color(vf_inline_members[i].rgb):COL_TEXT_BRIGHT;
    return COL_TEXT_BRIGHT;
}
static int vf_inline_member_h(int i){return vf_inline_members[i].kind==1?32:44;}
static int vf_inline_members_draw(void){
    if(vf_inline_n<0||!s_have_open||strcmp(vf_inline_gid,s_open_gid)||strcmp(vf_inline_cid,s_open_ch.id)||strcmp(vf_inline_uid,store_me_id()))return 0;
    int x=SCREEN_W-MEMBER_W,top=TOPBAR_H+8,bot=SCREEN_H-4,total=0;
    ui_rect(x,0,MEMBER_W,SCREEN_H,COL_SIDEBAR);ui_rect(x,0,1,SCREEN_H,COL_DIVIDER);
    for(int i=0;i<vf_inline_n;i++)total+=vf_inline_member_h(i);
    s_member_max=total>bot-top?total-(bot-top):0;if(s_member_scroll>s_member_max)s_member_scroll=s_member_max;if(s_member_scroll<0)s_member_scroll=0;
    int y=top-s_member_scroll;
    for(int i=0;i<vf_inline_n;i++){
        vf_guild_row *r=&vf_inline_members[i];int h=vf_inline_member_h(i);
        if(y>=top&&y+h<=bot){
            if(r->kind==1){char label[440];const char *name=!strcmp(r->id,"online")?TR("Online","Online"):!strcmp(r->id,"offline")?TR("Offline","Offline"):r->label;snprintf(label,sizeof label,"%s — %d",name,r->count);ui_text_bold_clip(x+10,y+7,FS_TINY,COL_TEXT_MUTED,label,MEMBER_W-20);}
            else if(r->kind==2){
                char url[160];if(r->avatar[0])snprintf(url,sizeof url,"https://fluxerusercontent.com/avatars/%s/%s.webp?size=128",r->id,r->avatar);else snprintf(url,sizeof url,"vf-default:%s",r->id);
                draw_avatar(x+24,y+22,16,url,r->label,COL_BLURPLE);draw_status_dot(x+36,y+34,r->status,COL_SIDEBAR);
                unsigned col=r->status==0?COL_TEXT_MUTED:r->rgb?vf_role_color(r->rgb):COL_TEXT_BRIGHT;
                int room=MEMBER_W-54-(r->bot?38:0);ui_text_bold_clip(x+48,y+(r->activity[0]&&r->status>0?3:10),FS_SMALL,col,r->label,room);
                if(r->bot)ui_text_clip(x+MEMBER_W-38,y+10,FS_TINY,COL_BLURPLE,"BOT",34);
                if(r->activity[0]&&r->status>0)ui_text_clip(x+48,y+24,FS_TINY,COL_TEXT_MUTED,r->activity,MEMBER_W-54);
            }
        }y+=h;
    }
    char hdr[80];if(vf_inline_online>=0)snprintf(hdr,sizeof hdr,TR("%d online","%d online"),vf_inline_online);else snprintf(hdr,sizeof hdr,TR("Members","Membros"));
    ui_rect(x,0,MEMBER_W,TOPBAR_H,COL_SIDEBAR);ui_text_bold_clip(x+10,14,FS_SMALL,COL_TEXT_BRIGHT,hdr,MEMBER_W-20);ui_rect(x,TOPBAR_H,MEMBER_W,1,COL_DIVIDER);
    return 1;
}
'''+s[a:]
# Prototype needed above draw_messages, which is defined later than draw_members.
gp_replace('static void draw_members(void)\n{','static void draw_members(void)\n{\n    if(vf_inline_members_draw())return;')
gp_replace('ui_text_bold_clip(txt_x,my,FS_CHANNEL,COL_TEXT_BRIGHT,dispname,name_room);','ui_text_bold_clip(txt_x,my,FS_CHANNEL,vf_inline_color(msgs[i].author_id),dispname,name_room);')
# Existing member button becomes real collapsible side pane; shoulder R keeps
# the expanded members/mentions drawer. No mouse/window controls.
gp_replace('            vgp_context_open(); return;','            s_members_collapsed=!s_members_collapsed;s_member_scroll=0;return;')
gp_replace('    s_member_w = s_members_collapsed ? 0 : MEMBER_W;','    s_member_w = s_members_collapsed ? 0 : MEMBER_W;\n    if(s_member_w&&s_guild>=0)vf_inline_members_sync();')
# Add visible separator edges without reducing hit targets.
gp_replace('ui_rect(SIDE_X, 0, SIDE_W, SCREEN_H, COL_SIDEBAR);','ui_rect(SIDE_X, 0, SIDE_W, SCREEN_H, COL_SIDEBAR);\n    ui_rect(SIDE_X+SIDE_W-1,0,1,SCREEN_H,COL_DIVIDER);')
p.write_text(s)
print("Native Fluxer video-reference visual pass installed")


# Dedicated animation-view cache variant. Keep the ordinary 12-frame chat
# policy and original URL validation; only the opened image gets extra frames.
p=Path("upstream/src/ui/imagecache.c")
s=p.read_text()
gp_replace('#define MAX_FRAMES  12', '#define MAX_FRAMES  48\n#define VF_CHAT_FRAMES 12')
gp_replace('    if(!strncmp(url,"vf-stream:",10))return vf_stream_preview_fetch(url,out,outn);','    if(!strncmp(url,"vf-focus:",9))url+=9;\n    if(!strncmp(url,"vf-stream:",10))return vf_stream_preview_fetch(url,out,outn);')
gp_replace('if (!url||strlen(url)>=IMG_URL_CAP||(strncmp(url,"vf-stream:",10)&&!vf_media_url(url))) return NULL;', 'if (!url||strlen(url)>=IMG_URL_CAP)return NULL;\n    const char *source=!strncmp(url,"vf-focus:",9)?url+9:url;\n    if(strncmp(source,"vf-stream:",10)&&!vf_media_url(source))return NULL;')
# Bounded downsampling to prioritize temporal resolution in the viewer.
a=s.index('static int gif_to_rgba(')
s=s[:a]+r'''static int vf_focus_entry(const entry *e){return !strncmp(e->url,"vf-focus:",9);}
static void vf_anim_dimensions(const entry *e,int w,int h,int *dw,int *dh){
    *dw=w;*dh=h;if(!vf_focus_entry(e))return;
    int max=w>h?w:h;if(max>192){*dw=w*192/max;*dh=h*192/max;if(*dw<1)*dw=1;if(*dh<1)*dh=1;}
}
static int vf_anim_count(const entry *e,int frames,int w,int h){
    int max=vf_focus_entry(e)?MAX_FRAMES:VF_CHAT_FRAMES;
    size_t cost=(size_t)((w+63)&~63)*h*4;
    int by=cost?(int)((4u*1024u*1024u)/cost):1;
    int n=frames<max?frames:max;if(n>by)n=by;return n>0?n:1;
}
static void vf_anim_copy(unsigned char *dst,const unsigned char *src,int w,int h,int dw,int dh){
    if(w==dw&&h==dh){memmove(dst,src,(size_t)w*h*4);return;}
    for(int y=0;y<dh;y++)for(int x=0;x<dw;x++)
        memcpy(dst+((size_t)y*dw+x)*4,src+((size_t)(y*h/dh)*w+x*w/dw)*4,4);
}
'''+s[a:]
a=s.index('    int nf=frames<MAX_FRAMES?frames:MAX_FRAMES;',s.index('static int gif_to_rgba'))
b=s.index('\n    return nf;',a)
s=s[:a]+r'''    int dw,dh;vf_anim_dimensions(e,w,h,&dw,&dh);
    int nf=vf_anim_count(e,frames,dw,dh);
    size_t stride=(size_t)w*h*4,ds=(size_t)dw*dh*4;
    unsigned char *out=data;
    if(dw!=w||dh!=h){out=malloc((size_t)nf*ds);if(!out){free(data);free(delays);return 0;}}
    for(int k=0;k<nf;k++){
        int first=k*frames/nf,last=(k+1)*frames/nf,ms=0;
        int chosen=k==nf-1&&nf>1?frames-1:first;
        for(int f=first;f<last;f++){int dt=delays?delays[f]:100;ms+=dt<=0?100:dt<20?20:dt>10000?10000:dt;}
        vf_anim_copy(out+(size_t)k*ds,data+(size_t)chosen*stride,w,h,dw,dh);
        e->rgba_delay[k]=ms;
    }
    free(delays);if(out!=data)free(data);else{unsigned char *small=realloc(data,(size_t)nf*ds);if(small)out=small;}
    e->rgba=out;e->rgba_w=dw;e->rgba_h=dh;e->rgba_n=nf;'''+s[b:]
a=s.index('    int nf=total<MAX_FRAMES?total:MAX_FRAMES;',s.index('static int webp_to_rgba'))
b=s.index('\n    WebPAnimDecoderDelete(dec);',a)
s=s[:a]+r'''    int dw,dh;vf_anim_dimensions(e,w,h,&dw,&dh);
    int nf=vf_anim_count(e,total,dw,dh);
    size_t stride=(size_t)dw*dh*4;
    unsigned char *out=malloc((size_t)nf*stride);if(!out){WebPAnimDecoderDelete(dec);return 0;}
    int made=0,prev=0,slot=0;
    memset(e->rgba_delay,0,sizeof e->rgba_delay);
    for(int f=0;f<total;f++){
        uint8_t *buf=NULL;int ts=0;if(!WebPAnimDecoderGetNext(dec,&buf,&ts))break;
        if(slot+1<nf&&f>=(slot+1)*total/nf)slot++;
        if(f==slot*total/nf||(slot==nf-1&&nf>1&&f==total-1)){vf_anim_copy(out+(size_t)slot*stride,buf,w,h,dw,dh);made=slot+1;}
        int dt=ts-prev;prev=ts;e->rgba_delay[slot]+=dt<=0?100:dt<20?20:dt>10000?10000:dt;
    }w=dw;h=dh;'''+s[b:]
# If upload cannot fit the whole loop, preserve a still rather than play a
# misleading partial timeline. Focused view leaves the normal cache intact.
gp_replace('    e->nframes = made;\n    e->total_ms = (n > 1 && made > 0) ? e->cum_ms[made - 1] : 0;',r'''    if(vf_focus_entry(e)&&made<n&&made>1){
        size_t cost=(size_t)((w+63)&~63)*h*4;
        for(int f=1;f<made;f++){vita2d_free_texture(e->frames[f]);e->frames[f]=NULL;e->gpu_bytes-=cost;s_gpu_bytes-=cost;}made=1;
    }
    e->nframes = made;
    e->total_ms = (n > 1 && made > 0) ? e->cum_ms[made - 1] : 0;''')
s+=r'''
vita2d_texture *imagecache_get_focus(const char *url,long long now_ms){
    char key[IMG_URL_CAP];if(!vf_media_url(url)||snprintf(key,sizeof key,"vf-focus:%s",url)>=(int)sizeof key)return NULL;
    return imagecache_get_anim(key,now_ms);
}
'''
p.write_text(s)
p=Path("upstream/src/ui/imagecache.h")
s=p.read_text()
gp_replace('vita2d_texture *imagecache_get_anim(const char *url, long long now_ms);','vita2d_texture *imagecache_get_anim(const char *url, long long now_ms);\nvita2d_texture *imagecache_get_focus(const char *url,long long now_ms);')
p.write_text(s)

p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('vita2d_texture *t = s_lightbox_url[0] ? imagecache_get_anim(s_lightbox_url, now_ms()) : NULL;',r'''vita2d_texture *t = s_lightbox_url[0] ? imagecache_get_focus(s_lightbox_url,now_ms()) : NULL;
    if(!t&&s_lightbox_url[0])t=imagecache_get_anim(s_lightbox_url,now_ms());''')
# Redraw the opened media alone; do not animate every visible GIF behind it.
gp_replace('    ui_prime_glyphs();  // one-time; inside the draw frame (safe on Vita3K)','    ui_prime_glyphs();  // one-time; inside the draw frame (safe on Vita3K)\n    if(s_lightbox_open){ui_rect(0,0,SCREEN_W,SCREEN_H,COL_CHAT);draw_lightbox();draw_toast();return;}')
gp_replace('bool browser_wants_redraw(void)\n{','bool browser_wants_redraw(void)\n{\n    if(s_lightbox_open)return true;')
p.write_text(s)
print("Focused animation viewer installed (48 frames maximum, 4 MiB aligned texture budget)")


# Low-cost native interaction polish: geometry and hit boxes stay unchanged.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static int  s_msg_scroll = 0;',r'''static int  s_msg_scroll = 0;
static float vf_scroll_v,vf_scroll_frac;
static long long vf_scroll_drag_at,vf_scroll_at;
static char vf_scroll_cid[24];
void browser_scroll_cancel(void){vf_scroll_v=0;vf_scroll_frac=0;vf_scroll_drag_at=0;vf_scroll_at=0;}
void browser_scroll_release(void){
    long long now=now_ms();
    if(!vf_scroll_drag_at||now-vf_scroll_drag_at>150){browser_scroll_cancel();return;}
    vf_scroll_at=now;
}''')
gp_replace('s_msg_scroll -= (dy*3)/2;  // faster direct scrolling, no artificial frame delay',r'''/* Direct finger tracking; momentum only begins after physical release. */
        s_msg_scroll -= dy;
        long long t=now_ms(),dt=vf_scroll_drag_at?t-vf_scroll_drag_at:16;
        if(dt<8)dt=8;if(dt>120)dt=120;
        float v=-(float)dy/(float)dt;if(v>2.0f)v=2.0f;if(v< -2.0f)v=-2.0f;
        vf_scroll_v=vf_scroll_drag_at?vf_scroll_v*0.35f+v*0.65f:v;
        vf_scroll_drag_at=t;vf_scroll_at=0;
        snprintf(vf_scroll_cid,sizeof vf_scroll_cid,"%s",s_open_ch.id);''')
gp_replace('void browser_input(unsigned pressed, unsigned held, int ly)\n{','void browser_input(unsigned pressed, unsigned held, int ly)\n{\n    if(pressed||ly>40||ly< -40)browser_scroll_cancel();')
gp_replace('    if(s_lightbox_open)return true;','    if(s_lightbox_open||vf_scroll_at)return true;')
gp_replace('    ui_prime_glyphs();  // one-time; inside the draw frame (safe on Vita3K)',r'''    ui_prime_glyphs();  // one-time; inside the draw frame (safe on Vita3K)
    if(vf_scroll_at){
        if(g_settings.low_battery||!s_have_open||strcmp(vf_scroll_cid,s_open_ch.id)||s_menu||vf_side_context||vf_server_menu||vf_social_mode||s_inbox_mode||s_settings_open||s_friends_open||s_discover_open||s_lightbox_open||s_prof_open||s_compose_active||s_attach_open||s_search_open||s_confirm_open||s_forward_open||s_mention_open||s_pins_open||s_forum_view){browser_scroll_cancel();}
        else{
            long long t=now_ms(),dt=t-vf_scroll_at;vf_scroll_at=t;
            if(dt>50)dt=50;if(dt<0)dt=0;
            vf_scroll_frac+=vf_scroll_v*(float)dt;
            int pixels=(int)vf_scroll_frac;vf_scroll_frac-=pixels;s_msg_scroll+=pixels;
            if(s_msg_scroll<0){s_msg_scroll=0;browser_scroll_cancel();}
            else{float decay=1.0f-(float)dt/180.0f;if(decay<0)decay=0;vf_scroll_v*=decay;
                if(vf_scroll_v<0.045f&&vf_scroll_v> -0.045f)browser_scroll_cancel();
                s_want_bottom=false;s_want_unread=false;}
        }
    }''')
# Deliberately animate opacity, not hitbox positions. No extra render targets.
a=s.index('static void draw_action_menu(void)')
s=s[:a]+r'''static long long vf_context_fade_at;
static int vf_context_fade_kind;
static unsigned vf_context_dim(int kind,int alpha){
    long long t=now_ms();
    if(kind!=vf_context_fade_kind){vf_context_fade_kind=kind;vf_context_fade_at=t;}
    if(!kind)return 0;
    long long elapsed=t-vf_context_fade_at;
    if(g_settings.low_battery||elapsed>=120)return RGBA8(0,0,0,alpha);
    if(elapsed<0)elapsed=0;
    return RGBA8(0,0,0,(int)(alpha*(60+elapsed/3)/100));
}
'''+s[a:]
# Track closed state even when the draw function is not reached.
gp_replace('    draw_action_menu();','    if(!s_menu)vf_context_dim(0,0);\n    draw_action_menu();')
# Target the action menu backdrop only.
a=s.index('static void draw_action_menu(void)')
b=s.index('static void draw_profile_popout',a)
part=s[a:b]
old='RGBA8(0, 0, 0, 0x80)'
if part.count(old)!=1:raise SystemExit('message backdrop anchor')
part=part.replace(old,'vf_context_dim(1,160)')
s=s[:a]+part+s[b:]
# Bigger corner radii on actions and composer, without changing bounds.
for old,new in [('w-24,49,9,i==s_menu_sel','w-24,49,14,i==s_menu_sel'),('620,68+n*64,14,COL_SIDEBAR','620,68+n*64,20,COL_SIDEBAR'),('596,58,9,i==vf_side_sel','596,58,15,i==vf_side_sel'),('right-left,h,12,COL_ELEVATED','right-left,h,17,COL_ELEVATED'),('slot-8,h-6,9,COL_BLURPLE','slot-8,h-6,14,COL_BLURPLE'),('600,64,10,vf_voice_preview_sel','600,64,16,vf_voice_preview_sel')]:
    gp_replace(old,new)
p.write_text(s)
p=Path("upstream/src/ui/browser.h")
p.write_text(p.read_text()+'\nvoid browser_scroll_cancel(void);\nvoid browser_scroll_release(void);\n')



# Owner reference: rounded contextual surfaces and active-theme focus.
# Draw native geometry only; no blur, textures, allocations or hitbox changes.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static long long now_ms(void)\n{',r'''/* Blend Vita RGBA8 packed channels, always opaque. */
static unsigned vf_context_mix(unsigned base,unsigned accent,unsigned percent){
    unsigned inv=100-percent;
    return RGBA8(((base&255u)*inv+(accent&255u)*percent+50)/100,
                 (((base>>8)&255u)*inv+((accent>>8)&255u)*percent+50)/100,
                 (((base>>16)&255u)*inv+((accent>>16)&255u)*percent+50)/100,255);
}
static void vf_context_row(int x,int y,int w,int h,int r,int selected){
    if(!selected){ui_rounded_rect(x,y,w,h,r,COL_CHAT);return;}
    /* Read the live accent every draw, including custom colors and light mode. */
    unsigned accent=COL_BLURPLE;
    unsigned fill=vf_context_mix(COL_ELEVATED,accent,g_settings.theme==1?18:35);
    if(!g_settings.low_battery)
        ui_rounded_rect(x-2,y-2,w+4,h+4,r+2,vf_context_mix(COL_ELEVATED,accent,28));
    ui_rounded_rect(x,y,w,h,r,vf_context_mix(COL_ELEVATED,accent,80));
    ui_rounded_rect(x+1,y+1,w-2,h-2,r-1,fill);
}
static long long now_ms(void)
{''')
# Message action sheet: dark rows, colored focus, clear action-specific icons.
gp_replace('ui_rounded_rect(x+12,ry,w-24,49,14,i==s_menu_sel?COL_SELECTED:COL_SIDEBAR);',
           'vf_context_row(x+12,ry,w-24,49,14,i==s_menu_sel);')
gp_replace('pi_draw(s_menu_acts[i]==ACT_REACT?PI_SMILEY:s_menu_acts[i]==ACT_REPLY?PI_CHAT_CIRCLE:s_menu_acts[i]==ACT_PIN?PI_PUSH_PIN:PI_LIST,x+38,ry+25,24,col);',r'''phosphor_icon icon=PI_LIST;
            switch(s_menu_acts[i]){
                case ACT_DOWNLOAD:icon=PI_DOWNLOAD_SIMPLE;break;
                case ACT_REACT:icon=PI_SMILEY;break;
                case ACT_REPLY:icon=PI_ARROW_BEND_UP_LEFT;break;
                case ACT_THREAD:icon=PI_FLUXER_FORUM_CHANNEL;break;
                case ACT_FORWARD:icon=PI_ARROW_BEND_UP_RIGHT;break;
                case ACT_PIN:icon=PI_PUSH_PIN;break;
                case ACT_COPY:icon=PI_CLIPBOARD_TEXT;break;
                case ACT_COPYLINK:icon=PI_LINK;break;
                case ACT_EDIT:icon=PI_PENCIL_SIMPLE;break;
                case ACT_DELETE:icon=PI_TRASH;break;
                case ACT_SAVE:icon=PI_BOOKMARK_SIMPLE;break;
                case ACT_UNSAVE:icon=PI_BOOKMARK_SIMPLE_FILL;break;
                case ACT_BOOKMARK_CHECK:icon=PI_ARROWS_CLOCKWISE;break;
                case ACT_REPORT:icon=PI_FLAG;break;
                case ACT_AUDIO:icon=PI_SPEAKER_HIGH;break;
                case ACT_JOIN_HISTORY:icon=PI_PHONE;break;
                case ACT_PUBLISH:icon=PI_FLUXER_ANNOUNCEMENT_CHANNEL;break;
                default:break;
            }
            pi_draw(icon,x+38,ry+25,26,col);''')
gp_replace('ui_text_bold_clip(x+20,yy+14,FS_HEADER,COL_TEXT_BRIGHT,TR("Message actions","Ações da mensagem"),w-80);',
           'ui_text_bold_clip(x+20,yy+14,FS_HEADER,COL_TEXT_BRIGHT,TR("Message actions","Ações da mensagem"),w-80);\n        pi_draw(PI_X,x+w-35,yy+30,24,COL_TEXT_MUTED);')
gp_replace('if(y>=s_menu_ry+58&&y<s_menu_ry+58+7*s_menu_rowh){int row=vf_menu_scroll/s_menu_rowh+(y-s_menu_ry-58)/s_menu_rowh;if(row>=0&&row<s_menu_rows)menu_do(row);}',
           'if(y<s_menu_ry+58&&x>=s_menu_rx+s_menu_rw-64){s_menu=0;return;}\n            if(y>=s_menu_ry+58&&y<s_menu_ry+58+7*s_menu_rowh){int row=vf_menu_scroll/s_menu_rowh+(y-s_menu_ry-58)/s_menu_rowh;if(row>=0&&row<s_menu_rows)menu_do(row);}')
# Keep all menu paths separate. The reference collage does not authorize stacking modals.
gp_replace('ui_rounded_rect(182,y,596,58,15,i==vf_side_sel?COL_SELECTED:COL_ELEVATED);',
           'vf_context_row(182,y,596,58,15,i==vf_side_sel);')
gp_replace('ui_rounded_rect(182,y,596,58,15,i==vf_server_sel?COL_SELECTED:COL_ELEVATED);',
           'vf_context_row(182,y,596,58,15,i==vf_server_sel);')
gp_replace('ui_rounded_rect(182,y,596,51,14,i==vf_server_sel?COL_SELECTED:COL_ELEVATED);',
           'vf_context_row(182,y,596,51,14,i==vf_server_sel);')
gp_replace('pi_draw(i==5?PI_CHECK:i==3||i==4?PI_BELL:PI_LIST,210,y+25,24,col);',
           'const phosphor_icon icons[]={PI_FOLDER_PLUS,PI_PENCIL_SIMPLE,PI_FOLDER_MINUS,PI_BELL_SLASH,PI_BELL,PI_CHECK,PI_SIGN_OUT,PI_SNOWFLAKE,PI_DOWNLOAD_SIMPLE,PI_FLAG};pi_draw(icons[i],210,y+25,26,col);')
gp_replace('ui_rounded_rect(212,y,536,40,6,i==vf_folder_sel?COL_SELECTED:COL_ELEVATED);',
           'vf_context_row(212,y,536,40,12,i==vf_folder_sel);')
# Voice preview: large connect surface and three rounded controls, same actions.
gp_replace('ui_rounded_rect(160,144,640,284,14,COL_SIDEBAR);',
           'ui_rounded_rect(160,144,640,284,20,COL_ELEVATED);')
gp_replace('ui_rounded_rect(180,205,600,64,16,vf_voice_preview_sel==0?COL_SELECTED:COL_BLURPLE);',
           'vf_context_row(180,205,600,64,16,vf_voice_preview_sel==0);')
gp_replace('ui_text_clip(202,227,FS_BODY,COL_WHITE,TR("Connect to voice chat","Conectar ao chat de voz"),554);',
           'ui_text_clip(202,227,FS_BODY,COL_TEXT_BRIGHT,TR("Connect to voice chat","Conectar ao chat de voz"),510);pi_draw(PI_HEADPHONES,750,237,32,COL_TEXT_BRIGHT);')
gp_replace('ui_rounded_rect(x,289,192,123,10,vf_voice_preview_sel==i+1?COL_SELECTED:COL_ELEVATED);',
           'vf_context_row(x,289,192,123,15,vf_voice_preview_sel==i+1);')
# Panel backgrounds remain theme-aware, independent from the accent tint.
gp_replace('ui_rounded_rect(170,114,620,68+n*64,20,COL_SIDEBAR);',
           'ui_rounded_rect(170,114,620,68+n*64,20,COL_ELEVATED);')
gp_replace('ui_rounded_rect(170,30,620,484,20,COL_SIDEBAR);',
           'ui_rounded_rect(170,30,620,484,20,COL_ELEVATED);')
gp_replace('ui_rounded_rect(170,96,620,68+n*64,20,COL_SIDEBAR);',
           'ui_rounded_rect(170,96,620,68+n*64,20,COL_ELEVATED);')
p.write_text(s)
print("Applied active-theme contextual focus and native rounded actions")


# Official channel glyphs and distinct contextual action icons.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
s=s.replace("ty==CH_FORUM?PI_CHAT_TEARDROP_TEXT:ty==CH_VOICE?(vf_visual_locked(row->ch->id)?PI_LOCK_KEY:PI_SPEAKER_HIGH):ty==CH_ANNOUNCE?PI_MEGAPHONE:PI_HASH","ty==CH_FORUM?PI_FLUXER_FORUM_CHANNEL:ty==CH_VOICE?(vf_visual_locked(row->ch->id)?PI_FLUXER_LOCKED_VOICE_CHANNEL:PI_FLUXER_VOICE_CHANNEL):ty==CH_ANNOUNCE?PI_FLUXER_ANNOUNCEMENT_CHANNEL:PI_FLUXER_TEXT_CHANNEL")
s=s.replace("c->type==CH_FORUM?PI_CHAT_TEARDROP_TEXT:c->type==CH_VOICE?PI_SPEAKER_HIGH:c->type==CH_ANNOUNCE?PI_MEGAPHONE:PI_HASH","c->type==CH_FORUM?PI_FLUXER_FORUM_CHANNEL:c->type==CH_VOICE?PI_FLUXER_VOICE_CHANNEL:c->type==CH_ANNOUNCE?PI_FLUXER_ANNOUNCEMENT_CHANNEL:PI_FLUXER_TEXT_CHANNEL")
s=s.replace("vf_visual_locked(row->ch->id)?PI_LOCK_KEY:PI_SPEAKER_HIGH","vf_visual_locked(row->ch->id)?PI_FLUXER_LOCKED_VOICE_CHANNEL:PI_FLUXER_VOICE_CHANNEL")
gp_replace("pi_draw(i==0?PI_CHAT_CIRCLE:PI_LIST,210,y+29,26,COL_TEXT_BRIGHT);","pi_draw(vf_side_is_friend?(i==0?PI_USER_CIRCLE:PI_SNOWFLAKE):(i==0?PI_CHAT_CIRCLE:i==1?PI_LINK:i==2?PI_SNOWFLAKE:PI_USER_CIRCLE),210,y+29,26,COL_TEXT_BRIGHT);")
gp_replace("pi_draw(i==0?PI_CHECK:i==1?PI_BELL:PI_LIST,210,y+29,26,COL_TEXT_BRIGHT);","pi_draw(quick?(i==0?PI_CHECK:i==1?PI_BELL:PI_DOTS_THREE):(i==0?PI_BELL_SLASH:PI_BELL),210,y+29,26,COL_TEXT_BRIGHT);")
p.write_text(s)



# Owner request: make switching saved accounts a prominent touch-first action.
# Keep the registered hit rectangles identical to the drawn controls.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
# Settings adapter has changed whitespace/layout across revisions. Match the
# action ID rather than a brittle literal coordinate string.
s,n=re.subn(r'(setting_button\(\s*SA_CUSTOM\s*,\s*cx\s*,)\s*\d+\s*,\s*cw\s*,\s*\d+\s*,',r'\g<1>356,cw,40,',s)
if n!=1: raise SystemExit("custom status layout anchor: "+str(n))
pattern=r'int\s+bw\s*=\s*\(\s*cw\s*-\s*16\s*\)\s*/\s*3\s*;\s*setting_button\(\s*SA_SWITCH\b[^\n]*;\s*setting_button\(\s*SA_LOCK\b[^\n]*;\s*setting_button\(\s*SA_LOGOUT\b[^\n]*;'
s,n=re.subn(pattern,r'''setting_register(SA_SWITCH,cx,401,cw,60);
        vf_context_row(cx,401,cw,60,16,1);
        pi_draw(PI_USER_SWITCH,cx+35,431,32,COL_TEXT_BRIGHT);
        ui_text_bold_clip(cx+65,412,FS_BODY,COL_TEXT_BRIGHT,TR("Switch saved account","Trocar conta salva"),cw-116);
        pi_draw(PI_CARET_RIGHT,cx+cw-26,431,22,COL_TEXT_BRIGHT);
        int bw=(cw-8)/2;
        setting_button(SA_LOCK,cx,466,bw,36,TR("App lock","Senha local"),COL_ELEVATED,COL_TEXT_BRIGHT);
        setting_button(SA_LOGOUT,cx+bw+8,466,cw-bw-8,36,TR("Log out","Sair da conta"),COL_RED,COL_WHITE);''',s)
if n!=1:raise SystemExit("account action layout anchor: "+str(n))
for key in ("VF_SA_ACCENT_HEX","VF_SA_ACCENT_PALETTE","VF_SA_ACCENT_SAVE","VF_SA_BANNER"):
    pattern=r'(setting_button\('+key+r',[^\n]*?),492,([^\n]*?),40,'
    s,n=re.subn(pattern,r'\g<1>,507,\g<2>,34,',s)
    if n!=1:raise SystemExit("account settings control anchor: "+key)
# Larger saved-account picker: accommodates the existing maximum of eight
# accounts without overlapping the fixed Add Account action or screen edges.
a=s.index("static void draw_accounts(void)\n{")
b=s.index("// Pinned-messages list popout.",a)
part=s[a:b]
part=part.replace('int cw = 360, ch = 300, cx = (SCREEN_W - cw) / 2, cy = (SCREEN_H - ch) / 2;','int cw=700,ch=112+s_accounts_n*48,cx=(SCREEN_W-cw)/2,cy=(SCREEN_H-ch)/2;')
part=part.replace('ui_rounded_rect(cx, cy, cw, ch, 12, COL_SIDEBAR);','ui_rounded_rect(cx,cy,cw,ch,20,COL_ELEVATED);')
part=part.replace('ui_rect(cx, cy, cw, 40, COL_TOPBAR);','')
part=part.replace('ui_text_bold(cx + 16, cy + 12, FS_BODY, COL_TEXT_BRIGHT, TR("Accounts","Contas"));','ui_text_bold(cx+24,cy+14,FS_HEADER,COL_TEXT_BRIGHT,TR("Saved accounts","Contas salvas"));')
part=part.replace('ui_text(cx + cw - 74, cy + 14, FS_TINY, COL_TEXT_MUTED, TR("tap to close","Fechar"));','pi_draw(PI_X,cx+cw-30,cy+28,24,COL_TEXT_MUTED);')
part=part.replace('int y = cy + 50;','int y=cy+56;')
part=part.replace('if (active||(s_modal_kind==2&&i==s_modal_sel)) ui_rounded_rect(cx + 12, y - 2, cw - 24, 38, 8, COL_SELECTED);','vf_context_row(cx+12,y,cw-24,44,13,active||(s_modal_kind==2&&i==s_modal_sel));')
part=part.replace('draw_avatar(cx + 32, y + 16, 14, url, s_accounts[i].name, COL_BLURPLE);','draw_avatar(cx+38,y+22,18,url,s_accounts[i].name,COL_BLURPLE);')
part=part.replace('ui_text_bold(cx + 56, y + 8, FS_SMALL, COL_TEXT_BRIGHT, s_accounts[i].name);','ui_text_bold_clip(cx+70,y+10,FS_BODY,COL_TEXT_BRIGHT,s_accounts[i].name,cw-206);')
part=part.replace('if (active) ui_text(cx + cw - 60, y + 10, FS_TINY, COL_GREEN, TR("active","ativa"));','if(active){pi_draw(PI_CHECK,cx+cw-110,y+22,20,COL_GREEN);ui_text_clip(cx+cw-92,y+12,FS_TINY,COL_GREEN,TR("Active","Ativa"),72);}else pi_draw(PI_CARET_RIGHT,cx+cw-30,y+22,18,COL_TEXT_MUTED);')
part=part.replace('s_acc_hit_y1[i] = y + 36;','s_acc_hit_y1[i] = y + 44;')
part=part.replace('y += 40;','y += 48;')
part=part.replace('int bx = cx + 16, bw = cw - 32, bh = 34;','int bx=cx+12,bw=cw-24,bh=48;')
part=part.replace('ui_rounded_rect(bx, y, bw, bh, 8, COL_BLURPLE);','ui_rounded_rect(bx,y,bw,bh,14,COL_BLURPLE);')
part=part.replace('y + 8, FS_BODY, COL_WHITE','y+12, FS_BODY, COL_WHITE')
if "cw=700" not in part or "y += 48;" not in part:raise SystemExit("account picker geometry anchor")
s=s[:a]+part+s[b:]
# Restrict selection to the visible card, not the entire screen width.
gp_replace('if (y >= s_acc_hit_y0[i] && y < s_acc_hit_y1[i]) { accounts_pick(i); return; }','if (x>=142&&x<818&&y>=s_acc_hit_y0[i]&&y<s_acc_hit_y1[i]) { accounts_pick(i); return; }')
p.write_text(s)



# Incoming direct mode can arrive after the ring notification. Offer an
# explicit mode choice on a DM; require the existing consent prompt for P2P.
p=Path("upstream/src/ui/browser.c")
s=p.read_text()
gp_replace('static int vf_p2p_outgoing,vf_p2p_choice,vf_p2p_skip,vf_p2p_hidden;',
           'static int vf_p2p_outgoing,vf_p2p_choice,vf_p2p_skip,vf_p2p_hidden,vf_p2p_standard_allowed;')
gp_replace('vf_p2p_choice=outgoing?1:2;s_pad_options=false;',
           'vf_p2p_standard_allowed=outgoing||!vf_incoming_p2p(cid);vf_p2p_choice=vf_p2p_standard_allowed?1:2;s_pad_options=false;')
gp_replace('if((state!=1&&state!=2)||!vf_incoming_p2p(vf_p2p_cid))',
           'if(state!=1&&state!=2)')
gp_replace('if(choice==1&&!vf_p2p_outgoing)return;',
           'if(choice==1&&(!vf_p2p_standard_allowed||(!vf_p2p_outgoing&&vf_incoming_p2p(vf_p2p_cid)))){set_toast(TR("Direct call: confirm P2P","Chamada direta: confirme P2P"));return;}')
gp_replace('if(i==1&&!vf_p2p_outgoing)continue;', 'if(i==1&&!vf_p2p_standard_allowed)continue;')
gp_replace('vf_p2p_choice==2?(vf_p2p_outgoing?1:0):0','vf_p2p_choice==2?(vf_p2p_standard_allowed?1:0):0')
gp_replace('vf_p2p_choice==0?(vf_p2p_outgoing?1:2):2','vf_p2p_choice==0?(vf_p2p_standard_allowed?1:2):2')
gp_replace('x>=236&&x<568&&vf_p2p_outgoing','x>=236&&x<568&&vf_p2p_standard_allowed')
gp_replace('TR("Start standard call","Iniciar chamada padrão")','vf_p2p_outgoing?TR("Start standard call","Iniciar chamada padrão"):TR("Accept standard","Atender padrão")')
# The visible answer action for direct messages always opens the mode chooser.
# Group DMs and server channels keep their standard behavior.
gp_replace('if(vf_incoming_p2p(s_open_ch.id)){vf_p2p_ask(s_open_ch.id,0);}',
           'if(s_open_ch.type==CH_DM){vf_p2p_ask(s_open_ch.id,0);}')
# Handle global answer through the same chooser, without guessing the peer mode.
# Only direct messages qualify; other channels retain normal accept.
s=s.replace('if(voice_accept(incoming,s_token,s_cacert)==0){',
'''channel *vf_inc_ch;store_lock();vf_inc_ch=store_find_channel(incoming);int vf_inc_dm=vf_inc_ch&&vf_inc_ch->type==CH_DM;store_unlock();
if(vf_inc_dm){vf_p2p_ask(incoming,0);return;}
if(voice_accept(incoming,s_token,s_cacert)==0){''')
# Keep title accurate when the incoming mode is still unknown.
s=s.replace('TR("Accept P2P call?","Atender chamada P2P?")','(vf_p2p_standard_allowed?TR("Choose call mode","Escolher modo da chamada"):TR("Accept P2P call?","Atender chamada P2P?"))')
p.write_text(s)
