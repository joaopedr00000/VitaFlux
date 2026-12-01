# Selective foreground port from ThePurpleChat 01.31, revision 199973cdd11a0b7ca4da484b91d0262154065fdc.
# Keep the old pinned base because the VitaFlux adapter transforms its ABI.
from pathlib import Path
import json
root=Path("upstream/src")
for name,old,new in json.loads(Path("scripts/ui-0131-patches.json").read_text()):
    p=root/name;s=p.read_text()
    if old not in s: raise SystemExit("Missing 01.31 hunk: "+name+" "+old[:100])
    p.write_text(s.replace(old,new,1))
p=root/"voice/voice.h"
s=p.read_text()
s+="\nint voice_peer_is_muted(const char *id);\nint voice_peer_toggle_mute(const char *id);\nint voice_clock_started(void);\nunsigned voice_elapsed_seconds(void);\n"
p.write_text(s)
p=root/"ui/browser.h"
p.write_text(p.read_text()+"\nbool browser_wants_call_screen_lock(void);\n")
print("Imported 01.31 foreground call, attachment and video UI")
