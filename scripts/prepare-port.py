from pathlib import Path
import re
root=Path('upstream/src')
p=root/'ui/browser.c'
s=p.read_text()
s=s.replace('ux0:data/discord','ux0:data/VitaFlux')
s=s.replace('https://discord.com/channels/','https://web.fluxer.app/channels/')
s=s.replace('https://cdn.discordapp.com','https://invalid.invalid')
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
s=p.read_text().replace('https://cdn.discordapp.com','https://invalid.invalid')
p.write_text(s)
p=root/'model/settings.c'
s=p.read_text().replace('ux0:data/discord','ux0:data/VitaFlux').replace('sceIoMkdir(DATA_DIR, 0777);','sceIoMkdir("ux0:data/VitaFlux", 0777);\n    sceIoMkdir(DATA_DIR, 0777);')
s=s.replace('return sceAudioInSelectInput(v==1?0:1);','return -1;')
p.write_text(s)
p=root/'ui/theme.c'
s=p.read_text().replace('0x59, 0x4b, 0xe5','0x43, 0x39, 0xd9').replace('0x58, 0x65, 0xf2','0x43, 0x39, 0xd9')
p.write_text(s)
