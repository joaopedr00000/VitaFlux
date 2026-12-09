from pathlib import Path
import re
root=Path("upstream/src")
p=root/"auth/tokenstore.h"
s=p.read_text().replace("char token[128]","char token[512]")
p.write_text(s)
p=root/"auth/tokenstore.c"
s=p.read_text().replace("ux0:data/discord","ux0:data/VitaFlux").replace("VitaDiscord/v2/","VitaFlux/v1/")
s=re.sub(r'\b128\b','512',s)
s=s.replace("{'V','D','K','E','Y',1,0}","{'V','F','K','E','Y',1,0}").replace("{'V','D','V','A','U','L','T',2}","{'V','F','V','A','U','L','T',2}")
# No import of legacy Discord or XOR records in a new application.
s=s.replace("bool ok=migrate(&initial)&&sceKernelGetRandomNumber(salt,sizeof salt)>=0;","bool ok=sceKernelGetRandomNumber(salt,sizeof salt)>=0;")
s=re.sub(r'        if\(exists\(LEGACY_(?:SESSION|ACCOUNTS)\).*?\n','',s)
s=s.replace("if(unlocked&&upgrade&&!persist(&state))goto fail;", "#ifdef VF_BG_SERVICE\\n        if(unlocked&&upgrade)goto fail;\\n#else\\n        if(unlocked&&upgrade&&!persist(&state))goto fail;\\n#endif")
p.write_text(s)
p=root/"storage.c"
p.write_text(p.read_text().replace("ux0:data/discord","ux0:data/VitaFlux"))
